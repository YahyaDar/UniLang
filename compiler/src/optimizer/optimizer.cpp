#include "optimizer/optimizer.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace unilang {

static std::string fmtDouble(double v) {
    std::ostringstream oss;
    oss << std::setprecision(8) << v;
    return oss.str();
}

static bool isApprox(double v, double target) {
    return std::fabs(v - target) < 1e-12;
}

static bool isRelApprox(double v, double target) {
    if (target == 0.0) return std::fabs(v) < 1e-12;
    return std::fabs(v / target - 1.0) < 1e-9;
}

// Pass 1 & 2: Unit-Conversion Constant Folding + Redundant Conversion Elimination
bool Optimizer::runUnitConversionPass(IRFunction& fn, OptimizationMetrics& m) {
    bool changed = false;

    struct ConvOrigin {
        IROperand base_src;
        double factor = 1.0;
        std::string note;
    };

    std::unordered_map<std::string, ConvOrigin> conv_map;
    std::unordered_map<std::string, IROperand> const_floats;

    auto invalidateVar = [&](const std::string& v) {
        conv_map.erase(v);
        const_floats.erase(v);
        for (auto it = conv_map.begin(); it != conv_map.end();) {
            if (it->second.base_src.isVarOrTemp() && it->second.base_src.name == v) {
                it = conv_map.erase(it);
            } else {
                ++it;
            }
        }
    };

    for (auto& ins : fn.instructions) {
        if (ins.op == IROp::LABEL || ins.op == IROp::JMP ||
            ins.op == IROp::JMP_IF_FALSE || ins.op == IROp::JMP_IF_TRUE ||
            ins.op == IROp::CALL) {
            conv_map.clear();
            const_floats.clear();
            continue;
        }

        if (ins.op == IROp::MOV && ins.dst.isVarOrTemp()) {
            // Track float constants and conversion origins across MOV copies
            std::string dst_name = ins.dst.name;
            if (ins.src1.kind == IROperand::Kind::FloatConst) {
                invalidateVar(dst_name);
                const_floats[dst_name] = ins.src1;
            } else if (ins.src1.isVarOrTemp()) {
                auto cf_it = const_floats.find(ins.src1.name);
                auto cm_it = conv_map.find(ins.src1.name);
                bool has_cf = (cf_it != const_floats.end());
                bool has_cm = (cm_it != conv_map.end());
                IROperand cf_val = has_cf ? cf_it->second : IROperand::none();
                ConvOrigin cm_val = has_cm ? cm_it->second : ConvOrigin{};
                invalidateVar(dst_name);
                if (has_cf) const_floats[dst_name] = cf_val;
                if (has_cm) conv_map[dst_name] = cm_val;
            } else {
                invalidateVar(dst_name);
            }
            continue;
        }

        if (ins.op == IROp::CONV_UNIT) {
            double factor = ins.src2.float_val;

            // Substitute known float constant into src1
            if (ins.src1.isVarOrTemp()) {
                auto cf_it = const_floats.find(ins.src1.name);
                if (cf_it != const_floats.end()) {
                    ins.src1 = cf_it->second;
                }
            }

            // (A) Identity conversion factor == 1.0
            if (isRelApprox(factor, 1.0)) {
                ins.op = IROp::MOV;
                ins.src2 = IROperand::none();
                ins.opt_status = "simplified";
                ins.opt_reason = "Identity unit conversion (factor = 1.0)";
                m.algebraic_simplified++;
                changed = true;
                if (ins.dst.isVarOrTemp()) invalidateVar(ins.dst.name);
                continue;
            }

            // (B) Unit-Conversion Constant Folding: CONV_UNIT dst, C, factor -> MOV dst, C*factor
            if (ins.src1.kind == IROperand::Kind::FloatConst) {
                double folded = ins.src1.float_val * factor;
                std::string old_note = fmtDouble(ins.src1.float_val) + " * " + fmtDouble(factor) + " = " + fmtDouble(folded);
                ins.op = IROp::MOV;
                ins.src1 = IROperand::floatConst(folded);
                ins.src2 = IROperand::none();
                ins.opt_status = "folded";
                ins.opt_reason = "Unit-Conversion Constant Folding (" + old_note + ")";
                m.conv_folded++;
                changed = true;
                if (ins.dst.isVarOrTemp()) {
                    invalidateVar(ins.dst.name);
                    const_floats[ins.dst.name] = ins.src1;
                }
                continue;
            }

            // (C) Redundant / Chained Conversion Elimination
            if (ins.src1.isVarOrTemp()) {
                auto it = conv_map.find(ins.src1.name);
                if (it != conv_map.end()) {
                    ConvOrigin prev = it->second;
                    double combined = prev.factor * factor;
                    if (isRelApprox(combined, 1.0)) {
                        // Round-trip conversion cancels out completely!
                        ins.op = IROp::MOV;
                        ins.src1 = prev.base_src;
                        ins.src2 = IROperand::none();
                        ins.opt_status = "simplified";
                        ins.opt_reason = "Eliminated round-trip unit conversion (" +
                            fmtDouble(prev.factor) + " * " + fmtDouble(factor) + " = 1.0)";
                        m.redundant_conv_eliminated++;
                        changed = true;
                        invalidateVar(ins.dst.name);
                        continue;
                    } else {
                        // Collapse chained conversions into a single factor
                        ins.src1 = prev.base_src;
                        ins.src2 = IROperand::floatConst(combined);
                        ins.opt_status = "simplified";
                        ins.opt_reason = "Collapsed chained unit conversions into factor " + fmtDouble(combined);
                        m.redundant_conv_eliminated++;
                        changed = true;
                        invalidateVar(ins.dst.name);
                        conv_map[ins.dst.name] = ConvOrigin{prev.base_src, combined, ins.comment};
                        continue;
                    }
                }
            }

            // Record this conversion in conv_map for downstream chaining detection
            if (ins.dst.isVarOrTemp()) {
                IROperand src_copy = ins.src1;
                invalidateVar(ins.dst.name);
                conv_map[ins.dst.name] = ConvOrigin{src_copy, factor, ins.comment};
            }
            continue;
        }

        if (ins.writesDst()) {
            invalidateVar(ins.dst.name);
        }
    }

    return changed;
}

