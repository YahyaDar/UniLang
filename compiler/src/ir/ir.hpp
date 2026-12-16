#pragma once

#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "common/json.hpp"
#include "semantic/units.hpp"

namespace unilang {

enum class IRValType {
    Void,
    Int,
    Float,
    Bool,
    StructPtr
};

inline std::string irValTypeStr(IRValType t) {
    switch (t) {
        case IRValType::Void: return "void";
        case IRValType::Int: return "int";
        case IRValType::Float: return "float";
        case IRValType::Bool: return "bool";
        case IRValType::StructPtr: return "struct";
    }
    return "void";
}

struct IROperand {
    enum class Kind { None, Var, Temp, IntConst, FloatConst, BoolConst, Label, FuncName };

    Kind kind = Kind::None;
    IRValType val_type = IRValType::Void;
    std::string name;
    int64_t int_val = 0;
    double float_val = 0.0;
    bool bool_val = false;
    int struct_bytes = 0;

    static IROperand none() { return IROperand{}; }

    static IROperand var(std::string n, IRValType vt, int sbytes = 0) {
        IROperand o;
        o.kind = Kind::Var;
        o.val_type = vt;
        o.name = std::move(n);
        o.struct_bytes = sbytes;
        return o;
    }

    static IROperand temp(std::string n, IRValType vt, int sbytes = 0) {
        IROperand o;
        o.kind = Kind::Temp;
        o.val_type = vt;
        o.name = std::move(n);
        o.struct_bytes = sbytes;
        return o;
    }

    static IROperand intConst(int64_t v) {
        IROperand o;
        o.kind = Kind::IntConst;
        o.val_type = IRValType::Int;
        o.int_val = v;
        return o;
    }

    static IROperand floatConst(double v) {
        IROperand o;
        o.kind = Kind::FloatConst;
        o.val_type = IRValType::Float;
        o.float_val = v;
        return o;
    }

    static IROperand boolConst(bool v) {
        IROperand o;
        o.kind = Kind::BoolConst;
        o.val_type = IRValType::Bool;
        o.bool_val = v;
        return o;
    }

    static IROperand label(std::string l) {
        IROperand o;
        o.kind = Kind::Label;
        o.name = std::move(l);
        return o;
    }

    static IROperand funcName(std::string f) {
        IROperand o;
        o.kind = Kind::FuncName;
        o.name = std::move(f);
        return o;
    }

    bool isNone() const { return kind == Kind::None; }
    bool isVarOrTemp() const { return kind == Kind::Var || kind == Kind::Temp; }
    bool isConst() const {
        return kind == Kind::IntConst || kind == Kind::FloatConst || kind == Kind::BoolConst;
    }

