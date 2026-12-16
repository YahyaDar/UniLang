#include "ir/ir_generator.hpp"

#include <iomanip>
#include <sstream>

namespace unilang {

IRValType IRGenerator::toIRValType(const TypeInfo& t) {
    switch (t.kind) {
        case TypeKind::Void: return IRValType::Void;
        case TypeKind::Int: return IRValType::Int;
        case TypeKind::Bool: return IRValType::Bool;
        case TypeKind::Float: return IRValType::Float;
        case TypeKind::Struct:
        case TypeKind::Array:
            return IRValType::StructPtr;
        default:
            return IRValType::Int;
    }
}

std::string IRGenerator::newTempName() {
    return "t" + std::to_string(temp_counter_++);
}

std::string IRGenerator::newLabel(const std::string& prefix) {
    return prefix + "_" + std::to_string(label_counter_++);
}

std::string IRGenerator::makeUniqueVarName(const std::string& src_name) {
    int c = name_counts_[src_name]++;
    if (c == 0) return src_name;
    return src_name + "_" + std::to_string(c);
}

void IRGenerator::pushScope() {
    scopes_.emplace_back();
}

void IRGenerator::popScope() {
    if (!scopes_.empty()) scopes_.pop_back();
}

const IRGenerator::ScopedVar* IRGenerator::lookupVar(const std::string& src_name) const {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        auto f = it->find(src_name);
        if (f != it->end()) return &f->second;
    }
    return nullptr;
}

void IRGenerator::declareLocalVar(const std::string& src_name, const TypeInfo& type, bool is_param) {
    std::string ir_name = makeUniqueVarName(src_name);
    scopes_.back()[src_name] = ScopedVar{ir_name, type};

    IRVarDecl decl;
    decl.name = ir_name;
    decl.val_type = toIRValType(type);
    decl.is_param = is_param;

    if (type.isStruct()) {
        decl.byte_size = sem_->typeByteSize(type);
        if (is_param) {
            decl.is_struct_ptr_param = true;
        } else {
            decl.is_struct_local = true;
        }
    } else if (type.isArray()) {
        decl.is_array = true;
        decl.array_size = type.array_size;
        decl.elem_bytes = sem_->typeByteSize(*type.elem_type);
        decl.byte_size = decl.array_size * decl.elem_bytes;
    } else {
        decl.byte_size = 8;
    }

    if (is_param) cur_func_->params.push_back(decl);
    else cur_func_->locals.push_back(decl);
}

void IRGenerator::emit(IROp op, IROperand dst, IROperand src1, IROperand src2, std::string comment, int extra_bytes) {
    IRInstr ins;
    ins.func_name = cur_func_->name;
    ins.op = op;
    ins.dst = std::move(dst);
    ins.src1 = std::move(src1);
    ins.src2 = std::move(src2);
    ins.extra_bytes = extra_bytes;
    ins.comment = std::move(comment);
    cur_func_->instructions.push_back(std::move(ins));
}

IRProgram IRGenerator::generate(const Program& program, const SemanticResult& sem) {
    sem_ = &sem;
    IRProgram prog;

    for (const auto& fn : program.functions) {
        IRFunction irfn;
        irfn.name = fn->name;
        irfn.return_type = toIRValType(fn->resolved_return_type);
        if (fn->resolved_return_type.isStruct()) {
            irfn.return_struct_bytes = sem.typeByteSize(fn->resolved_return_type);
        }

        prog.functions.push_back(std::move(irfn));
        cur_func_ = &prog.functions.back();
        temp_counter_ = 0;
        name_counts_.clear();
        scopes_.clear();
        pushScope();

        for (const auto& p : fn->params) {
            declareLocalVar(p.name, p.resolved_type, true);
        }

        if (fn->body) {
            for (const auto& s : fn->body->stmts) {
                if (s) genStmt(*s);
            }
        }

        // Ensure void functions end cleanly with RET
        if (cur_func_->return_type == IRValType::Void) {
            if (cur_func_->instructions.empty() || cur_func_->instructions.back().op != IROp::RET) {
                emit(IROp::RET, IROperand::none());
            }
        }

        popScope();
        cur_func_ = nullptr;
    }

    prog.reindex();
    return prog;
}