// Pass 3: Algebraic Simplification
bool Optimizer::runAlgebraicSimplificationPass(IRFunction& fn, OptimizationMetrics& m) {
    bool changed = false;

    for (auto& ins : fn.instructions) {
        if (ins.op == IROp::ADD) {
            if (ins.src2.kind == IROperand::Kind::FloatConst && isApprox(ins.src2.float_val, 0.0)) {
                ins.op = IROp::MOV; ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic identity (x + 0.0 = x)";
                m.algebraic_simplified++; changed = true;
            } else if (ins.src1.kind == IROperand::Kind::FloatConst && isApprox(ins.src1.float_val, 0.0)) {
                ins.op = IROp::MOV; ins.src1 = ins.src2; ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic identity (0.0 + x = x)";
                m.algebraic_simplified++; changed = true;
            } else if (ins.src2.kind == IROperand::Kind::IntConst && ins.src2.int_val == 0) {
                ins.op = IROp::MOV; ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic identity (x + 0 = x)";
                m.algebraic_simplified++; changed = true;
            } else if (ins.src1.kind == IROperand::Kind::IntConst && ins.src1.int_val == 0) {
                ins.op = IROp::MOV; ins.src1 = ins.src2; ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic identity (0 + x = x)";
                m.algebraic_simplified++; changed = true;
            }
        } else if (ins.op == IROp::SUB) {
            if ((ins.src2.kind == IROperand::Kind::FloatConst && isApprox(ins.src2.float_val, 0.0)) ||
                (ins.src2.kind == IROperand::Kind::IntConst && ins.src2.int_val == 0)) {
                ins.op = IROp::MOV; ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic identity (x - 0 = x)";
                m.algebraic_simplified++; changed = true;
            }
        } else if (ins.op == IROp::MUL) {
            if (ins.src2.kind == IROperand::Kind::FloatConst && isApprox(ins.src2.float_val, 1.0)) {
                ins.op = IROp::MOV; ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic identity (x * 1.0 = x)";
                m.algebraic_simplified++; changed = true;
            } else if (ins.src1.kind == IROperand::Kind::FloatConst && isApprox(ins.src1.float_val, 1.0)) {
                ins.op = IROp::MOV; ins.src1 = ins.src2; ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic identity (1.0 * x = x)";
                m.algebraic_simplified++; changed = true;
            } else if ((ins.src2.kind == IROperand::Kind::FloatConst && isApprox(ins.src2.float_val, 0.0)) ||
                       (ins.src1.kind == IROperand::Kind::FloatConst && isApprox(ins.src1.float_val, 0.0))) {
                ins.op = IROp::MOV; ins.src1 = IROperand::floatConst(0.0); ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic annihilation (x * 0.0 = 0.0)";
                m.algebraic_simplified++; changed = true;
            } else if (ins.src2.kind == IROperand::Kind::IntConst && ins.src2.int_val == 1) {
                ins.op = IROp::MOV; ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic identity (x * 1 = x)";
                m.algebraic_simplified++; changed = true;
            } else if (ins.src1.kind == IROperand::Kind::IntConst && ins.src1.int_val == 1) {
                ins.op = IROp::MOV; ins.src1 = ins.src2; ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic identity (1 * x = x)";
                m.algebraic_simplified++; changed = true;
            } else if ((ins.src2.kind == IROperand::Kind::IntConst && ins.src2.int_val == 0) ||
                       (ins.src1.kind == IROperand::Kind::IntConst && ins.src1.int_val == 0)) {
                ins.op = IROp::MOV; ins.src1 = IROperand::intConst(0); ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic annihilation (x * 0 = 0)";
                m.algebraic_simplified++; changed = true;
            }
        } else if (ins.op == IROp::DIV) {
            if ((ins.src2.kind == IROperand::Kind::FloatConst && isApprox(ins.src2.float_val, 1.0)) ||
                (ins.src2.kind == IROperand::Kind::IntConst && ins.src2.int_val == 1)) {
                ins.op = IROp::MOV; ins.src2 = IROperand::none();
                ins.opt_status = "simplified"; ins.opt_reason = "Algebraic identity (x / 1 = x)";
                m.algebraic_simplified++; changed = true;
            }
        }
    }

    return changed;
}