    std::string toString() const {
        switch (kind) {
            case Kind::None: return "";
            case Kind::Var:
            case Kind::Temp:
            case Kind::Label:
            case Kind::FuncName:
                return name;
            case Kind::IntConst:
                return std::to_string(int_val);
            case Kind::FloatConst: {
                std::ostringstream oss;
                oss << std::setprecision(10) << float_val;
                std::string s = oss.str();
                if (s.find('.') == std::string::npos && s.find('e') == std::string::npos && s.find('E') == std::string::npos) {
                    s += ".0";
                }
                return s;
            }
            case Kind::BoolConst:
                return bool_val ? "true" : "false";
        }
        return "";
    }
};

enum class IROp {
    MOV,
    COPY_STRUCT,
    CONV_UNIT,
    INT_TO_FLOAT,
    ADD,
    SUB,
    MUL,
    DIV,
    MOD,
    NEG,
    NOT,
    CMP_LT,
    CMP_LE,
    CMP_GT,
    CMP_GE,
    CMP_EQ,
    CMP_NEQ,
    LOAD_FIELD,
    STORE_FIELD,
    LOAD_IDX,
    STORE_IDX,
    LABEL,
    JMP,
    JMP_IF_FALSE,
    JMP_IF_TRUE,
    PARAM,
    CALL,
    RET,
    PRINT,
    EMIT_POINT
};

inline std::string irOpStr(IROp op) {
    switch (op) {
        case IROp::MOV: return "MOV";
        case IROp::COPY_STRUCT: return "COPY_STRUCT";
        case IROp::CONV_UNIT: return "CONV_UNIT";
        case IROp::INT_TO_FLOAT: return "INT_TO_FLOAT";
        case IROp::ADD: return "ADD";
        case IROp::SUB: return "SUB";
        case IROp::MUL: return "MUL";
        case IROp::DIV: return "DIV";
        case IROp::MOD: return "MOD";
        case IROp::NEG: return "NEG";
        case IROp::NOT: return "NOT";
        case IROp::CMP_LT: return "CMP_LT";
        case IROp::CMP_LE: return "CMP_LE";
        case IROp::CMP_GT: return "CMP_GT";
        case IROp::CMP_GE: return "CMP_GE";
        case IROp::CMP_EQ: return "CMP_EQ";
        case IROp::CMP_NEQ: return "CMP_NEQ";
        case IROp::LOAD_FIELD: return "LOAD_FIELD";
        case IROp::STORE_FIELD: return "STORE_FIELD";
        case IROp::LOAD_IDX: return "LOAD_IDX";
        case IROp::STORE_IDX: return "STORE_IDX";
        case IROp::LABEL: return "LABEL";
        case IROp::JMP: return "JMP";
        case IROp::JMP_IF_FALSE: return "JMP_IF_FALSE";
        case IROp::JMP_IF_TRUE: return "JMP_IF_TRUE";
        case IROp::PARAM: return "PARAM";
        case IROp::CALL: return "CALL";
        case IROp::RET: return "RET";
        case IROp::PRINT: return "PRINT";
        case IROp::EMIT_POINT: return "EMIT_POINT";
    }
    return "NOP";
}

struct IRInstr {
    int id = 0;            // sequential index within program
    int origin_id = -1;    // original raw IR id (for before/after optimization diff)
    std::string func_name;
    IROp op = IROp::MOV;
    IROperand dst;
    IROperand src1;
    IROperand src2;
    int extra_bytes = 8;   // elem_bytes for LOAD_IDX/STORE_IDX, or struct bytes for COPY_STRUCT
    std::string comment;   // human-readable annotation (e.g., "km -> m")
    std::string opt_status = "kept"; // "kept", "folded", "simplified", "propagated"
    std::string opt_reason;

    bool hasSideEffect() const {
        switch (op) {
            case IROp::STORE_FIELD:
            case IROp::STORE_IDX:
            case IROp::COPY_STRUCT:
            case IROp::LABEL:
            case IROp::JMP:
            case IROp::JMP_IF_FALSE:
            case IROp::JMP_IF_TRUE:
            case IROp::PARAM:
            case IROp::CALL:
            case IROp::RET:
            case IROp::PRINT:
            case IROp::EMIT_POINT:
                return true;
            default:
                return false;
        }
    }

    bool writesDst() const {
        switch (op) {
            case IROp::MOV:
            case IROp::CONV_UNIT:
            case IROp::INT_TO_FLOAT:
            case IROp::ADD:
            case IROp::SUB:
            case IROp::MUL:
            case IROp::DIV:
            case IROp::MOD:
            case IROp::NEG:
            case IROp::NOT:
            case IROp::CMP_LT:
            case IROp::CMP_LE:
            case IROp::CMP_GT:
            case IROp::CMP_GE:
            case IROp::CMP_EQ:
            case IROp::CMP_NEQ:
            case IROp::LOAD_FIELD:
            case IROp::LOAD_IDX:
                return dst.isVarOrTemp();
            case IROp::CALL:
                return dst.isVarOrTemp();
            default:
                return false;
        }
    }

