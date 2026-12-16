#include "ast/ast.hpp"

namespace unilang {

std::string UnitExpr::toSourceString() const {
    switch (kind) {
        case Kind::Atom: return symbol;
        case Kind::DimOne: return "1";
        case Kind::Mul: return left->toSourceString() + "*" + right->toSourceString();
        case Kind::Div: return left->toSourceString() + "/" + right->toSourceString();
        case Kind::Pow: return left->toSourceString() + "^" + std::to_string(exponent);
    }
    return "?";
}

Json UnitExpr::toJson() const {
    Json j = Json::object();
    j.set("expr", toSourceString());
    switch (kind) {
        case Kind::Atom:
            j.set("node", "UnitAtom");
            j.set("symbol", symbol);
            break;
        case Kind::DimOne:
            j.set("node", "UnitDimensionless");
            break;
        case Kind::Mul:
            j.set("node", "UnitMul");
            j.set("left", left->toJson());
            j.set("right", right->toJson());
            break;
        case Kind::Div:
            j.set("node", "UnitDiv");
            j.set("left", left->toJson());
            j.set("right", right->toJson());
            break;
        case Kind::Pow:
            j.set("node", "UnitPow");
            j.set("base", left->toJson());
            j.set("exponent", exponent);
            break;
    }
    return j;
}

std::string TypeSpec::toSourceString() const {
    switch (kind) {
        case Kind::Void: return "void";
        case Kind::Int: return "int";
        case Kind::Bool: return "bool";
        case Kind::Float:
            return unit_expr ? ("float<" + unit_expr->toSourceString() + ">") : "float";
        case Kind::StructName: return struct_name;
        case Kind::Array:
            return (elem_type ? elem_type->toSourceString() : "?") + "[" + std::to_string(array_size) + "]";
    }
    return "?";
}

Json TypeSpec::toJson() const {
    Json j = Json::object();
    j.set("node", "TypeSpec");
    j.set("text", toSourceString());
    if (unit_expr) j.set("unit", unit_expr->toJson());
    if (kind == Kind::Array) {
        j.set("array_size", array_size);
        if (elem_type) j.set("element_type", elem_type->toJson());
    }
    return j;
}

static void attachCommonExprFields(Json& j, const Expr& e) {
    j.set("node", e.nodeKind());
    j.set("line", e.loc.line);
    j.set("col", e.loc.col);
    if (e.resolved_type.kind != TypeKind::Unknown) {
        j.set("type", e.resolved_type.toString());
        if (e.resolved_type.isFloat()) {
            j.set("dim", e.resolved_type.unit.dim.toString());
        }
    }
}

Json IntLiteralExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    j.set("value", value);
    return j;
}

Json FloatLiteralExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    j.set("value", value);
    if (unit_expr) j.set("unit", unit_expr->toSourceString());
    return j;
}

Json BoolLiteralExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    j.set("value", value);
    return j;
}

Json IdentExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    j.set("name", name);
    return j;
}

Json UnaryExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    j.set("op", op);
    if (operand) j.set("operand", operand->toJson());
    return j;
}

Json BinaryExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    j.set("op", op);
    if (left) j.set("left", left->toJson());
    if (right) j.set("right", right->toJson());
    return j;
}

Json AssignExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    if (target) j.set("target", target->toJson());
    if (value) j.set("value", value->toJson());
    return j;
}

Json CallExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    j.set("callee", callee);
    Json arr = Json::array();
    for (const auto& a : args) arr.push_back(a->toJson());
    j.set("args", std::move(arr));
    return j;
}

Json FieldAccessExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    j.set("field", field);
    if (field_offset >= 0) j.set("offset", field_offset);
    if (object) j.set("object", object->toJson());
    return j;
}

Json ArrayIndexExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    if (array_expr) j.set("array", array_expr->toJson());
    if (index_expr) j.set("index", index_expr->toJson());
    return j;
}

Json UnitConvertExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    j.set("from_unit", from_unit);
    j.set("to_unit", to_unit);
    j.set("scale_factor", scale_factor);
    if (inner) j.set("inner", inner->toJson());
    return j;
}

Json IntToFloatExpr::toJson() const {
    Json j = Json::object();
    attachCommonExprFields(j, *this);
    if (inner) j.set("inner", inner->toJson());
    return j;
}

