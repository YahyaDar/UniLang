#include "codegen/x86_64_codegen.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace unilang {

namespace {

struct FloatConstPool {
    struct Entry {
        std::string label;
        uint64_t bits;
        double value;
        std::string note;
    };
    std::vector<Entry> entries;
    std::unordered_map<uint64_t, std::string> by_bits;

    std::string intern(double v, const std::string& note = "") {
        uint64_t bits = 0;
        std::memcpy(&bits, &v, sizeof(double));
        auto it = by_bits.find(bits);
        if (it != by_bits.end()) return it->second;
        std::string lbl = ".LC_f" + std::to_string(entries.size());
        by_bits[bits] = lbl;
        entries.push_back(Entry{lbl, bits, v, note});
        return lbl;
    }

    std::string internBits(uint64_t bits, const std::string& note) {
        auto it = by_bits.find(bits);
        if (it != by_bits.end()) return it->second;
        std::string lbl = ".LC_m" + std::to_string(entries.size());
        double v = 0.0;
        std::memcpy(&v, &bits, sizeof(double));
        by_bits[bits] = lbl;
        entries.push_back(Entry{lbl, bits, v, note});
        return lbl;
    }
};

struct SlotInfo {
    int rbp_offset = 0; // negative offset from %rbp
    IRValType val_type = IRValType::Int;
    int byte_size = 8;
    bool is_struct_local = false;
    bool is_struct_ptr_param = false;
    bool is_array = false;
};

static int alignUp(int n, int align) {
    return (n + align - 1) / align * align;
}

static std::string asmFuncSymbol(const std::string& name) {
    static const std::unordered_set<std::string> reserved = {
        "div", "exit", "time", "read", "write", "open", "close", "printf", "malloc", "free", "y0", "y1"
    };
    if (reserved.count(name)) return "uni_" + name;
    return name;
}

} // namespace