// Pass 4: Basic-block-safe Constant Propagation, Copy Propagation, & Constant Folding
bool Optimizer::runConstFoldAndPropPass(IRFunction& fn, OptimizationMetrics& m) {
    bool changed = false;

    // Identify immutable scalar constants defined once in the entry block (sound across loops/branches)
    std::unordered_map<std::string, int> write_counts;
    std::unordered_set<std::string> param_names;
    for (const auto& p : fn.params) param_names.insert(p.name);
    for (const auto& ins : fn.instructions) {
        if (ins.writesDst()) write_counts[ins.dst.name]++;
        if (ins.op == IROp::STORE_FIELD || ins.op == IROp::STORE_IDX || ins.op == IROp::COPY_STRUCT) {
            if (ins.dst.isVarOrTemp()) write_counts[ins.dst.name] += 2;
        }
    }
    std::unordered_map<std::string, IROperand> global_consts;
    for (const auto& ins : fn.instructions) {
        if (ins.op == IROp::LABEL || ins.op == IROp::JMP ||
            ins.op == IROp::JMP_IF_FALSE || ins.op == IROp::JMP_IF_TRUE) {
            break; // stop scanning after entry basic block
        }
        if (ins.op == IROp::MOV && ins.dst.isVarOrTemp() &&
            ins.dst.val_type != IRValType::StructPtr &&
            ins.src1.isConst() &&
            !param_names.count(ins.dst.name) &&
            write_counts[ins.dst.name] == 1) {
            global_consts[ins.dst.name] = ins.src1;
        }
    }

    std::unordered_map<std::string, IROperand> const_map;
    std::unordered_map<std::string, IROperand> copy_map;

    auto invalidateVar = [&](const std::string& v) {
        const_map.erase(v);
        copy_map.erase(v);
        for (auto it = copy_map.begin(); it != copy_map.end();) {
            if (it->second.isVarOrTemp() && it->second.name == v) {
                it = copy_map.erase(it);
            } else {
                ++it;
            }
        }
    };

    auto substitute = [&](IROperand& op) {
        if (!op.isVarOrTemp() || op.val_type == IRValType::StructPtr) return;
        auto git = global_consts.find(op.name);
        if (git != global_consts.end()) {
            op = git->second;
            changed = true;
            return;
        }
        auto cit = const_map.find(op.name);
        if (cit != const_map.end()) {
            op = cit->second;
            changed = true;
            return;
        }
        auto cpy = copy_map.find(op.name);
        if (cpy != copy_map.end() && cpy->second.name != op.name) {
            op = cpy->second;
            changed = true;
        }
    };

    for (auto& ins : fn.instructions) {
        if (ins.op == IROp::LABEL) {
            const_map.clear();
            copy_map.clear();
            continue;
        }

        // Substitute into read operands (never substitute struct/array bases!)
        switch (ins.op) {
            case IROp::MOV:
            case IROp::CONV_UNIT:
            case IROp::INT_TO_FLOAT:
            case IROp::NEG:
            case IROp::NOT:
            case IROp::PRINT:
            case IROp::RET:
            case IROp::PARAM:
            case IROp::JMP_IF_FALSE:
            case IROp::JMP_IF_TRUE:
                substitute(ins.src1);
                break;
            case IROp::ADD:
            case IROp::SUB:
            case IROp::MUL:
            case IROp::DIV:
            case IROp::MOD:
            case IROp::CMP_LT:
            case IROp::CMP_LE:
            case IROp::CMP_GT:
            case IROp::CMP_GE:
            case IROp::CMP_EQ:
            case IROp::CMP_NEQ:
                substitute(ins.src1);
                substitute(ins.src2);
                break;
            case IROp::STORE_FIELD:
                substitute(ins.src2); // value stored
                break;
            case IROp::STORE_IDX:
                substitute(ins.src1); // index
                substitute(ins.src2); // value stored
                break;
            case IROp::LOAD_IDX:
                substitute(ins.src2); // index
                break;
            default:
                break;
        }

        // Constant folding
        if (ins.op == IROp::INT_TO_FLOAT && ins.src1.kind == IROperand::Kind::IntConst) {
            double v = static_cast<double>(ins.src1.int_val);
            ins.op = IROp::MOV;
            ins.src1 = IROperand::floatConst(v);
            ins.opt_status = "folded";
            ins.opt_reason = "Constant int->float fold";
            m.constants_folded++;
            changed = true;
        } else if (ins.op == IROp::NEG && ins.src1.kind == IROperand::Kind::FloatConst) {
            ins.op = IROp::MOV;
            ins.src1 = IROperand::floatConst(-ins.src1.float_val);
            ins.opt_status = "folded";
            ins.opt_reason = "Constant negation fold";
            m.constants_folded++;
            changed = true;
        } else if (ins.op == IROp::NEG && ins.src1.kind == IROperand::Kind::IntConst) {
            ins.op = IROp::MOV;
            ins.src1 = IROperand::intConst(-ins.src1.int_val);
            ins.opt_status = "folded";
            ins.opt_reason = "Constant negation fold";
            m.constants_folded++;
            changed = true;
        } else if (ins.op == IROp::NOT && ins.src1.kind == IROperand::Kind::BoolConst) {
            ins.op = IROp::MOV;
            ins.src1 = IROperand::boolConst(!ins.src1.bool_val);
            ins.opt_status = "folded";
            ins.opt_reason = "Constant boolean fold";
            m.constants_folded++;
            changed = true;
        } else if ((ins.op == IROp::ADD || ins.op == IROp::SUB || ins.op == IROp::MUL || ins.op == IROp::DIV) &&
                   ins.src1.kind == IROperand::Kind::FloatConst && ins.src2.kind == IROperand::Kind::FloatConst) {
            double a = ins.src1.float_val, b = ins.src2.float_val;
            if (!(ins.op == IROp::DIV && b == 0.0)) {
                double r = 0.0;
                if (ins.op == IROp::ADD) r = a + b;
                else if (ins.op == IROp::SUB) r = a - b;
                else if (ins.op == IROp::MUL) r = a * b;
                else if (ins.op == IROp::DIV) r = a / b;
                ins.op = IROp::MOV;
                ins.src1 = IROperand::floatConst(r);
                ins.src2 = IROperand::none();
                ins.opt_status = "folded";
                ins.opt_reason = "Constant folding (" + fmtDouble(a) + ", " + fmtDouble(b) + " -> " + fmtDouble(r) + ")";
                m.constants_folded++;
                changed = true;
            }
        } else if ((ins.op == IROp::ADD || ins.op == IROp::SUB || ins.op == IROp::MUL || ins.op == IROp::DIV || ins.op == IROp::MOD) &&
                   ins.src1.kind == IROperand::Kind::IntConst && ins.src2.kind == IROperand::Kind::IntConst) {
            int64_t a = ins.src1.int_val, b = ins.src2.int_val;
            if (!((ins.op == IROp::DIV || ins.op == IROp::MOD) && b == 0)) {
                int64_t r = 0;
                if (ins.op == IROp::ADD) r = a + b;
                else if (ins.op == IROp::SUB) r = a - b;
                else if (ins.op == IROp::MUL) r = a * b;
                else if (ins.op == IROp::DIV) r = a / b;
                else if (ins.op == IROp::MOD) r = a % b;
                ins.op = IROp::MOV;
                ins.src1 = IROperand::intConst(r);
                ins.src2 = IROperand::none();
                ins.opt_status = "folded";
                ins.opt_reason = "Integer constant fold -> " + std::to_string(r);
                m.constants_folded++;
                changed = true;
            }
        } else if ((ins.op == IROp::CMP_LT || ins.op == IROp::CMP_LE || ins.op == IROp::CMP_GT ||
                    ins.op == IROp::CMP_GE || ins.op == IROp::CMP_EQ || ins.op == IROp::CMP_NEQ) &&
                   ins.src1.kind == IROperand::Kind::FloatConst && ins.src2.kind == IROperand::Kind::FloatConst) {
            double a = ins.src1.float_val, b = ins.src2.float_val;
            bool r = false;
            if (ins.op == IROp::CMP_LT) r = a < b;
            else if (ins.op == IROp::CMP_LE) r = a <= b;
            else if (ins.op == IROp::CMP_GT) r = a > b;
            else if (ins.op == IROp::CMP_GE) r = a >= b;
            else if (ins.op == IROp::CMP_EQ) r = a == b;
            else if (ins.op == IROp::CMP_NEQ) r = a != b;
            ins.op = IROp::MOV;
            ins.src1 = IROperand::boolConst(r);
            ins.src2 = IROperand::none();
            ins.opt_status = "folded";
            ins.opt_reason = "Constant comparison fold";
            m.constants_folded++;
            changed = true;
        }

        // Update block tracking maps
        if (ins.op == IROp::JMP || ins.op == IROp::JMP_IF_FALSE ||
            ins.op == IROp::JMP_IF_TRUE || ins.op == IROp::CALL) {
            const_map.clear();
            copy_map.clear();
            continue;
        }

        if (ins.op == IROp::MOV && ins.dst.isVarOrTemp() && ins.dst.val_type != IRValType::StructPtr) {
            std::string dst_name = ins.dst.name;
            if (ins.src1.isConst()) {
                invalidateVar(dst_name);
                const_map[dst_name] = ins.src1;
            } else if (ins.src1.isVarOrTemp() && ins.src1.val_type != IRValType::StructPtr && ins.src1.name != dst_name) {
                IROperand src_copy = ins.src1;
                invalidateVar(dst_name);
                copy_map[dst_name] = src_copy;
            } else {
                invalidateVar(dst_name);
            }
        } else if (ins.writesDst()) {
            invalidateVar(ins.dst.name);
        }
    }

    return changed;
}