Json BlockStmt::toJson() const {
    Json j = Json::object();
    j.set("node", "Block");
    j.set("line", loc.line);
    Json arr = Json::array();
    for (const auto& s : stmts) arr.push_back(s->toJson());
    j.set("statements", std::move(arr));
    return j;
}

Json VarDeclStmt::toJson() const {
    Json j = Json::object();
    j.set("node", "VarDecl");
    j.set("line", loc.line);
    j.set("col", loc.col);
    j.set("name", name);
    j.set("inferred", is_let);
    if (type_spec) j.set("declared_type", type_spec->toSourceString());
    if (resolved_type.kind != TypeKind::Unknown) {
        j.set("type", resolved_type.toString());
        if (resolved_type.isFloat()) j.set("dim", resolved_type.unit.dim.toString());
    }
    if (init) j.set("init", init->toJson());
    return j;
}

Json ExprStmt::toJson() const {
    Json j = Json::object();
    j.set("node", "ExprStmt");
    j.set("line", loc.line);
    if (expr) j.set("expr", expr->toJson());
    return j;
}

Json IfStmt::toJson() const {
    Json j = Json::object();
    j.set("node", "IfStmt");
    j.set("line", loc.line);
    if (condition) j.set("condition", condition->toJson());
    if (then_branch) j.set("then", then_branch->toJson());
    if (else_branch) j.set("else", else_branch->toJson());
    return j;
}

Json WhileStmt::toJson() const {
    Json j = Json::object();
    j.set("node", "WhileStmt");
    j.set("line", loc.line);
    if (condition) j.set("condition", condition->toJson());
    if (body) j.set("body", body->toJson());
    return j;
}

Json ForStmt::toJson() const {
    Json j = Json::object();
    j.set("node", "ForStmt");
    j.set("line", loc.line);
    if (init) j.set("init", init->toJson());
    if (condition) j.set("condition", condition->toJson());
    if (update) j.set("update", update->toJson());
    if (body) j.set("body", body->toJson());
    return j;
}

Json ReturnStmt::toJson() const {
    Json j = Json::object();
    j.set("node", "ReturnStmt");
    j.set("line", loc.line);
    if (value) j.set("value", value->toJson());
    return j;
}

Json FieldDecl::toJson() const {
    Json j = Json::object();
    j.set("node", "FieldDecl");
    j.set("name", name);
    j.set("line", loc.line);
    if (type_spec) j.set("declared_type", type_spec->toSourceString());
    if (resolved_type.kind != TypeKind::Unknown) {
        j.set("type", resolved_type.toString());
        if (resolved_type.isFloat()) j.set("dim", resolved_type.unit.dim.toString());
    }
    j.set("offset", offset);
    return j;
}

Json StructDecl::toJson() const {
    Json j = Json::object();
    j.set("node", "StructDecl");
    j.set("name", name);
    j.set("line", loc.line);
    j.set("total_bytes", total_bytes);
    Json arr = Json::array();
    for (const auto& f : fields) arr.push_back(f.toJson());
    j.set("fields", std::move(arr));
    return j;
}

Json ParamDecl::toJson() const {
    Json j = Json::object();
    j.set("node", "Param");
    j.set("name", name);
    j.set("line", loc.line);
    if (type_spec) j.set("declared_type", type_spec->toSourceString());
    if (resolved_type.kind != TypeKind::Unknown) {
        j.set("type", resolved_type.toString());
        if (resolved_type.isFloat()) j.set("dim", resolved_type.unit.dim.toString());
    }
    return j;
}

Json FuncDecl::toJson() const {
    Json j = Json::object();
    j.set("node", "FuncDecl");
    j.set("name", name);
    j.set("line", loc.line);
    if (return_type) j.set("return_type", return_type->toSourceString());
    if (resolved_return_type.kind != TypeKind::Unknown) {
        j.set("resolved_return_type", resolved_return_type.toString());
    }
    Json parr = Json::array();
    for (const auto& p : params) parr.push_back(p.toJson());
    j.set("params", std::move(parr));
    if (body) j.set("body", body->toJson());
    return j;
}

Json Program::toJson() const {
    Json j = Json::object();
    j.set("node", "Program");
    Json sarr = Json::array();
    for (const auto& s : structs) sarr.push_back(s->toJson());
    j.set("structs", std::move(sarr));
    Json farr = Json::array();
    for (const auto& f : functions) farr.push_back(f->toJson());
    j.set("functions", std::move(farr));
    return j;
}

} // namespace unilang