bool IRGenerator::resolveStructFieldChain(const Expr& expr, std::string& base_ir_name, int& total_offset) {
    if (auto* id = dynamic_cast<const IdentExpr*>(&expr)) {
        const ScopedVar* sv = lookupVar(id->name);
        if (!sv) return false;
        base_ir_name = sv->ir_name;
        total_offset = 0;
        return true;
    }
    if (auto* fa = dynamic_cast<const FieldAccessExpr*>(&expr)) {
        int inner_off = 0;
        if (!resolveStructFieldChain(*fa->object, base_ir_name, inner_off)) return false;
        total_offset = inner_off + fa->field_offset;
        return true;
    }
    return false;
}

void IRGenerator::genStmt(const Stmt& stmt) {
    if (auto* b = dynamic_cast<const BlockStmt*>(&stmt)) {
        pushScope();
        for (const auto& s : b->stmts) {
            if (s) genStmt(*s);
        }
        popScope();
        return;
    }
    if (auto* vd = dynamic_cast<const VarDeclStmt*>(&stmt)) {
        declareLocalVar(vd->name, vd->resolved_type, false);
        const ScopedVar* sv = lookupVar(vd->name);
        if (vd->init) {
            IROperand rhs = genExpr(*vd->init);
            if (vd->resolved_type.isStruct()) {
                int sbytes = sem_->typeByteSize(vd->resolved_type);
                emit(IROp::COPY_STRUCT, IROperand::var(sv->ir_name, IRValType::StructPtr, sbytes),
                     rhs, IROperand::none(), "struct init " + vd->name, sbytes);
            } else {
                std::string note = vd->is_let ? ("inferred " + vd->resolved_type.toString()) : "";
                emit(IROp::MOV, IROperand::var(sv->ir_name, toIRValType(vd->resolved_type)),
                     rhs, IROperand::none(), note);
            }
        }
        return;
    }
    if (auto* es = dynamic_cast<const ExprStmt*>(&stmt)) {
        if (es->expr) genExpr(*es->expr);
        return;
    }
    if (auto* ifs = dynamic_cast<const IfStmt*>(&stmt)) {
        IROperand cond = genExpr(*ifs->condition);
        if (ifs->else_branch) {
            std::string l_else = newLabel("L_else");
            std::string l_end = newLabel("L_endif");
            emit(IROp::JMP_IF_FALSE, IROperand::none(), cond, IROperand::label(l_else));
            genStmt(*ifs->then_branch);
            emit(IROp::JMP, IROperand::none(), IROperand::label(l_end));
            emit(IROp::LABEL, IROperand::none(), IROperand::label(l_else));
            genStmt(*ifs->else_branch);
            emit(IROp::LABEL, IROperand::none(), IROperand::label(l_end));
        } else {
            std::string l_end = newLabel("L_endif");
            emit(IROp::JMP_IF_FALSE, IROperand::none(), cond, IROperand::label(l_end));
            genStmt(*ifs->then_branch);
            emit(IROp::LABEL, IROperand::none(), IROperand::label(l_end));
        }
        return;
    }
    if (auto* ws = dynamic_cast<const WhileStmt*>(&stmt)) {
        std::string l_cond = newLabel("L_while_cond");
        std::string l_end = newLabel("L_while_end");
        emit(IROp::LABEL, IROperand::none(), IROperand::label(l_cond));
        IROperand cond = genExpr(*ws->condition);
        emit(IROp::JMP_IF_FALSE, IROperand::none(), cond, IROperand::label(l_end));
        genStmt(*ws->body);
        emit(IROp::JMP, IROperand::none(), IROperand::label(l_cond));
        emit(IROp::LABEL, IROperand::none(), IROperand::label(l_end));
        return;
    }
    if (auto* fs = dynamic_cast<const ForStmt*>(&stmt)) {
        pushScope();
        if (fs->init) genStmt(*fs->init);
        std::string l_cond = newLabel("L_for_cond");
        std::string l_end = newLabel("L_for_end");
        emit(IROp::LABEL, IROperand::none(), IROperand::label(l_cond));
        if (fs->condition) {
            IROperand cond = genExpr(*fs->condition);
            emit(IROp::JMP_IF_FALSE, IROperand::none(), cond, IROperand::label(l_end));
        }
        if (fs->body) genStmt(*fs->body);
        if (fs->update) genExpr(*fs->update);
        emit(IROp::JMP, IROperand::none(), IROperand::label(l_cond));
        emit(IROp::LABEL, IROperand::none(), IROperand::label(l_end));
        popScope();
        return;
    }
    if (auto* rs = dynamic_cast<const ReturnStmt*>(&stmt)) {
        if (rs->value) {
            IROperand val = genExpr(*rs->value);
            emit(IROp::RET, IROperand::none(), val);
        } else {
            emit(IROp::RET, IROperand::none());
        }
        return;
    }
}