// Pass 5: Dead Code Elimination (unreachable code + unused pure defs + self-MOVs)
bool Optimizer::runDeadCodeEliminationPass(IRFunction& fn, OptimizationMetrics& m) {
    bool changed = false;

    // 5a: Remove unreachable code after JMP/RET until next LABEL
    {
        std::vector<IRInstr> kept;
        kept.reserve(fn.instructions.size());
        bool unreachable = false;
        for (auto& ins : fn.instructions) {
            if (ins.op == IROp::LABEL) {
                unreachable = false;
                kept.push_back(std::move(ins));
                continue;
            }
            if (unreachable) {
                m.dead_code_eliminated++;
                changed = true;
                continue;
            }
            bool ends_block = (ins.op == IROp::JMP || ins.op == IROp::RET);
            kept.push_back(std::move(ins));
            if (ends_block) unreachable = true;
        }
        fn.instructions = std::move(kept);
    }

    // 5b: Remove trivial self-moves `MOV x, x`
    {
        std::vector<IRInstr> kept;
        kept.reserve(fn.instructions.size());
        for (auto& ins : fn.instructions) {
            if (ins.op == IROp::MOV && ins.dst.isVarOrTemp() && ins.src1.isVarOrTemp() &&
                ins.dst.name == ins.src1.name) {
                m.dead_code_eliminated++;
                changed = true;
                continue;
            }
            kept.push_back(std::move(ins));
        }
        fn.instructions = std::move(kept);
    }

    // 5c: Count reads of every variable/temp across the function
    std::unordered_set<std::string> used;
    auto markRead = [&](const IROperand& o) {
        if (o.isVarOrTemp()) used.insert(o.name);
    };

    for (const auto& ins : fn.instructions) {
        if (ins.op == IROp::STORE_FIELD || ins.op == IROp::STORE_IDX || ins.op == IROp::COPY_STRUCT) {
            markRead(ins.dst);
            markRead(ins.src1);
            markRead(ins.src2);
        } else {
            markRead(ins.src1);
            markRead(ins.src2);
        }
    }

    std::vector<IRInstr> kept;
    kept.reserve(fn.instructions.size());
    for (auto& ins : fn.instructions) {
        if (!ins.hasSideEffect() && ins.writesDst() && !used.count(ins.dst.name)) {
            m.dead_code_eliminated++;
            changed = true;
            continue;
        }
        kept.push_back(std::move(ins));
    }
    fn.instructions = std::move(kept);

    return changed;
}