CodegenResult X86_64Codegen::generate(const IRProgram& program) {
    FloatConstPool fpool;
    std::ostringstream text_out;

    // Map user function names to return types / struct return sizes
    std::unordered_map<std::string, const IRFunction*> func_map;
    for (const auto& fn : program.functions) {
        func_map[fn.name] = &fn;
    }

    text_out << "# ================================================================\n";
    text_out << "# UniLang x86-64 GAS Assembly (Zero-Cost Unit Erasure Verified)\n";
    text_out << "# Target ABI: " << (abi_ == TargetABI::Win64 ? "Windows x64 (Microsoft ABI)" : "System V AMD64") << "\n";
    text_out << "# All physical units erased -> raw IEEE-754 doubles (xmm0-xmm15)\n";
    text_out << "# ================================================================\n\n";
    text_out << ".text\n";

    for (const auto& fn : program.functions) {
        std::string sym = asmFuncSymbol(fn.name);
        std::string epilogue_lbl = ".L_ret_" + sym;

        // 1. Collect all stack slots (params, locals, temps, sret pointer if struct return)
        std::unordered_map<std::string, SlotInfo> slots;
        int local_bytes = 0;

        auto allocSlot = [&](const std::string& name, IRValType vt, int bytes,
                             bool is_st_local, bool is_st_ptr_param, bool is_arr) {
            if (slots.count(name)) return;
            int sz = alignUp(bytes > 0 ? bytes : 8, 8);
            local_bytes += sz;
            slots[name] = SlotInfo{-local_bytes, vt, sz, is_st_local, is_st_ptr_param, is_arr};
        };

        bool returns_struct = (fn.return_type == IRValType::StructPtr && fn.return_struct_bytes > 0);
        int sret_slot_offset = 0;
        if (returns_struct) {
            local_bytes += 8;
            sret_slot_offset = -local_bytes;
        }

        for (const auto& p : fn.params) {
            int slot_sz = p.is_struct_ptr_param ? 8 : p.byte_size;
            allocSlot(p.name, p.val_type, slot_sz, false, p.is_struct_ptr_param, p.is_array);
        }
        for (const auto& l : fn.locals) {
            allocSlot(l.name, l.val_type, l.byte_size, l.is_struct_local, false, l.is_array);
        }
        // Discover all temporaries used in instructions
        for (const auto& ins : fn.instructions) {
            auto maybeAlloc = [&](const IROperand& o) {
                if (o.kind == IROperand::Kind::Temp && !slots.count(o.name)) {
                    bool is_st = (o.val_type == IRValType::StructPtr && o.struct_bytes > 0);
                    allocSlot(o.name, o.val_type, is_st ? o.struct_bytes : 8, is_st, false, false);
                }
            };
            maybeAlloc(ins.dst);
            maybeAlloc(ins.src1);
            maybeAlloc(ins.src2);
        }

        // Compute max call arguments & scratch space needed for pass-by-value struct arguments
        int max_call_args = 0;
        int max_struct_scratch = 0;
        {
            int cur_params = 0;
            int cur_struct_bytes = 0;
            for (const auto& ins : fn.instructions) {
                if (ins.op == IROp::PARAM) {
                    cur_params++;
                    if (ins.src1.val_type == IRValType::StructPtr) {
                        int sb = ins.src1.struct_bytes;
                        if (sb <= 0 && ins.src1.isVarOrTemp() && slots.count(ins.src1.name)) {
                            sb = slots[ins.src1.name].byte_size;
                        }
                        cur_struct_bytes += alignUp(sb > 0 ? sb : 8, 8);
                    }
                } else if (ins.op == IROp::CALL || ins.op == IROp::EMIT_POINT) {
                    int total_a = cur_params + (ins.dst.val_type == IRValType::StructPtr ? 1 : 0);
                    if (total_a > max_call_args) max_call_args = total_a;
                    if (cur_struct_bytes > max_struct_scratch) max_struct_scratch = cur_struct_bytes;
                    cur_params = 0;
                    cur_struct_bytes = 0;
                }
            }
        }

        int scratch_base_offset = 0;
        if (max_struct_scratch > 0) {
            local_bytes += max_struct_scratch;
            scratch_base_offset = -local_bytes;
        }

        int call_area = 0;
        if (abi_ == TargetABI::Win64) {
            int extra = max_call_args > 4 ? (max_call_args - 4) * 8 : 0;
            call_area = 32 + extra;
        } else {
            int extra = max_call_args > 6 ? (max_call_args - 6) * 8 : 0;
            call_area = extra;
        }
        int frame_size = alignUp(local_bytes + call_area, 16);

        // Helper lambdas for loading/storing operands
        auto loadIntToReg = [&](const IROperand& op, const std::string& reg) {
            if (op.kind == IROperand::Kind::IntConst) {
                text_out << "    movq $" << op.int_val << ", " << reg << "\n";
            } else if (op.kind == IROperand::Kind::BoolConst) {
                text_out << "    movq $" << (op.bool_val ? 1 : 0) << ", " << reg << "\n";
            } else if (op.isVarOrTemp()) {
                const auto& sl = slots.at(op.name);
                text_out << "    movq " << sl.rbp_offset << "(%rbp), " << reg << "\n";
            }
        };

        auto storeRegToInt = [&](const std::string& reg, const IROperand& op) {
            const auto& sl = slots.at(op.name);
            text_out << "    movq " << reg << ", " << sl.rbp_offset << "(%rbp)\n";
        };

        auto loadFloatToXmm = [&](const IROperand& op, const std::string& xmm) {
            if (op.kind == IROperand::Kind::FloatConst) {
                std::string lbl = fpool.intern(op.float_val);
                text_out << "    movsd " << lbl << "(%rip), " << xmm << "\n";
            } else if (op.isVarOrTemp()) {
                const auto& sl = slots.at(op.name);
                text_out << "    movsd " << sl.rbp_offset << "(%rbp), " << xmm << "\n";
            }
        };

        auto storeXmmToFloat = [&](const std::string& xmm, const IROperand& op) {
            const auto& sl = slots.at(op.name);
            text_out << "    movsd " << xmm << ", " << sl.rbp_offset << "(%rbp)\n";
        };

        // Load address of struct or array variable into `reg`
        auto loadBaseAddrToReg = [&](const IROperand& op, const std::string& reg) {
            const auto& sl = slots.at(op.name);
            if (sl.is_struct_ptr_param) {
                text_out << "    movq " << sl.rbp_offset << "(%rbp), " << reg << "\n";
            } else {
                text_out << "    leaq " << sl.rbp_offset << "(%rbp), " << reg << "\n";
            }
        };

        // Emit byte-copy of `bytes` (multiple of 8) from (%rsi_reg) to (%rdi_reg) using %r11
        auto emitCopyStructBytes = [&](const std::string& dst_ptr_reg, const std::string& src_ptr_reg, int bytes) {
            for (int off = 0; off < bytes; off += 8) {
                text_out << "    movq " << off << "(" << src_ptr_reg << "), %r11\n";
                text_out << "    movq %r11, " << off << "(" << dst_ptr_reg << ")\n";
            }
        };

        // Function header & prologue
        text_out << "\n.globl " << sym << "\n";
        text_out << sym << ":\n";
        text_out << "    pushq %rbp\n";
        text_out << "    movq %rsp, %rbp\n";
        if (frame_size > 0) {
            text_out << "    subq $" << frame_size << ", %rsp\n";
        }

        // Spill incoming parameters into their stack slots
        if (abi_ == TargetABI::Win64) {
            static const char* int_regs[4] = {"%rcx", "%rdx", "%r8", "%r9"};
            static const char* flt_regs[4] = {"%xmm0", "%xmm1", "%xmm2", "%xmm3"};
            int arg_idx = 0;
            if (returns_struct) {
                text_out << "    movq %rcx, " << sret_slot_offset << "(%rbp)\n";
                arg_idx = 1;
            }
            for (const auto& p : fn.params) {
                const auto& sl = slots.at(p.name);
                bool is_flt = (p.val_type == IRValType::Float);
                if (arg_idx < 4) {
                    if (is_flt) {
                        text_out << "    movsd " << flt_regs[arg_idx] << ", " << sl.rbp_offset << "(%rbp)\n";
                    } else {
                        text_out << "    movq " << int_regs[arg_idx] << ", " << sl.rbp_offset << "(%rbp)\n";
                    }
                } else {
                    int caller_off = 48 + (arg_idx - 4) * 8;
                    if (is_flt) {
                        text_out << "    movsd " << caller_off << "(%rbp), %xmm0\n";
                        text_out << "    movsd %xmm0, " << sl.rbp_offset << "(%rbp)\n";
                    } else {
                        text_out << "    movq " << caller_off << "(%rbp), %rax\n";
                        text_out << "    movq %rax, " << sl.rbp_offset << "(%rbp)\n";
                    }
                }
                arg_idx++;
            }
        } else {
            static const char* int_regs[6] = {"%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9"};
            static const char* flt_regs[8] = {"%xmm0", "%xmm1", "%xmm2", "%xmm3", "%xmm4", "%xmm5", "%xmm6", "%xmm7"};
            int int_i = 0, flt_i = 0, stk_i = 0;
            if (returns_struct) {
                text_out << "    movq %rdi, " << sret_slot_offset << "(%rbp)\n";
                int_i = 1;
            }
            for (const auto& p : fn.params) {
                const auto& sl = slots.at(p.name);
                bool is_flt = (p.val_type == IRValType::Float);
                if (is_flt && flt_i < 8) {
                    text_out << "    movsd " << flt_regs[flt_i++] << ", " << sl.rbp_offset << "(%rbp)\n";
                } else if (!is_flt && int_i < 6) {
                    text_out << "    movq " << int_regs[int_i++] << ", " << sl.rbp_offset << "(%rbp)\n";
                } else {
                    int caller_off = 16 + stk_i * 8;
                    stk_i++;
                    if (is_flt) {
                        text_out << "    movsd " << caller_off << "(%rbp), %xmm0\n";
                        text_out << "    movsd %xmm0, " << sl.rbp_offset << "(%rbp)\n";
                    } else {
                        text_out << "    movq " << caller_off << "(%rbp), %rax\n";
                        text_out << "    movq %rax, " << sl.rbp_offset << "(%rbp)\n";
                    }
                }
            }
        }

        // Emit instructions
        std::vector<IROperand> pending_params;

        auto emitCallWithArgs = [&](const std::string& target_sym,
                                    const std::vector<IROperand>& args,
                                    const IROperand* sret_dst) {
            // Prepare pass-by-value struct copies in scratch area first
            struct ArgPrep {
                IROperand op;
                int scratch_off = 0; // non-zero if struct copy prepared
            };
            std::vector<ArgPrep> prepped;
            int cur_scratch = scratch_base_offset;
            for (const auto& a : args) {
                ArgPrep ap{a, 0};
                if (a.val_type == IRValType::StructPtr) {
                    int sb = a.struct_bytes;
                    if (sb <= 0 && a.isVarOrTemp() && slots.count(a.name)) {
                        sb = slots[a.name].byte_size;
                    }
                    sb = alignUp(sb > 0 ? sb : 8, 8);
                    ap.scratch_off = cur_scratch;
                    loadBaseAddrToReg(a, "%r10");
                    text_out << "    leaq " << cur_scratch << "(%rbp), %rax\n";
                    emitCopyStructBytes("%rax", "%r10", sb);
                    cur_scratch += sb;
                }
                prepped.push_back(ap);
            }

            if (abi_ == TargetABI::Win64) {
                static const char* int_regs[4] = {"%rcx", "%rdx", "%r8", "%r9"};
                static const char* flt_regs[4] = {"%xmm0", "%xmm1", "%xmm2", "%xmm3"};
                int idx = 0;
                if (sret_dst) {
                    const auto& dst_sl = slots.at(sret_dst->name);
                    text_out << "    leaq " << dst_sl.rbp_offset << "(%rbp), %rcx\n";
                    idx = 1;
                }
                for (const auto& ap : prepped) {
                    bool is_flt = (ap.op.val_type == IRValType::Float);
                    if (idx < 4) {
                        if (is_flt) {
                            loadFloatToXmm(ap.op, flt_regs[idx]);
                        } else if (ap.op.val_type == IRValType::StructPtr) {
                            text_out << "    leaq " << ap.scratch_off << "(%rbp), " << int_regs[idx] << "\n";
                        } else {
                            loadIntToReg(ap.op, int_regs[idx]);
                        }
                    } else {
                        int stk_off = 32 + (idx - 4) * 8;
                        if (is_flt) {
                            loadFloatToXmm(ap.op, "%xmm5");
                            text_out << "    movsd %xmm5, " << stk_off << "(%rsp)\n";
                        } else if (ap.op.val_type == IRValType::StructPtr) {
                            text_out << "    leaq " << ap.scratch_off << "(%rbp), %rax\n";
                            text_out << "    movq %rax, " << stk_off << "(%rsp)\n";
                        } else {
                            loadIntToReg(ap.op, "%rax");
                            text_out << "    movq %rax, " << stk_off << "(%rsp)\n";
                        }
                    }
                    idx++;
                }
            } else {
                static const char* int_regs[6] = {"%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9"};
                static const char* flt_regs[8] = {"%xmm0", "%xmm1", "%xmm2", "%xmm3", "%xmm4", "%xmm5", "%xmm6", "%xmm7"};
                int int_i = 0, flt_i = 0, stk_i = 0;
                if (sret_dst) {
                    const auto& dst_sl = slots.at(sret_dst->name);
                    text_out << "    leaq " << dst_sl.rbp_offset << "(%rbp), %rdi\n";
                    int_i = 1;
                }
                for (const auto& ap : prepped) {
                    bool is_flt = (ap.op.val_type == IRValType::Float);
                    if (is_flt && flt_i < 8) {
                        loadFloatToXmm(ap.op, flt_regs[flt_i++]);
                    } else if (!is_flt && int_i < 6) {
                        if (ap.op.val_type == IRValType::StructPtr) {
                            text_out << "    leaq " << ap.scratch_off << "(%rbp), " << int_regs[int_i++] << "\n";
                        } else {
                            loadIntToReg(ap.op, int_regs[int_i++]);
                        }
                    } else {
                        int stk_off = stk_i * 8;
                        stk_i++;
                        if (is_flt) {
                            loadFloatToXmm(ap.op, "%xmm8");
                            text_out << "    movsd %xmm8, " << stk_off << "(%rsp)\n";
                        } else if (ap.op.val_type == IRValType::StructPtr) {
                            text_out << "    leaq " << ap.scratch_off << "(%rbp), %rax\n";
                            text_out << "    movq %rax, " << stk_off << "(%rsp)\n";
                        } else {
                            loadIntToReg(ap.op, "%rax");
                            text_out << "    movq %rax, " << stk_off << "(%rsp)\n";
                        }
                    }
                }
            }

            text_out << "    call " << target_sym << "\n";
        };

        for (const auto& ins : fn.instructions) {
            switch (ins.op) {
                case IROp::LABEL:
                    text_out << "." << sym << "_" << ins.src1.name << ":\n";
                    break;

                case IROp::JMP:
                    text_out << "    jmp ." << sym << "_" << ins.src1.name << "\n";
                    break;

                case IROp::JMP_IF_FALSE:
                    loadIntToReg(ins.src1, "%rax");
                    text_out << "    cmpq $0, %rax\n";
                    text_out << "    je ." << sym << "_" << ins.src2.name << "\n";
                    break;

                case IROp::JMP_IF_TRUE:
                    loadIntToReg(ins.src1, "%rax");
                    text_out << "    cmpq $0, %rax\n";
                    text_out << "    jne ." << sym << "_" << ins.src2.name << "\n";
                    break;

                case IROp::MOV:
                    if (ins.dst.val_type == IRValType::Float) {
                        loadFloatToXmm(ins.src1, "%xmm0");
                        storeXmmToFloat("%xmm0", ins.dst);
                    } else {
                        loadIntToReg(ins.src1, "%rax");
                        storeRegToInt("%rax", ins.dst);
                    }
                    break;

                case IROp::COPY_STRUCT:
                    loadBaseAddrToReg(ins.dst, "%rax");
                    loadBaseAddrToReg(ins.src1, "%r10");
                    emitCopyStructBytes("%rax", "%r10", ins.extra_bytes);
                    break;

                case IROp::CONV_UNIT: {
                    // Remaining runtime unit conversion -> single SSE2 mulsd with .rodata factor
                    loadFloatToXmm(ins.src1, "%xmm0");
                    std::string flbl = fpool.intern(ins.src2.float_val, "unit scale factor");
                    text_out << "    mulsd " << flbl << "(%rip), %xmm0\n";
                    storeXmmToFloat("%xmm0", ins.dst);
                    break;
                }

                case IROp::INT_TO_FLOAT:
                    loadIntToReg(ins.src1, "%rax");
                    text_out << "    cvtsi2sdq %rax, %xmm0\n";
                    storeXmmToFloat("%xmm0", ins.dst);
                    break;

                case IROp::NEG:
                    if (ins.dst.val_type == IRValType::Float) {
                        loadFloatToXmm(ins.src1, "%xmm0");
                        std::string mlbl = fpool.internBits(0x8000000000000000ULL, "sign-bit mask");
                        text_out << "    movsd " << mlbl << "(%rip), %xmm1\n";
                        text_out << "    xorpd %xmm1, %xmm0\n";
                        storeXmmToFloat("%xmm0", ins.dst);
                    } else {
                        loadIntToReg(ins.src1, "%rax");
                        text_out << "    negq %rax\n";
                        storeRegToInt("%rax", ins.dst);
                    }
                    break;

                case IROp::NOT:
                    loadIntToReg(ins.src1, "%rax");
                    text_out << "    cmpq $0, %rax\n";
                    text_out << "    sete %al\n";
                    text_out << "    movzbq %al, %rax\n";
                    storeRegToInt("%rax", ins.dst);
                    break;

                case IROp::ADD:
                    if (ins.dst.val_type == IRValType::Float) {
                        loadFloatToXmm(ins.src1, "%xmm0");
                        loadFloatToXmm(ins.src2, "%xmm1");
                        text_out << "    addsd %xmm1, %xmm0\n";
                        storeXmmToFloat("%xmm0", ins.dst);
                    } else {
                        loadIntToReg(ins.src1, "%rax");
                        loadIntToReg(ins.src2, "%rcx");
                        text_out << "    addq %rcx, %rax\n";
                        storeRegToInt("%rax", ins.dst);
                    }
                    break;

                case IROp::SUB:
                    if (ins.dst.val_type == IRValType::Float) {
                        loadFloatToXmm(ins.src1, "%xmm0");
                        loadFloatToXmm(ins.src2, "%xmm1");
                        text_out << "    subsd %xmm1, %xmm0\n";
                        storeXmmToFloat("%xmm0", ins.dst);
                    } else {
                        loadIntToReg(ins.src1, "%rax");
                        loadIntToReg(ins.src2, "%rcx");
                        text_out << "    subq %rcx, %rax\n";
                        storeRegToInt("%rax", ins.dst);
                    }
                    break;

                case IROp::MUL:
                    if (ins.dst.val_type == IRValType::Float) {
                        loadFloatToXmm(ins.src1, "%xmm0");
                        loadFloatToXmm(ins.src2, "%xmm1");
                        text_out << "    mulsd %xmm1, %xmm0\n";
                        storeXmmToFloat("%xmm0", ins.dst);
                    } else {
                        loadIntToReg(ins.src1, "%rax");
                        loadIntToReg(ins.src2, "%rcx");
                        text_out << "    imulq %rcx, %rax\n";
                        storeRegToInt("%rax", ins.dst);
                    }
                    break;

                case IROp::DIV:
                    if (ins.dst.val_type == IRValType::Float) {
                        loadFloatToXmm(ins.src1, "%xmm0");
                        loadFloatToXmm(ins.src2, "%xmm1");
                        text_out << "    divsd %xmm1, %xmm0\n";
                        storeXmmToFloat("%xmm0", ins.dst);
                    } else {
                        loadIntToReg(ins.src1, "%rax");
                        loadIntToReg(ins.src2, "%rcx");
                        text_out << "    cqto\n";
                        text_out << "    idivq %rcx\n";
                        storeRegToInt("%rax", ins.dst);
                    }
                    break;

                case IROp::MOD:
                    loadIntToReg(ins.src1, "%rax");
                    loadIntToReg(ins.src2, "%rcx");
                    text_out << "    cqto\n";
                    text_out << "    idivq %rcx\n";
                    storeRegToInt("%rdx", ins.dst);
                    break;

                case IROp::CMP_LT:
                case IROp::CMP_LE:
                case IROp::CMP_GT:
                case IROp::CMP_GE:
                case IROp::CMP_EQ:
                case IROp::CMP_NEQ: {
                    bool is_flt = (ins.src1.val_type == IRValType::Float || ins.src2.val_type == IRValType::Float);
                    if (is_flt) {
                        loadFloatToXmm(ins.src1, "%xmm0");
                        loadFloatToXmm(ins.src2, "%xmm1");
                        text_out << "    ucomisd %xmm1, %xmm0\n";
                        const char* setcc = "sete";
                        if (ins.op == IROp::CMP_LT) setcc = "setb";
                        else if (ins.op == IROp::CMP_LE) setcc = "setbe";
                        else if (ins.op == IROp::CMP_GT) setcc = "seta";
                        else if (ins.op == IROp::CMP_GE) setcc = "setae";
                        else if (ins.op == IROp::CMP_EQ) setcc = "sete";
                        else if (ins.op == IROp::CMP_NEQ) setcc = "setne";
                        text_out << "    " << setcc << " %al\n";
                        text_out << "    movzbq %al, %rax\n";
                        storeRegToInt("%rax", ins.dst);
                    } else {
                        loadIntToReg(ins.src1, "%rax");
                        loadIntToReg(ins.src2, "%rcx");
                        text_out << "    cmpq %rcx, %rax\n";
                        const char* setcc = "sete";
                        if (ins.op == IROp::CMP_LT) setcc = "setl";
                        else if (ins.op == IROp::CMP_LE) setcc = "setle";
                        else if (ins.op == IROp::CMP_GT) setcc = "setg";
                        else if (ins.op == IROp::CMP_GE) setcc = "setge";
                        else if (ins.op == IROp::CMP_EQ) setcc = "sete";
                        else if (ins.op == IROp::CMP_NEQ) setcc = "setne";
                        text_out << "    " << setcc << " %al\n";
                        text_out << "    movzbq %al, %rax\n";
                        storeRegToInt("%rax", ins.dst);
                    }
                    break;
                }

                case IROp::LOAD_FIELD: {
                    loadBaseAddrToReg(ins.src1, "%rax");
                    int off = static_cast<int>(ins.src2.int_val);
                    if (ins.dst.val_type == IRValType::Float) {
                        text_out << "    movsd " << off << "(%rax), %xmm0\n";
                        storeXmmToFloat("%xmm0", ins.dst);
                    } else {
                        text_out << "    movq " << off << "(%rax), %rcx\n";
                        storeRegToInt("%rcx", ins.dst);
                    }
                    break;
                }

                case IROp::STORE_FIELD: {
                    loadBaseAddrToReg(ins.dst, "%rax");
                    int off = static_cast<int>(ins.src1.int_val);
                    if (ins.src2.val_type == IRValType::Float) {
                        loadFloatToXmm(ins.src2, "%xmm0");
                        text_out << "    movsd %xmm0, " << off << "(%rax)\n";
                    } else {
                        loadIntToReg(ins.src2, "%rcx");
                        text_out << "    movq %rcx, " << off << "(%rax)\n";
                    }
                    break;
                }

                case IROp::LOAD_IDX: {
                    loadBaseAddrToReg(ins.src1, "%r10");
                    loadIntToReg(ins.src2, "%rax");
                    if (ins.extra_bytes == 8) {
                        if (ins.dst.val_type == IRValType::Float) {
                            text_out << "    movsd (%r10, %rax, 8), %xmm0\n";
                            storeXmmToFloat("%xmm0", ins.dst);
                        } else {
                            text_out << "    movq (%r10, %rax, 8), %rcx\n";
                            storeRegToInt("%rcx", ins.dst);
                        }
                    } else {
                        text_out << "    imulq $" << ins.extra_bytes << ", %rax\n";
                        text_out << "    addq %rax, %r10\n";
                        if (ins.dst.val_type == IRValType::StructPtr) {
                            loadBaseAddrToReg(ins.dst, "%rax");
                            emitCopyStructBytes("%rax", "%r10", ins.extra_bytes);
                        } else if (ins.dst.val_type == IRValType::Float) {
                            text_out << "    movsd 0(%r10), %xmm0\n";
                            storeXmmToFloat("%xmm0", ins.dst);
                        } else {
                            text_out << "    movq 0(%r10), %rcx\n";
                            storeRegToInt("%rcx", ins.dst);
                        }
                    }
                    break;
                }

                case IROp::STORE_IDX: {
                    loadBaseAddrToReg(ins.dst, "%r10");
                    loadIntToReg(ins.src1, "%rax");
                    if (ins.extra_bytes == 8) {
                        if (ins.src2.val_type == IRValType::Float) {
                            loadFloatToXmm(ins.src2, "%xmm0");
                            text_out << "    movsd %xmm0, (%r10, %rax, 8)\n";
                        } else {
                            loadIntToReg(ins.src2, "%rcx");
                            text_out << "    movq %rcx, (%r10, %rax, 8)\n";
                        }
                    } else {
                        text_out << "    imulq $" << ins.extra_bytes << ", %rax\n";
                        text_out << "    addq %rax, %r10\n";
                        if (ins.src2.val_type == IRValType::StructPtr) {
                            loadBaseAddrToReg(ins.src2, "%rcx");
                            emitCopyStructBytes("%r10", "%rcx", ins.extra_bytes);
                        } else if (ins.src2.val_type == IRValType::Float) {
                            loadFloatToXmm(ins.src2, "%xmm0");
                            text_out << "    movsd %xmm0, 0(%r10)\n";
                        } else {
                            loadIntToReg(ins.src2, "%rcx");
                            text_out << "    movq %rcx, 0(%r10)\n";
                        }
                    }
                    break;
                }

                case IROp::PARAM:
                    pending_params.push_back(ins.src1);
                    break;

                case IROp::CALL: {
                    std::string callee = ins.src1.name;
                    std::string target_sym;
                    if (callee == "sqrt") target_sym = "unilang_sqrt";
                    else if (callee == "sin") target_sym = "unilang_sin";
                    else if (callee == "cos") target_sym = "unilang_cos";
                    else if (callee == "abs") {
                        target_sym = (ins.dst.val_type == IRValType::Float) ? "unilang_abs_f" : "unilang_abs_i";
                    } else {
                        target_sym = asmFuncSymbol(callee);
                    }

                    bool call_returns_struct = (ins.dst.val_type == IRValType::StructPtr && !ins.dst.isNone());
                    emitCallWithArgs(target_sym, pending_params, call_returns_struct ? &ins.dst : nullptr);
                    pending_params.clear();

                    if (!ins.dst.isNone() && !call_returns_struct) {
                        if (ins.dst.val_type == IRValType::Float) {
                            storeXmmToFloat("%xmm0", ins.dst);
                        } else {
                            storeRegToInt("%rax", ins.dst);
                        }
                    }
                    break;
                }

                case IROp::PRINT: {
                    std::vector<IROperand> one{ins.src1};
                    if (ins.src1.val_type == IRValType::Float) {
                        emitCallWithArgs("unilang_print_float", one, nullptr);
                    } else if (ins.src1.val_type == IRValType::Bool) {
                        emitCallWithArgs("unilang_print_bool", one, nullptr);
                    } else {
                        emitCallWithArgs("unilang_print_int", one, nullptr);
                    }
                    break;
                }

                case IROp::EMIT_POINT: {
                    int cnt = static_cast<int>(pending_params.size());
                    std::string rt = "unilang_emit_point2";
                    if (cnt == 3) rt = "unilang_emit_point3";
                    else if (cnt == 4) rt = "unilang_emit_point4";
                    emitCallWithArgs(rt, pending_params, nullptr);
                    pending_params.clear();
                    break;
                }

                case IROp::RET: {
                    if (returns_struct && !ins.src1.isNone()) {
                        text_out << "    movq " << sret_slot_offset << "(%rbp), %rax\n";
                        loadBaseAddrToReg(ins.src1, "%r10");
                        emitCopyStructBytes("%rax", "%r10", fn.return_struct_bytes);
                    } else if (!ins.src1.isNone()) {
                        if (ins.src1.val_type == IRValType::Float) {
                            loadFloatToXmm(ins.src1, "%xmm0");
                        } else {
                            loadIntToReg(ins.src1, "%rax");
                        }
                    } else if (fn.name == "main") {
                        text_out << "    xorl %eax, %eax\n";
                    }
                    text_out << "    jmp " << epilogue_lbl << "\n";
                    break;
                }
            }
        }

        // Epilogue
        text_out << epilogue_lbl << ":\n";
        if (fn.name == "main" && fn.return_type == IRValType::Void) {
            text_out << "    xorl %eax, %eax\n";
        }
        text_out << "    movq %rbp, %rsp\n";
        text_out << "    popq %rbp\n";
        text_out << "    ret\n";
    }

    // Append .rodata float constant pool
    std::ostringstream full;
    full << text_out.str();
    if (!fpool.entries.empty()) {
        full << "\n.section .rodata\n";
        for (const auto& e : fpool.entries) {
            full << ".align 8\n";
            full << e.label << ":\n";
            full << "    .quad 0x" << std::hex << std::setw(16) << std::setfill('0') << e.bits
                 << std::dec << "    # ";
            if (!e.note.empty()) {
                full << e.note << " (" << std::setprecision(10) << e.value << ")";
            } else {
                full << std::setprecision(10) << e.value;
            }
            full << "\n";
        }
    }

    CodegenResult res;
    res.assembly = full.str();
    res.rodata_constants = static_cast<int>(fpool.entries.size());

    // Count total lines and actual assembly instructions
    std::istringstream iss(res.assembly);
    std::string line;
    while (std::getline(iss, line)) {
        res.line_count++;
        if (line.size() >= 4 && line.compare(0, 4, "    ") == 0) {
            size_t p = line.find_first_not_of(' ');
            if (p != std::string::npos && line[p] != '.' && line[p] != '#') {
                res.instruction_count++;
            }
        }
    }

    return res;
}

} // namespace unilang
