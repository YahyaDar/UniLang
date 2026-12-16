#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "common/json.hpp"
#include "lexer/token.hpp"
#include "semantic/units.hpp"

namespace unilang {

// ============================================================
// Unit Expression AST (inside <...>)
// ============================================================
struct UnitExpr {
    enum class Kind { Atom, DimOne, Mul, Div, Pow };
    Kind kind;
    SourceLoc loc;
    std::string symbol;                     // for Atom
    int exponent = 1;                       // for Pow
    std::unique_ptr<UnitExpr> left;         // for Mul, Div, Pow
    std::unique_ptr<UnitExpr> right;        // for Mul, Div

    static std::unique_ptr<UnitExpr> makeAtom(std::string sym, SourceLoc l) {
        auto u = std::make_unique<UnitExpr>();
        u->kind = Kind::Atom;
        u->symbol = std::move(sym);
        u->loc = l;
        return u;
    }

    static std::unique_ptr<UnitExpr> makeOne(SourceLoc l) {
        auto u = std::make_unique<UnitExpr>();
        u->kind = Kind::DimOne;
        u->symbol = "1";
        u->loc = l;
        return u;
    }

    static std::unique_ptr<UnitExpr> makeBinary(Kind k, std::unique_ptr<UnitExpr> a, std::unique_ptr<UnitExpr> b, SourceLoc l) {
        auto u = std::make_unique<UnitExpr>();
        u->kind = k;
        u->left = std::move(a);
        u->right = std::move(b);
        u->loc = l;
        return u;
    }

    static std::unique_ptr<UnitExpr> makePow(std::unique_ptr<UnitExpr> base, int exp, SourceLoc l) {
        auto u = std::make_unique<UnitExpr>();
        u->kind = Kind::Pow;
        u->left = std::move(base);
        u->exponent = exp;
        u->loc = l;
        return u;
    }

    std::string toSourceString() const;
    Json toJson() const;
};

// ============================================================
// Type Specification AST
// ============================================================
struct TypeSpec {
    enum class Kind { Void, Int, Bool, Float, StructName, Array };
    Kind kind = Kind::Void;
    SourceLoc loc;
    std::string struct_name;
    std::unique_ptr<UnitExpr> unit_expr;    // optional for Float
    std::unique_ptr<TypeSpec> elem_type;    // for Array
    int array_size = 0;                     // for Array

    static std::unique_ptr<TypeSpec> makePrimitive(Kind k, SourceLoc l) {
        auto t = std::make_unique<TypeSpec>();
        t->kind = k;
        t->loc = l;
        return t;
    }

    static std::unique_ptr<TypeSpec> makeDimensionedFloat(std::unique_ptr<UnitExpr> u, SourceLoc l) {
        auto t = std::make_unique<TypeSpec>();
        t->kind = Kind::Float;
        t->unit_expr = std::move(u);
        t->loc = l;
        return t;
    }

    static std::unique_ptr<TypeSpec> makeStruct(std::string name, SourceLoc l) {
        auto t = std::make_unique<TypeSpec>();
        t->kind = Kind::StructName;
        t->struct_name = std::move(name);
        t->loc = l;
        return t;
    }

    static std::unique_ptr<TypeSpec> makeArray(std::unique_ptr<TypeSpec> elem, int size, SourceLoc l) {
        auto t = std::make_unique<TypeSpec>();
        t->kind = Kind::Array;
        t->elem_type = std::move(elem);
        t->array_size = size;
        t->loc = l;
        return t;
    }

    std::string toSourceString() const;
    Json toJson() const;
};

// ============================================================
// Expressions
// ============================================================
struct Expr {
    SourceLoc loc;
    TypeInfo resolved_type;

