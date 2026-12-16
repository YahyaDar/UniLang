#include "semantic/semantic_analyzer.hpp"

#include <cmath>
#include <sstream>

namespace unilang {

int SemanticResult::typeByteSize(const TypeInfo& t) const {
    switch (t.kind) {
        case TypeKind::Int:
        case TypeKind::Bool:
        case TypeKind::Float:
            return 8;
        case TypeKind::Struct: {
            auto it = structs.find(t.struct_name);
            return it != structs.end() ? it->second.total_bytes : 8;
        }
        case TypeKind::Array:
            return t.elem_type ? t.array_size * typeByteSize(*t.elem_type) : 8;
        default:
            return 8;
    }
}

Json SemanticResult::toJson() const {
    Json j = Json::object();

    Json sym_arr = Json::array();
    for (const auto& s : symbols) sym_arr.push_back(s.toJson());
    j.set("symbols", std::move(sym_arr));

    Json st_arr = Json::array();
    for (const auto& name : struct_order) {
        st_arr.push_back(structs.at(name).toJson());
    }
    j.set("structs", std::move(st_arr));

    Json fn_arr = Json::array();
    for (const auto& name : func_order) {
        fn_arr.push_back(functions.at(name).toJson());
    }
    j.set("functions", std::move(fn_arr));

    Json conv_arr = Json::array();
    for (const auto& c : conversions) conv_arr.push_back(c.toJson());
    j.set("conversions", std::move(conv_arr));

    Json chan_arr = Json::array();
    for (const auto& ch : emit_channels) chan_arr.push_back(ch.toJson());
    j.set("emit_channels", std::move(chan_arr));

    Json err_arr = Json::array();
    for (const auto& e : errors) err_arr.push_back(e.toJson());
    j.set("errors", std::move(err_arr));

    return j;
}

void SemanticAnalyzer::addError(SourceLoc loc, const std::string& msg, const std::string& detail,
                                const std::string& ltype, const std::string& ldim,
                                const std::string& rtype, const std::string& rdim) {
    result_.errors.push_back(Diagnostic{
        "semantic", "error", loc.line, loc.col, msg, detail, ltype, ldim, rtype, rdim
    });
}

int SemanticAnalyzer::computeByteSize(const TypeInfo& t) const {
    return result_.typeByteSize(t);
}

bool SemanticAnalyzer::evalUnitExpr(const UnitExpr& uexpr, Unit& out_unit) {
    switch (uexpr.kind) {
        case UnitExpr::Kind::DimOne:
            out_unit = Unit::dimensionless();
            return true;
        case UnitExpr::Kind::Atom: {
            if (!UnitRegistry::instance().lookup(uexpr.symbol, out_unit)) {
                addError(uexpr.loc,
                    "Unknown physical unit '" + uexpr.symbol + "'",
                    "Supported units include: m, km, cm, mm, ft, mi, kg, g, mg, lb, s, ms, min, hr, m3, L, mL, N, kN, lbf, J, W, 1");
                return false;
            }
            return true;
        }
        case UnitExpr::Kind::Mul: {
            Unit l, r;
            if (!evalUnitExpr(*uexpr.left, l) || !evalUnitExpr(*uexpr.right, r)) return false;
            out_unit = Unit::multiply(l, r);
            out_unit.name = uexpr.toSourceString();
            return true;
        }
        case UnitExpr::Kind::Div: {
            Unit l, r;
            if (!evalUnitExpr(*uexpr.left, l) || !evalUnitExpr(*uexpr.right, r)) return false;
            out_unit = Unit::divide(l, r);
            out_unit.name = uexpr.toSourceString();
            return true;
        }
        case UnitExpr::Kind::Pow: {
            Unit base;
            if (!evalUnitExpr(*uexpr.left, base)) return false;
            out_unit = Unit::power(base, uexpr.exponent);
            out_unit.name = uexpr.toSourceString();
            return true;
        }
    }
    return false;
}

TypeInfo SemanticAnalyzer::resolveTypeSpec(const TypeSpec& ts) {
    switch (ts.kind) {
        case TypeSpec::Kind::Void:
            return TypeInfo::makeVoid();
        case TypeSpec::Kind::Int:
            return TypeInfo::makeInt();
        case TypeSpec::Kind::Bool:
            return TypeInfo::makeBool();
        case TypeSpec::Kind::Float: {
            if (!ts.unit_expr) return TypeInfo::makePlainFloat();
            Unit u;
            if (!evalUnitExpr(*ts.unit_expr, u)) return TypeInfo::makeError();
            u.name = ts.unit_expr->toSourceString();
            return TypeInfo::makeFloat(u);
        }
        case TypeSpec::Kind::StructName: {
            if (!result_.structs.count(ts.struct_name)) {
                addError(ts.loc, "Unknown struct type '" + ts.struct_name + "'");
                return TypeInfo::makeError();
            }
            return TypeInfo::makeStruct(ts.struct_name);
        }
        case TypeSpec::Kind::Array: {
            if (ts.array_size <= 0) {
                addError(ts.loc, "Array size must be a positive integer");
                return TypeInfo::makeError();
            }
            TypeInfo elem = resolveTypeSpec(*ts.elem_type);
            if (elem.isError()) return TypeInfo::makeError();
            if (elem.isVoid()) {
                addError(ts.loc, "Cannot declare an array of 'void'");
                return TypeInfo::makeError();
            }
            if (elem.isArray()) {
                addError(ts.loc, "Multi-dimensional arrays are not supported directly");
                return TypeInfo::makeError();
            }
            return TypeInfo::makeArray(elem, ts.array_size);
        }
    }
    return TypeInfo::makeError();
}

SemanticResult SemanticAnalyzer::analyze(Program& program) {
    result_ = SemanticResult{};
    symtab_ = ScopedSymbolTable{};
    symtab_.pushScope("global");

    // ---------------------------------------------------------
    // Pass 1: Register struct names, then resolve field layouts
    // ---------------------------------------------------------
    for (auto& s : program.structs) {
        if (result_.structs.count(s->name)) {
            addError(s->loc, "Duplicate struct declaration '" + s->name + "'");
            continue;
        }
        StructTypeInfo info;
        info.name = s->name;
        info.line = s->loc.line;
        result_.structs[s->name] = info;
        result_.struct_order.push_back(s->name);
    }

    for (auto& s : program.structs) {
        auto& info = result_.structs[s->name];
        int offset = 0;
        std::unordered_map<std::string, bool> seen_fields;
        for (auto& f : s->fields) {
            if (seen_fields.count(f.name)) {
                addError(f.loc, "Duplicate field '" + f.name + "' in struct '" + s->name + "'");
                continue;
            }
            seen_fields[f.name] = true;
            TypeInfo ftype = resolveTypeSpec(*f.type_spec);
            if (ftype.isVoid()) {
                addError(f.loc, "Struct field '" + f.name + "' cannot have type 'void'");
                ftype = TypeInfo::makeError();
            }
            if (ftype.isStruct() && ftype.struct_name == s->name) {
                addError(f.loc, "Recursive struct field '" + f.name + "' in struct '" + s->name + "'");
                ftype = TypeInfo::makeError();
            }
            int fbytes = computeByteSize(ftype);
            f.resolved_type = ftype;
            f.offset = offset;
            info.fields.push_back(StructFieldInfo{f.name, ftype, offset, fbytes});
            offset += fbytes;
        }
        info.total_bytes = offset > 0 ? offset : 8;
        s->total_bytes = info.total_bytes;
    }

    // ---------------------------------------------------------
    // Pass 2: Register function signatures
    // ---------------------------------------------------------
    auto isBuiltin = [](const std::string& n) {
        return n == "print" || n == "emit_point" || n == "sqrt" || n == "sin" || n == "cos" || n == "abs";
    };

    for (auto& fn : program.functions) {
        if (isBuiltin(fn->name)) {
            addError(fn->loc, "Cannot redefine built-in function '" + fn->name + "'");
            continue;
        }
        if (result_.functions.count(fn->name)) {
            addError(fn->loc, "Duplicate function declaration '" + fn->name + "'");
            continue;
        }

        FuncSignature sig;
        sig.name = fn->name;
        sig.line = fn->loc.line;
        sig.return_type = resolveTypeSpec(*fn->return_type);
        fn->resolved_return_type = sig.return_type;
        if (sig.return_type.isArray()) {
            addError(fn->loc, "Functions cannot return raw fixed-size arrays directly");
        }

        for (auto& p : fn->params) {
            TypeInfo pt = resolveTypeSpec(*p.type_spec);
            if (pt.isVoid()) {
                addError(p.loc, "Parameter '" + p.name + "' cannot have type 'void'");
                pt = TypeInfo::makeError();
            }
            p.resolved_type = pt;
            sig.params.emplace_back(p.name, pt);
        }

        result_.functions[fn->name] = sig;
        result_.func_order.push_back(fn->name);
    }

    if (!result_.functions.count("main")) {
        addError(SourceLoc{1, 1}, "Missing entry point function 'main'",
                 "UniLang programs must define 'func void main() { ... }'");
    }

    // ---------------------------------------------------------
    // Pass 3: Type-check function bodies
    // ---------------------------------------------------------
    for (auto& fn : program.functions) {
        if (!result_.functions.count(fn->name)) continue;
        current_func_ = &result_.functions[fn->name];
        symtab_.pushScope("func:" + fn->name);

        for (const auto& p : fn->params) {
            SymbolEntry entry;
            entry.name = p.name;
            entry.scope_name = "func:" + fn->name;
            entry.kind = "param";
            entry.type = p.resolved_type;
            entry.line = p.loc.line;
            entry.col = p.loc.col;
            if (!symtab_.declare(entry)) {
                addError(p.loc, "Duplicate parameter name '" + p.name + "' in function '" + fn->name + "'");
            }
        }

        if (fn->body) {
            analyzeBlock(*fn->body, false);
        }

        symtab_.popScope();
        current_func_ = nullptr;
    }

    symtab_.popScope();
    result_.symbols = symtab_.allRecordedSymbols();
    result_.success = result_.errors.empty();
    return result_;
}

void SemanticAnalyzer::analyzeBlock(BlockStmt& block, bool push_scope) {
    if (push_scope) {
        symtab_.pushScope(symtab_.currentScopeName() + "::block_" + std::to_string(++block_counter_));
    }
    for (auto& s : block.stmts) {
        if (s) analyzeStmt(*s);
    }
    if (push_scope) {
        symtab_.popScope();
    }
}

void SemanticAnalyzer::analyzeStmt(Stmt& stmt) {
    if (auto* b = dynamic_cast<BlockStmt*>(&stmt)) {
        analyzeBlock(*b, true);
        return;
    }
    if (auto* vd = dynamic_cast<VarDeclStmt*>(&stmt)) {
        TypeInfo var_type;
        if (vd->is_let) {
            if (!vd->init) {
                addError(vd->loc, "'let' declaration '" + vd->name + "' requires an initializer");
                var_type = TypeInfo::makeError();
            } else {
                analyzeExpr(vd->init);
                var_type = vd->init->resolved_type;
                if (var_type.isVoid()) {
                    addError(vd->loc, "Cannot infer type for '" + vd->name + "' from a 'void' expression");
                    var_type = TypeInfo::makeError();
                }
            }
        } else {
            var_type = resolveTypeSpec(*vd->type_spec);
            if (var_type.isVoid()) {
                addError(vd->loc, "Variable '" + vd->name + "' cannot have type 'void'");
                var_type = TypeInfo::makeError();
            }
            if (vd->init) {
                analyzeExpr(vd->init);
                checkAssignable(var_type, vd->init, vd->loc, "initialization of '" + vd->name + "'");
            }
        }

        vd->resolved_type = var_type;

        SymbolEntry entry;
        entry.name = vd->name;
        entry.scope_name = symtab_.currentScopeName();
        entry.kind = vd->is_let ? "let (inferred)" : "var";
        entry.type = var_type;
        entry.line = vd->loc.line;
        entry.col = vd->loc.col;
        if (!symtab_.declare(entry)) {
            addError(vd->loc, "Redeclaration of variable '" + vd->name + "' in the same scope");
        }
        return;
    }
    if (auto* es = dynamic_cast<ExprStmt*>(&stmt)) {
        if (es->expr) analyzeExpr(es->expr);
        return;
    }
    if (auto* ifs = dynamic_cast<IfStmt*>(&stmt)) {
        analyzeExpr(ifs->condition);
        if (!ifs->condition->resolved_type.isError() && !ifs->condition->resolved_type.isBool()) {
            addError(ifs->condition->loc,
                "Condition of 'if' statement must have type 'bool', got '" + ifs->condition->resolved_type.toString() + "'");
        }
        if (ifs->then_branch) analyzeStmt(*ifs->then_branch);
        if (ifs->else_branch) analyzeStmt(*ifs->else_branch);
        return;
    }
    if (auto* ws = dynamic_cast<WhileStmt*>(&stmt)) {
        analyzeExpr(ws->condition);
        if (!ws->condition->resolved_type.isError() && !ws->condition->resolved_type.isBool()) {
            addError(ws->condition->loc,
                "Condition of 'while' loop must have type 'bool', got '" + ws->condition->resolved_type.toString() + "'");
        }
        if (ws->body) analyzeStmt(*ws->body);
        return;
    }
    if (auto* fs = dynamic_cast<ForStmt*>(&stmt)) {
        symtab_.pushScope(symtab_.currentScopeName() + "::for_" + std::to_string(++block_counter_));
        if (fs->init) analyzeStmt(*fs->init);
        if (fs->condition) {
            analyzeExpr(fs->condition);
            if (!fs->condition->resolved_type.isError() && !fs->condition->resolved_type.isBool()) {
                addError(fs->condition->loc,
                    "Condition of 'for' loop must have type 'bool', got '" + fs->condition->resolved_type.toString() + "'");
            }
        }
        if (fs->update) analyzeExpr(fs->update);
        if (fs->body) analyzeStmt(*fs->body);
        symtab_.popScope();
        return;
    }
    if (auto* rs = dynamic_cast<ReturnStmt*>(&stmt)) {
        if (!current_func_) return;
        const TypeInfo& ret_t = current_func_->return_type;
        if (ret_t.isVoid()) {
            if (rs->value) {
                analyzeExpr(rs->value);
                addError(rs->loc, "Void function '" + current_func_->name + "' cannot return a value");
            }
        } else {
            if (!rs->value) {
                addError(rs->loc, "Function '" + current_func_->name + "' must return a value of type '" + ret_t.toString() + "'");
            } else {
                analyzeExpr(rs->value);
                checkAssignable(ret_t, rs->value, rs->loc, "return from '" + current_func_->name + "'");
            }
        }
        return;
    }
}

bool SemanticAnalyzer::isValidLValue(const Expr& expr) const {
    return dynamic_cast<const IdentExpr*>(&expr) != nullptr ||
           dynamic_cast<const FieldAccessExpr*>(&expr) != nullptr ||
           dynamic_cast<const ArrayIndexExpr*>(&expr) != nullptr;
}

std::string SemanticAnalyzer::exprLabel(const Expr& expr) const {
    if (auto* id = dynamic_cast<const IdentExpr*>(&expr)) return id->name;
    if (auto* fa = dynamic_cast<const FieldAccessExpr*>(&expr)) {
        return exprLabel(*fa->object) + "." + fa->field;
    }
    if (auto* ai = dynamic_cast<const ArrayIndexExpr*>(&expr)) {
        return exprLabel(*ai->array_expr) + "[...]";
    }
    if (auto* uc = dynamic_cast<const UnitConvertExpr*>(&expr)) {
        return exprLabel(*uc->inner);
    }
    if (auto* i2f = dynamic_cast<const IntToFloatExpr*>(&expr)) {
        return exprLabel(*i2f->inner);
    }
    return "value";
}

bool SemanticAnalyzer::checkAssignable(const TypeInfo& target, std::unique_ptr<Expr>& expr,
                                       SourceLoc loc, const std::string& context) {
    if (target.isError() || !expr || expr->resolved_type.isError()) return false;
    const TypeInfo& src = expr->resolved_type;

    if (target.isInt() && src.isInt()) return true;
    if (target.isBool() && src.isBool()) return true;

    if (target.isStruct() && src.isStruct()) {
        if (target.struct_name == src.struct_name) return true;
        addError(loc,
            "Type mismatch in " + context + " — expected struct '" + target.struct_name + "', got '" + src.struct_name + "'");
        return false;
    }

    if (target.isFloat() && src.isFloat()) {
        if (!target.unit.sameDimension(src.unit)) {
            addError(loc,
                "Dimensional Mismatch in " + context + " — cannot convert '" + src.toString() + "' " +
                src.unit.dim.toString() + " to '" + target.toString() + "' " + target.unit.dim.toString(),
                "Physical dimensions must match exactly across assignments, returns, and function arguments.",
                target.toString(), target.unit.dim.toString(),
                src.toString(), src.unit.dim.toString());
            return false;
        }
        if (!target.unit.sameUnit(src.unit)) {
            double factor = src.unit.conversionFactorTo(target.unit);
            std::string from_u = src.unit.name;
            std::string to_u = target.unit.name;
            result_.conversions.push_back(ConversionRecord{
                loc.line, loc.col, context, from_u, to_u, target.unit.dim.toString(), factor
            });
            expr = std::make_unique<UnitConvertExpr>(std::move(expr), factor, from_u, to_u, target);
        }
        return true;
    }

    if (target.isFloat() && src.isInt()) {
        if (target.unit.dim.isDimensionless() && target.unit.isScaleEqual(1.0)) {
            expr = std::make_unique<IntToFloatExpr>(std::move(expr));
            return true;
        }
        addError(loc,
            "Dimensional Mismatch in " + context + " — cannot assign dimensionless 'int' [L=0, M=0, T=0] to dimensioned '" +
            target.toString() + "' " + target.unit.dim.toString(),
            "Attach an explicit physical unit to numeric constants.",
            target.toString(), target.unit.dim.toString(),
            "int", "[L=0, M=0, T=0]");
        return false;
    }

    addError(loc,
        "Type mismatch in " + context + " — expected '" + target.toString() + "', got '" + src.toString() + "'");
    return false;
}

void SemanticAnalyzer::analyzeExpr(std::unique_ptr<Expr>& expr) {
    if (!expr) return;

    if (auto* il = dynamic_cast<IntLiteralExpr*>(expr.get())) {
        il->resolved_type = TypeInfo::makeInt();
        return;
    }
    if (auto* bl = dynamic_cast<BoolLiteralExpr*>(expr.get())) {
        bl->resolved_type = TypeInfo::makeBool();
        return;
    }
    if (auto* fl = dynamic_cast<FloatLiteralExpr*>(expr.get())) {
        if (!fl->unit_expr) {
            fl->resolved_type = TypeInfo::makePlainFloat();
        } else {
            Unit u;
            if (!evalUnitExpr(*fl->unit_expr, u)) {
                fl->resolved_type = TypeInfo::makeError();
            } else {
                u.name = fl->unit_expr->toSourceString();
                fl->resolved_type = TypeInfo::makeFloat(u);
            }
        }
        return;
    }
    if (auto* id = dynamic_cast<IdentExpr*>(expr.get())) {
        const SymbolEntry* sym = symtab_.lookup(id->name);
        if (!sym) {
            addError(id->loc, "Undeclared identifier '" + id->name + "'");
            id->resolved_type = TypeInfo::makeError();
        } else {
            id->resolved_type = sym->type;
        }
        return;
    }
    if (auto* fa = dynamic_cast<FieldAccessExpr*>(expr.get())) {
        analyzeExpr(fa->object);
        const TypeInfo& obj_t = fa->object->resolved_type;
        if (obj_t.isError()) {
            fa->resolved_type = TypeInfo::makeError();
            return;
        }
        if (!obj_t.isStruct()) {
            addError(fa->loc, "Cannot access field '." + fa->field + "' on non-struct type '" + obj_t.toString() + "'");
            fa->resolved_type = TypeInfo::makeError();
            return;
        }
        const auto& st = result_.structs.at(obj_t.struct_name);
        const StructFieldInfo* fld = st.findField(fa->field);
        if (!fld) {
            addError(fa->loc, "Struct '" + st.name + "' has no field named '" + fa->field + "'");
            fa->resolved_type = TypeInfo::makeError();
            return;
        }
        fa->field_offset = fld->offset;
        fa->resolved_type = fld->type;
        return;
    }
    if (auto* ai = dynamic_cast<ArrayIndexExpr*>(expr.get())) {
        analyzeExpr(ai->array_expr);
        analyzeExpr(ai->index_expr);
        const TypeInfo& arr_t = ai->array_expr->resolved_type;
        const TypeInfo& idx_t = ai->index_expr->resolved_type;
        if (arr_t.isError() || idx_t.isError()) {
            ai->resolved_type = TypeInfo::makeError();
            return;
        }
        if (!arr_t.isArray()) {
            addError(ai->loc, "Cannot index non-array type '" + arr_t.toString() + "'");
            ai->resolved_type = TypeInfo::makeError();
            return;
        }
        if (!idx_t.isInt()) {
            addError(ai->index_expr->loc,
                "Array index must have type 'int', got '" + idx_t.toString() + "'");
            ai->resolved_type = TypeInfo::makeError();
            return;
        }
        if (auto* lit = dynamic_cast<IntLiteralExpr*>(ai->index_expr.get())) {
            if (lit->value < 0 || lit->value >= arr_t.array_size) {
                addError(ai->index_expr->loc,
                    "Constant array index " + std::to_string(lit->value) +
                    " is out of bounds for array of size " + std::to_string(arr_t.array_size));
            }
        }
        ai->elem_byte_size = computeByteSize(*arr_t.elem_type);
        ai->resolved_type = *arr_t.elem_type;
        return;
    }
    if (auto* un = dynamic_cast<UnaryExpr*>(expr.get())) {
        analyzeExpr(un->operand);
        const TypeInfo& t = un->operand->resolved_type;
        if (t.isError()) {
            un->resolved_type = TypeInfo::makeError();
            return;
        }
        if (un->op == "!") {
            if (!t.isBool()) {
                addError(un->loc, "Operator '!' requires 'bool' operand, got '" + t.toString() + "'");
                un->resolved_type = TypeInfo::makeError();
            } else {
                un->resolved_type = TypeInfo::makeBool();
            }
        } else {
            if (!t.isInt() && !t.isFloat()) {
                addError(un->loc, "Unary '" + un->op + "' requires numeric operand, got '" + t.toString() + "'");
                un->resolved_type = TypeInfo::makeError();
            } else {
                un->resolved_type = t; // preserves exact physical unit
            }
        }
        return;
    }
    if (auto* asgn = dynamic_cast<AssignExpr*>(expr.get())) {
        if (!isValidLValue(*asgn->target)) {
            addError(asgn->target->loc, "Left-hand side of assignment must be a variable, struct field, or array element");
            asgn->resolved_type = TypeInfo::makeError();
            return;
        }
        analyzeExpr(asgn->target);
        analyzeExpr(asgn->value);
        if (asgn->target->resolved_type.isError() || asgn->value->resolved_type.isError()) {
            asgn->resolved_type = TypeInfo::makeError();
            return;
        }
        checkAssignable(asgn->target->resolved_type, asgn->value, asgn->loc,
                        "assignment to '" + exprLabel(*asgn->target) + "'");
        asgn->resolved_type = asgn->target->resolved_type;
        return;
    }
    if (auto* bin = dynamic_cast<BinaryExpr*>(expr.get())) {
        analyzeExpr(bin->left);
        analyzeExpr(bin->right);
        const TypeInfo lt = bin->left->resolved_type;
        const TypeInfo rt = bin->right->resolved_type;
        if (lt.isError() || rt.isError()) {
            bin->resolved_type = TypeInfo::makeError();
            return;
        }

        const std::string& op = bin->op;
        if (op == "&&" || op == "||") {
            if (!lt.isBool() || !rt.isBool()) {
                addError(bin->loc, "Logical operator '" + op + "' requires 'bool' operands, got '" +
                         lt.toString() + "' and '" + rt.toString() + "'");
                bin->resolved_type = TypeInfo::makeError();
            } else {
                bin->resolved_type = TypeInfo::makeBool();
            }
            return;
        }

        if (op == "+" || op == "-") {
            if (lt.isInt() && rt.isInt()) {
                bin->resolved_type = TypeInfo::makeInt();
                return;
            }
            if (lt.isFloat() && rt.isFloat()) {
                if (!lt.unit.sameDimension(rt.unit)) {
                    std::string verb = (op == "+") ? "add" : "subtract";
                    addError(bin->loc,
                        "Dimensional Mismatch — cannot " + verb + " '" + lt.toString() + "' " +
                        lt.unit.dim.toString() + " and '" + rt.toString() + "' " + rt.unit.dim.toString(),
                        "Addition and subtraction require identical physical dimensions [L, M, T].",
                        lt.toString(), lt.unit.dim.toString(),
                        rt.toString(), rt.unit.dim.toString());
                    bin->resolved_type = TypeInfo::makeError();
                    return;
                }
                if (!lt.unit.sameUnit(rt.unit)) {
                    double factor = rt.unit.conversionFactorTo(lt.unit);
                    result_.conversions.push_back(ConversionRecord{
                        bin->loc.line, bin->loc.col, "binary '" + op + "'",
                        rt.unit.name, lt.unit.name, lt.unit.dim.toString(), factor
                    });
                    bin->right = std::make_unique<UnitConvertExpr>(
                        std::move(bin->right), factor, rt.unit.name, lt.unit.name, lt);
                }
                bin->resolved_type = lt;
                return;
            }
            if (lt.isInt() && rt.isFloat() && rt.unit.isDimensionless()) {
                bin->left = std::make_unique<IntToFloatExpr>(std::move(bin->left));
                bin->resolved_type = rt;
                return;
            }
            if (lt.isFloat() && lt.unit.isDimensionless() && rt.isInt()) {
                bin->right = std::make_unique<IntToFloatExpr>(std::move(bin->right));
                bin->resolved_type = lt;
                return;
            }
            std::string ldim = lt.isFloat() ? lt.unit.dim.toString() : "[L=0, M=0, T=0]";
            std::string rdim = rt.isFloat() ? rt.unit.dim.toString() : "[L=0, M=0, T=0]";
            addError(bin->loc,
                "Dimensional Mismatch — cannot apply '" + op + "' to '" + lt.toString() + "' " + ldim +
                " and '" + rt.toString() + "' " + rdim,
                "Cannot combine incompatible types or physical dimensions with '" + op + "'.",
                lt.toString(), ldim, rt.toString(), rdim);
            bin->resolved_type = TypeInfo::makeError();
            return;
        }

        if (op == "%") {
            if (lt.isInt() && rt.isInt()) {
                bin->resolved_type = TypeInfo::makeInt();
            } else {
                addError(bin->loc, "Modulo operator '%' requires 'int' operands");
                bin->resolved_type = TypeInfo::makeError();
            }
            return;
        }

        if (op == "*" || op == "/") {
            if (lt.isInt() && rt.isInt()) {
                bin->resolved_type = TypeInfo::makeInt();
                return;
            }
            // Promote int to dimensionless float when combined with float<unit>
            TypeInfo l_eff = lt;
            TypeInfo r_eff = rt;
            if (lt.isInt() && rt.isFloat()) {
                bin->left = std::make_unique<IntToFloatExpr>(std::move(bin->left));
                l_eff = TypeInfo::makePlainFloat();
            } else if (lt.isFloat() && rt.isInt()) {
                bin->right = std::make_unique<IntToFloatExpr>(std::move(bin->right));
                r_eff = TypeInfo::makePlainFloat();
            }
            if (l_eff.isFloat() && r_eff.isFloat()) {
                Unit res_u = (op == "*")
                    ? Unit::multiply(l_eff.unit, r_eff.unit)
                    : Unit::divide(l_eff.unit, r_eff.unit);
                bin->resolved_type = TypeInfo::makeFloat(res_u);
                return;
            }
            addError(bin->loc, "Operator '" + op + "' requires numeric operands, got '" +
                     lt.toString() + "' and '" + rt.toString() + "'");
            bin->resolved_type = TypeInfo::makeError();
            return;
        }

        if (op == "<" || op == "<=" || op == ">" || op == ">=" || op == "==" || op == "!=") {
            if ((op == "==" || op == "!=") && lt.isBool() && rt.isBool()) {
                bin->resolved_type = TypeInfo::makeBool();
                return;
            }
            if (lt.isInt() && rt.isInt()) {
                bin->resolved_type = TypeInfo::makeBool();
                return;
            }
            if (lt.isFloat() && rt.isFloat()) {
                if (!lt.unit.sameDimension(rt.unit)) {
                    addError(bin->loc,
                        "Dimensional Mismatch — cannot compare '" + lt.toString() + "' " +
                        lt.unit.dim.toString() + " and '" + rt.toString() + "' " + rt.unit.dim.toString(),
                        "Comparisons require identical physical dimensions [L, M, T].",
                        lt.toString(), lt.unit.dim.toString(),
                        rt.toString(), rt.unit.dim.toString());
                    bin->resolved_type = TypeInfo::makeError();
                    return;
                }
                if (!lt.unit.sameUnit(rt.unit)) {
                    double factor = rt.unit.conversionFactorTo(lt.unit);
                    result_.conversions.push_back(ConversionRecord{
                        bin->loc.line, bin->loc.col, "comparison '" + op + "'",
                        rt.unit.name, lt.unit.name, lt.unit.dim.toString(), factor
                    });
                    bin->right = std::make_unique<UnitConvertExpr>(
                        std::move(bin->right), factor, rt.unit.name, lt.unit.name, lt);
                }
                bin->resolved_type = TypeInfo::makeBool();
                return;
            }
            if (lt.isInt() && rt.isFloat() && rt.unit.isDimensionless()) {
                bin->left = std::make_unique<IntToFloatExpr>(std::move(bin->left));
                bin->resolved_type = TypeInfo::makeBool();
                return;
            }
            if (lt.isFloat() && lt.unit.isDimensionless() && rt.isInt()) {
                bin->right = std::make_unique<IntToFloatExpr>(std::move(bin->right));
                bin->resolved_type = TypeInfo::makeBool();
                return;
            }
            addError(bin->loc, "Cannot compare '" + lt.toString() + "' and '" + rt.toString() + "' with '" + op + "'");
            bin->resolved_type = TypeInfo::makeError();
            return;
        }

        bin->resolved_type = TypeInfo::makeError();
        return;
    }
    if (auto* call = dynamic_cast<CallExpr*>(expr.get())) {
        for (auto& a : call->args) analyzeExpr(a);

        // Built-in: print(x)
        if (call->callee == "print") {
            if (call->args.size() != 1) {
                addError(call->loc, "Built-in 'print' expects exactly 1 argument");
            } else {
                const TypeInfo& at = call->args[0]->resolved_type;
                if (!at.isError() && !at.isInt() && !at.isFloat() && !at.isBool()) {
                    addError(call->args[0]->loc, "Cannot print value of type '" + at.toString() + "'");
                }
            }
            call->resolved_type = TypeInfo::makeVoid();
            return;
        }

        // Built-in: emit_point(x, y1[, y2[, y3]])
        if (call->callee == "emit_point") {
            if (call->args.size() < 2 || call->args.size() > 4) {
                addError(call->loc, "Built-in 'emit_point' expects 2 to 4 numeric arguments");
                call->resolved_type = TypeInfo::makeVoid();
                return;
            }
            std::vector<EmitChannelInfo> chans;
            for (size_t i = 0; i < call->args.size(); ++i) {
                const TypeInfo& at = call->args[i]->resolved_type;
                if (at.isError()) continue;
                if (!at.isInt() && !at.isFloat()) {
                    addError(call->args[i]->loc, "Argument " + std::to_string(i + 1) +
                             " of 'emit_point' must be numeric, got '" + at.toString() + "'");
                    continue;
                }
                EmitChannelInfo ch;
                ch.label = exprLabel(*call->args[i]);
                ch.type = at.toString();
                ch.unit = at.isFloat() ? at.unit.name : "step";
                ch.dim_str = at.isFloat() ? at.unit.dim.toString() : "[L=0, M=0, T=0]";
                chans.push_back(ch);
                if (at.isInt()) {
                    call->args[i] = std::make_unique<IntToFloatExpr>(std::move(call->args[i]));
                }
            }
            if (result_.emit_channels.empty() && !chans.empty()) {
                result_.emit_channels = std::move(chans);
            }
            call->resolved_type = TypeInfo::makeVoid();
            return;
        }

        // Built-in: abs(x)
        if (call->callee == "abs") {
            if (call->args.size() != 1) {
                addError(call->loc, "Built-in 'abs' expects 1 argument");
                call->resolved_type = TypeInfo::makeError();
                return;
            }
            const TypeInfo& at = call->args[0]->resolved_type;
            if (at.isError() || at.isInt() || at.isFloat()) {
                call->resolved_type = at;
            } else {
                addError(call->loc, "'abs' requires numeric argument, got '" + at.toString() + "'");
                call->resolved_type = TypeInfo::makeError();
            }
            return;
        }

        // Built-in: sqrt(x) — halves physical exponents if all even!
        if (call->callee == "sqrt") {
            if (call->args.size() != 1) {
                addError(call->loc, "Built-in 'sqrt' expects 1 argument");
                call->resolved_type = TypeInfo::makeError();
                return;
            }
            const TypeInfo& at = call->args[0]->resolved_type;
            if (at.isError()) { call->resolved_type = TypeInfo::makeError(); return; }
            if (at.isInt()) {
                call->args[0] = std::make_unique<IntToFloatExpr>(std::move(call->args[0]));
                call->resolved_type = TypeInfo::makePlainFloat();
                return;
            }
            if (!at.isFloat()) {
                addError(call->loc, "'sqrt' requires float argument, got '" + at.toString() + "'");
                call->resolved_type = TypeInfo::makeError();
                return;
            }
            const Dimension& d = at.unit.dim;
            if ((d.L % 2 != 0) || (d.M % 2 != 0) || (d.T % 2 != 0)) {
                addError(call->loc,
                    "Dimensional Error — cannot take 'sqrt' of '" + at.toString() + "' " + d.toString(),
                    "All dimension exponents [L, M, T] must be even to take a square root.",
                    at.toString(), d.toString(), "even [L,M,T]", "[2k, 2m, 2n]");
                call->resolved_type = TypeInfo::makeError();
                return;
            }
            Dimension hd{d.L / 2, d.M / 2, d.T / 2};
            double hs = std::sqrt(at.unit.scale);
            Unit ru{hd, hs, 0.0, Unit::canonicalNameFor(hd, hs)};
            call->resolved_type = TypeInfo::makeFloat(ru);
            return;
        }

        // Built-in: sin(x), cos(x) — require dimensionless radians
        if (call->callee == "sin" || call->callee == "cos") {
            if (call->args.size() != 1) {
                addError(call->loc, "Built-in '" + call->callee + "' expects 1 argument");
                call->resolved_type = TypeInfo::makeError();
                return;
            }
            const TypeInfo& at = call->args[0]->resolved_type;
            if (at.isError()) { call->resolved_type = TypeInfo::makeError(); return; }
            if (at.isInt()) {
                call->args[0] = std::make_unique<IntToFloatExpr>(std::move(call->args[0]));
                call->resolved_type = TypeInfo::makePlainFloat();
                return;
            }
            if (!at.isFloat() || !at.unit.dim.isDimensionless()) {
                addError(call->loc,
                    "Dimensional Error — '" + call->callee + "' requires dimensionless radians [L=0, M=0, T=0], got '" +
                    at.toString() + "' " + (at.isFloat() ? at.unit.dim.toString() : ""),
                    "Trigonometric functions cannot accept dimensioned quantities.",
                    "float<1>", "[L=0, M=0, T=0]",
                    at.toString(), at.isFloat() ? at.unit.dim.toString() : "-");
                call->resolved_type = TypeInfo::makeError();
                return;
            }
            call->resolved_type = TypeInfo::makePlainFloat();
            return;
        }

        // User-defined function
        auto it = result_.functions.find(call->callee);
        if (it == result_.functions.end()) {
            addError(call->loc, "Call to undefined function '" + call->callee + "'");
            call->resolved_type = TypeInfo::makeError();
            return;
        }
        const FuncSignature& sig = it->second;
        if (call->args.size() != sig.params.size()) {
            addError(call->loc, "Function '" + sig.name + "' expects " + std::to_string(sig.params.size()) +
                     " argument(s), got " + std::to_string(call->args.size()));
            call->resolved_type = sig.return_type;
            return;
        }
        for (size_t i = 0; i < sig.params.size(); ++i) {
            checkAssignable(sig.params[i].second, call->args[i], call->args[i]->loc,
                            "argument '" + sig.params[i].first + "' of '" + sig.name + "'");
        }
        call->resolved_type = sig.return_type;
        return;
    }
}

} // namespace unilang