OptimizationResult Optimizer::optimize(const IRProgram& raw_ir) {
    OptimizationResult res;
    res.optimized_ir = raw_ir;
    res.metrics.enabled = true;
    res.metrics.raw_instructions = raw_ir.totalInstructions();
    res.metrics.raw_conv_units = raw_ir.countConvUnits();

    const int MAX_ITERS = 10;
    for (int iter = 0; iter < MAX_ITERS; ++iter) {
        bool any_changed = false;
        res.metrics.passes_run++;
        for (auto& fn : res.optimized_ir.functions) {
            any_changed |= runUnitConversionPass(fn, res.metrics);
            any_changed |= runAlgebraicSimplificationPass(fn, res.metrics);
            any_changed |= runConstFoldAndPropPass(fn, res.metrics);
            any_changed |= runDeadCodeEliminationPass(fn, res.metrics);
        }
        if (!any_changed) break;
    }

    res.optimized_ir.reindex();
    res.metrics.optimized_instructions = res.optimized_ir.totalInstructions();
    res.metrics.optimized_conv_units = res.optimized_ir.countConvUnits();
    if (res.metrics.raw_instructions > 0) {
        res.metrics.reduction_percent =
            100.0 * static_cast<double>(res.metrics.raw_instructions - res.metrics.optimized_instructions) /
            static_cast<double>(res.metrics.raw_instructions);
    }

    // Build side-by-side diff mapping each raw IR instruction to its optimized outcome
    std::unordered_map<int, const IRInstr*> surviving;
    for (const auto& fn : res.optimized_ir.functions) {
        for (const auto& ins : fn.instructions) {
            surviving[ins.origin_id] = &ins;
        }
    }

    for (const auto& fn : raw_ir.functions) {
        for (const auto& raw_ins : fn.instructions) {
            IRDiffRow row;
            row.raw_id = raw_ins.id;
            row.func_name = raw_ins.func_name;
            row.raw_text = raw_ins.toText();
            row.raw_op = irOpStr(raw_ins.op);
            row.raw_comment = raw_ins.comment;

            auto it = surviving.find(raw_ins.id);
            if (it == surviving.end()) {
                row.status = "eliminated";
                row.opt_text = "";
                if (raw_ins.op == IROp::CONV_UNIT) {
                    row.reason = "Folded & propagated directly into consumer (unit conversion eliminated)";
                } else {
                    row.reason = "Eliminated by constant propagation / dead code elimination";
                }
            } else {
                const IRInstr* opt_ins = it->second;
                row.opt_text = opt_ins->toText();
                if (opt_ins->toText() == raw_ins.toText()) {
                    row.status = "kept";
                    row.reason = "";
                } else {
                    row.status = (opt_ins->opt_status == "kept") ? "simplified" : opt_ins->opt_status;
                    row.reason = opt_ins->opt_reason.empty() ? "Propagated / simplified operand" : opt_ins->opt_reason;
                }
            }
            res.diff.push_back(std::move(row));
        }
    }

    return res;
}

} // namespace unilang