    virtual ~Expr() = default;
    virtual std::string nodeKind() const = 0;
    virtual Json toJson() const = 0;
};

struct IntLiteralExpr : Expr {
    int64_t value = 0;
    IntLiteralExpr(int64_t v, SourceLoc l) : value(v) { loc = l; }
    std::string nodeKind() const override { return "IntLiteral"; }
    Json toJson() const override;
};

struct FloatLiteralExpr : Expr {
    double value = 0.0;
    std::unique_ptr<UnitExpr> unit_expr; // null if plain dimensionless float
    FloatLiteralExpr(double v, std::unique_ptr<UnitExpr> u, SourceLoc l)
        : value(v), unit_expr(std::move(u)) { loc = l; }
    std::string nodeKind() const override { return unit_expr ? "UnitLiteral" : "FloatLiteral"; }
    Json toJson() const override;
};

struct BoolLiteralExpr : Expr {
    bool value = false;
    BoolLiteralExpr(bool v, SourceLoc l) : value(v) { loc = l; }
    std::string nodeKind() const override { return "BoolLiteral"; }
    Json toJson() const override;
};

struct IdentExpr : Expr {
    std::string name;
    IdentExpr(std::string n, SourceLoc l) : name(std::move(n)) { loc = l; }
    std::string nodeKind() const override { return "Ident"; }
    Json toJson() const override;
};

struct UnaryExpr : Expr {
    std::string op; // "-", "+", "!"
    std::unique_ptr<Expr> operand;
    UnaryExpr(std::string o, std::unique_ptr<Expr> e, SourceLoc l)
        : op(std::move(o)), operand(std::move(e)) { loc = l; }
    std::string nodeKind() const override { return "UnaryExpr"; }
    Json toJson() const override;
};

struct BinaryExpr : Expr {
    std::string op; // "+", "-", "*", "/", "%", "<", "<=", ">", ">=", "==", "!=", "&&", "||"
    std::unique_ptr<Expr> left;
    std::unique_ptr<Expr> right;
    BinaryExpr(std::string o, std::unique_ptr<Expr> a, std::unique_ptr<Expr> b, SourceLoc l)
        : op(std::move(o)), left(std::move(a)), right(std::move(b)) { loc = l; }
    std::string nodeKind() const override { return "BinaryExpr"; }
    Json toJson() const override;
};

struct AssignExpr : Expr {
    std::unique_ptr<Expr> target; // IdentExpr, FieldAccessExpr, or ArrayIndexExpr
    std::unique_ptr<Expr> value;
    AssignExpr(std::unique_ptr<Expr> t, std::unique_ptr<Expr> v, SourceLoc l)
        : target(std::move(t)), value(std::move(v)) { loc = l; }
    std::string nodeKind() const override { return "AssignExpr"; }
    Json toJson() const override;
};

struct CallExpr : Expr {
    std::string callee;
    std::vector<std::unique_ptr<Expr>> args;
    CallExpr(std::string c, std::vector<std::unique_ptr<Expr>> a, SourceLoc l)
        : callee(std::move(c)), args(std::move(a)) { loc = l; }
    std::string nodeKind() const override { return "CallExpr"; }
    Json toJson() const override;
};

struct FieldAccessExpr : Expr {
    std::unique_ptr<Expr> object;
    std::string field;
    int field_offset = -1; // populated by semantic analyzer
    FieldAccessExpr(std::unique_ptr<Expr> obj, std::string f, SourceLoc l)
        : object(std::move(obj)), field(std::move(f)) { loc = l; }
    std::string nodeKind() const override { return "FieldAccess"; }
    Json toJson() const override;
};

struct ArrayIndexExpr : Expr {
    std::unique_ptr<Expr> array_expr;
    std::unique_ptr<Expr> index_expr;
    int elem_byte_size = 8; // populated by semantic analyzer
    ArrayIndexExpr(std::unique_ptr<Expr> arr, std::unique_ptr<Expr> idx, SourceLoc l)
        : array_expr(std::move(arr)), index_expr(std::move(idx)) { loc = l; }
    std::string nodeKind() const override { return "ArrayIndex"; }
    Json toJson() const override;
};

// Inserted by Semantic Analyzer whenever units with same dimension have different scales
struct UnitConvertExpr : Expr {
    std::unique_ptr<Expr> inner;
    double scale_factor = 1.0;
    std::string from_unit;
    std::string to_unit;
    UnitConvertExpr(std::unique_ptr<Expr> e, double factor, std::string from, std::string to, TypeInfo target_type)
        : inner(std::move(e)), scale_factor(factor), from_unit(std::move(from)), to_unit(std::move(to)) {
        loc = inner ? inner->loc : SourceLoc{};
        resolved_type = std::move(target_type);
    }
    std::string nodeKind() const override { return "UnitConvert"; }
    Json toJson() const override;
};

// Inserted by Semantic Analyzer when int is promoted to dimensionless float
struct IntToFloatExpr : Expr {
    std::unique_ptr<Expr> inner;
    explicit IntToFloatExpr(std::unique_ptr<Expr> e) : inner(std::move(e)) {
        loc = inner ? inner->loc : SourceLoc{};
        resolved_type = TypeInfo::makePlainFloat();
    }
    std::string nodeKind() const override { return "IntToFloat"; }
    Json toJson() const override;
};

// ============================================================
// Statements
// ============================================================
struct Stmt {
    SourceLoc loc;
    virtual ~Stmt() = default;
    virtual std::string nodeKind() const = 0;
    virtual Json toJson() const = 0;
};

struct BlockStmt : Stmt {
    std::vector<std::unique_ptr<Stmt>> stmts;
    BlockStmt(std::vector<std::unique_ptr<Stmt>> s, SourceLoc l) : stmts(std::move(s)) { loc = l; }
    std::string nodeKind() const override { return "Block"; }
    Json toJson() const override;
};

struct VarDeclStmt : Stmt {
    bool is_let = false;
    std::unique_ptr<TypeSpec> type_spec; // null when is_let == true
    std::string name;
    std::unique_ptr<Expr> init;          // optional for typed decls, required for let
    TypeInfo resolved_type;