IROperand IRGenerator::genExpr(const Expr& expr) {
    if (auto* il = dynamic_cast<const IntLiteralExpr*>(&expr)) {
        return IROperand::intConst(il->value);
    }
    if (auto* fl = dynamic_cast<const FloatLiteralExpr*>(&expr)) {
        return IROperand::floatConst(fl->value);
    }
    if (auto* bl = dynamic_cast<const BoolLiteralExpr*>(&expr)) {
        return IROperand::boolConst(bl->value);
    }
    if (auto* id = dynamic_cast<const IdentExpr*>(&expr)) {
        const ScopedVar* sv = lookupVar(id->name);
        int sbytes = sv->type.isStruct() ? sem_->typeByteSize(sv->type) : 0;
        return IROperand::var(sv->ir_name, toIRValType(sv->type), sbytes);
    }
    if (auto* uc = dynamic_cast<const UnitConvertExpr*>(&expr)) {
        IROperand inner = genExpr(*uc->inner);
        IROperand dst = IROperand::temp(newTempName(), IRValType::Float);
        std::string note = uc->from_unit + " -> " + uc->to_unit;
        emit(IROp::CONV_UNIT, dst, inner, IROperand::floatConst(uc->scale_factor), note);
        return dst;
    }
    if (auto* i2f = dynamic_cast<const IntToFloatExpr*>(&expr)) {
        IROperand inner = genExpr(*i2f->inner);
        IROperand dst = IROperand::temp(newTempName(), IRValType::Float);
        emit(IROp::INT_TO_FLOAT, dst, inner, IROperand::none(), "int -> float");
        return dst;
    }
    if (auto* un = dynamic_cast<const UnaryExpr*>(&expr)) {
        IROperand inner = genExpr(*un->operand);
        if (un->op == "+") return inner;
        IRValType vt = toIRValType(un->resolved_type);
        IROperand dst = IROperand::temp(newTempName(), vt);
        if (un->op == "-") emit(IROp::NEG, dst, inner);
        else if (un->op == "!") emit(IROp::NOT, dst, inner);
        return dst;
    }
    if (auto* fa = dynamic_cast<const FieldAccessExpr*>(&expr)) {
        std::string base_var;
        int offset = 0;
        if (resolveStructFieldChain(*fa, base_var, offset)) {
            IRValType vt = toIRValType(fa->resolved_type);
            IROperand dst = IROperand::temp(newTempName(), vt);
            emit(IROp::LOAD_FIELD, dst, IROperand::var(base_var, IRValType::StructPtr),
                 IROperand::intConst(offset), "." + fa->field);
            return dst;
        }
        return IROperand::floatConst(0.0);
    }
    if (auto* ai = dynamic_cast<const ArrayIndexExpr*>(&expr)) {
        IROperand arr = genExpr(*ai->array_expr);
        IROperand idx = genExpr(*ai->index_expr);
        IRValType vt = toIRValType(ai->resolved_type);
        IROperand dst = IROperand::temp(newTempName(), vt);
        emit(IROp::LOAD_IDX, dst, arr, idx, "", ai->elem_byte_size);
        return dst;
    }
    if (auto* asgn = dynamic_cast<const AssignExpr*>(&expr)) {
        IROperand rhs = genExpr(*asgn->value);
        if (auto* id = dynamic_cast<const IdentExpr*>(asgn->target.get())) {
            const ScopedVar* sv = lookupVar(id->name);
            if (sv->type.isStruct()) {
                int sbytes = sem_->typeByteSize(sv->type);
                emit(IROp::COPY_STRUCT, IROperand::var(sv->ir_name, IRValType::StructPtr, sbytes),
                     rhs, IROperand::none(), "", sbytes);
            } else {
                emit(IROp::MOV, IROperand::var(sv->ir_name, toIRValType(sv->type)), rhs);
            }
            return rhs;
        }
        if (auto* fa = dynamic_cast<const FieldAccessExpr*>(asgn->target.get())) {
            std::string base_var;
            int offset = 0;
            if (resolveStructFieldChain(*fa, base_var, offset)) {
                emit(IROp::STORE_FIELD, IROperand::var(base_var, IRValType::StructPtr),
                     IROperand::intConst(offset), rhs, "." + fa->field);
            }
            return rhs;
        }
        if (auto* ai = dynamic_cast<const ArrayIndexExpr*>(asgn->target.get())) {
            IROperand arr = genExpr(*ai->array_expr);
            IROperand idx = genExpr(*ai->index_expr);
            emit(IROp::STORE_IDX, arr, idx, rhs, "", ai->elem_byte_size);
            return rhs;
        }
        return rhs;
    }
    if (auto* bin = dynamic_cast<const BinaryExpr*>(&expr)) {
        // Short-circuit && and ||
        if (bin->op == "&&") {
            IROperand res = IROperand::temp(newTempName(), IRValType::Bool);
            std::string l_end = newLabel("L_and_end");
            IROperand lhs = genExpr(*bin->left);
            emit(IROp::MOV, res, IROperand::boolConst(false));
            emit(IROp::JMP_IF_FALSE, IROperand::none(), lhs, IROperand::label(l_end));
            IROperand rhs = genExpr(*bin->right);
            emit(IROp::MOV, res, rhs);
            emit(IROp::LABEL, IROperand::none(), IROperand::label(l_end));
            return res;
        }
        if (bin->op == "||") {
            IROperand res = IROperand::temp(newTempName(), IRValType::Bool);
            std::string l_end = newLabel("L_or_end");
            IROperand lhs = genExpr(*bin->left);
            emit(IROp::MOV, res, IROperand::boolConst(true));
            emit(IROp::JMP_IF_TRUE, IROperand::none(), lhs, IROperand::label(l_end));
            IROperand rhs = genExpr(*bin->right);
            emit(IROp::MOV, res, rhs);
            emit(IROp::LABEL, IROperand::none(), IROperand::label(l_end));
            return res;
        }

        IROperand lhs = genExpr(*bin->left);
        IROperand rhs = genExpr(*bin->right);
        IRValType dst_vt = toIRValType(bin->resolved_type);
        IROperand dst = IROperand::temp(newTempName(), dst_vt);

        IROp op = IROp::ADD;
        if (bin->op == "+") op = IROp::ADD;
        else if (bin->op == "-") op = IROp::SUB;
        else if (bin->op == "*") op = IROp::MUL;
        else if (bin->op == "/") op = IROp::DIV;
        else if (bin->op == "%") op = IROp::MOD;
        else if (bin->op == "<") op = IROp::CMP_LT;
        else if (bin->op == "<=") op = IROp::CMP_LE;
        else if (bin->op == ">") op = IROp::CMP_GT;
        else if (bin->op == ">=") op = IROp::CMP_GE;
        else if (bin->op == "==") op = IROp::CMP_EQ;
        else if (bin->op == "!=") op = IROp::CMP_NEQ;

        std::string note;
        if (bin->resolved_type.isFloat() && (bin->op == "*" || bin->op == "/")) {
            note = "unit: " + bin->resolved_type.unit.name;
        }
        emit(op, dst, lhs, rhs, note);
        return dst;
    }
    if (auto* call = dynamic_cast<const CallExpr*>(&expr)) {
        std::vector<IROperand> arg_ops;
        arg_ops.reserve(call->args.size());
        for (const auto& a : call->args) {
            arg_ops.push_back(genExpr(*a));
        }

        if (call->callee == "print") {
            emit(IROp::PRINT, IROperand::none(), arg_ops[0]);
            return IROperand::none();
        }
        if (call->callee == "emit_point") {
            for (const auto& ao : arg_ops) {
                emit(IROp::PARAM, IROperand::none(), ao);
            }
            emit(IROp::EMIT_POINT, IROperand::none(), IROperand::intConst(static_cast<int64_t>(arg_ops.size())));
            return IROperand::none();
        }

        for (const auto& ao : arg_ops) {
            emit(IROp::PARAM, IROperand::none(), ao);
        }
        IRValType ret_vt = toIRValType(call->resolved_type);
        if (ret_vt == IRValType::Void) {
            emit(IROp::CALL, IROperand::none(), IROperand::funcName(call->callee),
                 IROperand::intConst(static_cast<int64_t>(arg_ops.size())));
            return IROperand::none();
        } else {
            int sbytes = call->resolved_type.isStruct() ? sem_->typeByteSize(call->resolved_type) : 0;
            IROperand dst = IROperand::temp(newTempName(), ret_vt, sbytes);
            emit(IROp::CALL, dst, IROperand::funcName(call->callee),
                 IROperand::intConst(static_cast<int64_t>(arg_ops.size())));
            return dst;
        }
    }

    return IROperand::none();
}

} // namespace unilang