    std::string toText() const {
        std::ostringstream oss;
        switch (op) {
            case IROp::LABEL:
                oss << src1.toString() << ":";
                break;
            case IROp::JMP:
                oss << "JMP " << src1.toString();
                break;
            case IROp::JMP_IF_FALSE:
                oss << "JMP_IF_FALSE " << src1.toString() << ", " << src2.toString();
                break;
            case IROp::JMP_IF_TRUE:
                oss << "JMP_IF_TRUE " << src1.toString() << ", " << src2.toString();
                break;
            case IROp::PARAM:
                oss << "PARAM " << src1.toString();
                break;
            case IROp::CALL:
                if (!dst.isNone()) oss << "CALL " << dst.toString() << ", " << src1.toString() << ", " << src2.toString();
                else oss << "CALL " << src1.toString() << ", " << src2.toString();
                break;
            case IROp::RET:
                if (!src1.isNone()) oss << "RET " << src1.toString();
                else oss << "RET";
                break;
            case IROp::PRINT:
                oss << "PRINT " << src1.toString();
                break;
            case IROp::EMIT_POINT:
                oss << "EMIT_POINT " << src1.toString();
                break;
            case IROp::MOV:
            case IROp::INT_TO_FLOAT:
            case IROp::NEG:
            case IROp::NOT:
                oss << irOpStr(op) << " " << dst.toString() << ", " << src1.toString();
                break;
            case IROp::COPY_STRUCT:
                oss << "COPY_STRUCT " << dst.toString() << ", " << src1.toString() << ", " << extra_bytes;
                break;
            case IROp::STORE_FIELD:
                oss << "STORE_FIELD " << dst.toString() << "[+" << src1.toString() << "], " << src2.toString();
                break;
            case IROp::LOAD_FIELD:
                oss << "LOAD_FIELD " << dst.toString() << ", " << src1.toString() << "[+" << src2.toString() << "]";
                break;
            case IROp::STORE_IDX:
                oss << "STORE_IDX " << dst.toString() << "[" << src1.toString() << "], " << src2.toString();
                break;
            case IROp::LOAD_IDX:
                oss << "LOAD_IDX " << dst.toString() << ", " << src1.toString() << "[" << src2.toString() << "]";
                break;
            default:
                oss << irOpStr(op) << " " << dst.toString() << ", " << src1.toString() << ", " << src2.toString();
                break;
        }
        return oss.str();
    }

    Json toJson() const {
        Json j = Json::object();
        j.set("id", id);
        j.set("origin_id", origin_id);
        j.set("func", func_name);
        j.set("op", irOpStr(op));
        j.set("dst", dst.toString());
        j.set("src1", src1.toString());
        j.set("src2", src2.toString());
        j.set("text", toText());
        if (!comment.empty()) j.set("comment", comment);
        j.set("opt_status", opt_status);
        if (!opt_reason.empty()) j.set("opt_reason", opt_reason);
        return j;
    }
};

struct IRVarDecl {
    std::string name;
    IRValType val_type = IRValType::Int;
    int byte_size = 8;
    bool is_param = false;
    bool is_struct_local = false;     // local struct allocated inline on stack
    bool is_struct_ptr_param = false; // struct param passed via pointer
    bool is_array = false;
    int array_size = 0;
    int elem_bytes = 8;
};

struct IRFunction {
    std::string name;
    IRValType return_type = IRValType::Void;
    int return_struct_bytes = 0;
    std::vector<IRVarDecl> params;
    std::vector<IRVarDecl> locals;
    std::vector<IRInstr> instructions;
};

struct IRProgram {
    std::vector<IRFunction> functions;

    void reindex() {
        int idx = 0;
        for (auto& fn : functions) {
            for (auto& ins : fn.instructions) {
                ins.id = idx++;
                if (ins.origin_id < 0) ins.origin_id = ins.id;
            }
        }
    }

    int totalInstructions() const {
        int n = 0;
        for (const auto& fn : functions) n += static_cast<int>(fn.instructions.size());
        return n;
    }

    int countConvUnits() const {
        int n = 0;
        for (const auto& fn : functions) {
            for (const auto& ins : fn.instructions) {
                if (ins.op == IROp::CONV_UNIT) ++n;
            }
        }
        return n;
    }

    Json toJson() const {
        Json arr = Json::array();
        for (const auto& fn : functions) {
            for (const auto& ins : fn.instructions) {
                arr.push_back(ins.toJson());
            }
        }
        return arr;
    }
};

} // namespace unilang