    VarDeclStmt(bool let_flag, std::unique_ptr<TypeSpec> ts, std::string n, std::unique_ptr<Expr> i, SourceLoc l)
        : is_let(let_flag), type_spec(std::move(ts)), name(std::move(n)), init(std::move(i)) { loc = l; }
    std::string nodeKind() const override { return "VarDecl"; }
    Json toJson() const override;
};

struct ExprStmt : Stmt {
    std::unique_ptr<Expr> expr;
    ExprStmt(std::unique_ptr<Expr> e, SourceLoc l) : expr(std::move(e)) { loc = l; }
    std::string nodeKind() const override { return "ExprStmt"; }
    Json toJson() const override;
};

struct IfStmt : Stmt {
    std::unique_ptr<Expr> condition;
    std::unique_ptr<Stmt> then_branch;
    std::unique_ptr<Stmt> else_branch; // optional
    IfStmt(std::unique_ptr<Expr> c, std::unique_ptr<Stmt> t, std::unique_ptr<Stmt> e, SourceLoc l)
        : condition(std::move(c)), then_branch(std::move(t)), else_branch(std::move(e)) { loc = l; }
    std::string nodeKind() const override { return "IfStmt"; }
    Json toJson() const override;
};

struct WhileStmt : Stmt {
    std::unique_ptr<Expr> condition;
    std::unique_ptr<Stmt> body;
    WhileStmt(std::unique_ptr<Expr> c, std::unique_ptr<Stmt> b, SourceLoc l)
        : condition(std::move(c)), body(std::move(b)) { loc = l; }
    std::string nodeKind() const override { return "WhileStmt"; }
    Json toJson() const override;
};

struct ForStmt : Stmt {
    std::unique_ptr<Stmt> init;        // optional (VarDeclStmt or ExprStmt)
    std::unique_ptr<Expr> condition;   // optional
    std::unique_ptr<Expr> update;      // optional
    std::unique_ptr<Stmt> body;
    ForStmt(std::unique_ptr<Stmt> i, std::unique_ptr<Expr> c, std::unique_ptr<Expr> u, std::unique_ptr<Stmt> b, SourceLoc l)
        : init(std::move(i)), condition(std::move(c)), update(std::move(u)), body(std::move(b)) { loc = l; }
    std::string nodeKind() const override { return "ForStmt"; }
    Json toJson() const override;
};

struct ReturnStmt : Stmt {
    std::unique_ptr<Expr> value; // optional for void
    ReturnStmt(std::unique_ptr<Expr> v, SourceLoc l) : value(std::move(v)) { loc = l; }
    std::string nodeKind() const override { return "ReturnStmt"; }
    Json toJson() const override;
};

// ============================================================
// Top-Level Declarations
// ============================================================
struct FieldDecl {
    std::unique_ptr<TypeSpec> type_spec;
    std::string name;
    SourceLoc loc;
    TypeInfo resolved_type;
    int offset = 0;

    Json toJson() const;
};

struct StructDecl {
    std::string name;
    std::vector<FieldDecl> fields;
    SourceLoc loc;
    int total_bytes = 0;

    Json toJson() const;
};

struct ParamDecl {
    std::unique_ptr<TypeSpec> type_spec;
    std::string name;
    SourceLoc loc;
    TypeInfo resolved_type;

    Json toJson() const;
};

struct FuncDecl {
    std::unique_ptr<TypeSpec> return_type;
    std::string name;
    std::vector<ParamDecl> params;
    std::unique_ptr<BlockStmt> body;
    SourceLoc loc;
    TypeInfo resolved_return_type;

    Json toJson() const;
};

struct Program {
    std::vector<std::unique_ptr<StructDecl>> structs;
    std::vector<std::unique_ptr<FuncDecl>> functions;

    Json toJson() const;
};

// ============================================================
// Shared Parser Driver State
// ============================================================
struct ParseResult {
    bool success = false;
    std::unique_ptr<Program> program;
    std::vector<TokenRecord> tokens;
    std::vector<Diagnostic> errors;
};

ParseResult parseUniLangSource(const std::string& source);

} // namespace unilang
