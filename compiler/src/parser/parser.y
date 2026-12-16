%locations
%define parse.error verbose

%code requires {
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "ast/ast.hpp"
}

%{
#include <cstdio>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "ast/ast.hpp"
#include "lexer/token.hpp"

int yylex(void);
void yyerror(const char* msg);

namespace unilang {
    int g_lex_line = 1;
    int g_lex_col = 1;
    std::vector<TokenRecord>* g_tokens = nullptr;
    std::vector<Diagnostic>* g_parse_errors = nullptr;
    std::unique_ptr<Program> g_parsed_program;

    void unilang_lexer_scan_string(const std::string& src);
    void unilang_lexer_cleanup();
}

using namespace unilang;

#define makeLoc(l) SourceLoc{(l).first_line, (l).first_column}
%}

%union {
    int64_t ival;
    double fval;
    bool bval;
    std::string* sval;
    unilang::UnitExpr* unit_expr;
    unilang::TypeSpec* type_spec;
    unilang::Expr* expr;
    unilang::Stmt* stmt;
    unilang::BlockStmt* block;
    unilang::StructDecl* struct_decl;
    unilang::FuncDecl* func_decl;
    std::vector<unilang::FieldDecl>* field_list;
    std::vector<unilang::ParamDecl>* param_list;
    std::vector<std::unique_ptr<unilang::Stmt>>* stmt_list;
    std::vector<std::unique_ptr<unilang::Expr>>* expr_list;
}

%token TOK_STRUCT TOK_FUNC TOK_LET
%token TOK_VOID TOK_INT TOK_BOOL TOK_FLOAT
%token TOK_IF TOK_ELSE TOK_WHILE TOK_FOR TOK_RETURN
%token <bval> TOK_TRUE TOK_FALSE
%token <ival> TOK_INT_LIT
%token <fval> TOK_FLOAT_LIT
%token <sval> TOK_IDENT TOK_UNIT_IDENT

%token TOK_UNIT_OPEN TOK_UNIT_CLOSE TOK_CARET
%token TOK_EQ TOK_NEQ TOK_LE TOK_GE TOK_AND TOK_OR
%token TOK_ASSIGN TOK_LT TOK_GT
%token TOK_PLUS TOK_MINUS TOK_STAR TOK_SLASH TOK_PERCENT TOK_NOT
%token TOK_DOT TOK_COMMA TOK_SEMI
%token TOK_LPAREN TOK_RPAREN TOK_LBRACE TOK_RBRACE TOK_LBRACKET TOK_RBRACKET

%type <unit_expr> unit_expr unit_term unit_atom
%type <ival> unit_exp
%type <type_spec> prim_type type_spec
%type <field_list> field_decl_list
%type <param_list> param_list param_list_opt
%type <struct_decl> struct_decl
%type <func_decl> func_decl
%type <block> block_stmt
%type <stmt_list> stmt_list
%type <stmt> stmt var_decl_stmt if_stmt while_stmt for_stmt return_stmt expr_stmt for_init_opt
%type <expr> expr expr_opt assign_expr logic_or_expr logic_and_expr eq_expr rel_expr add_expr mul_expr unary_expr postfix_expr primary_expr
%type <expr_list> arg_list arg_list_opt

%nonassoc LOWER_THAN_ELSE
%nonassoc TOK_ELSE

%start program

%%

program
    : top_decl_list
    ;

top_decl_list
    : /* empty */
    | top_decl_list struct_decl {
        g_parsed_program->structs.emplace_back($2);
    }
    | top_decl_list func_decl {
        g_parsed_program->functions.emplace_back($2);
    }
    ;

opt_semi
    : /* empty */
    | TOK_SEMI
    ;

struct_decl
    : TOK_STRUCT TOK_IDENT TOK_LBRACE field_decl_list TOK_RBRACE opt_semi {
        auto* s = new StructDecl();
        s->name = *$2;
        delete $2;
        s->fields = std::move(*$4);
        delete $4;
        s->loc = makeLoc(@1);
        $$ = s;
    }
    ;

field_decl_list
    : /* empty */ {
        $$ = new std::vector<FieldDecl>();
    }
    | field_decl_list type_spec TOK_IDENT TOK_SEMI {
        FieldDecl f;
        f.type_spec.reset($2);
        f.name = *$3;
        delete $3;
        f.loc = makeLoc(@2);
        $1->push_back(std::move(f));
        $$ = $1;
    }
    ;

func_decl
    : TOK_FUNC type_spec TOK_IDENT TOK_LPAREN param_list_opt TOK_RPAREN block_stmt {
        auto* fn = new FuncDecl();
        fn->return_type.reset($2);
        fn->name = *$3;
        delete $3;
        fn->params = std::move(*$5);
        delete $5;
        fn->body.reset($7);
        fn->loc = makeLoc(@1);
        $$ = fn;
    }
    ;

param_list_opt
    : /* empty */ {
        $$ = new std::vector<ParamDecl>();
    }
    | param_list {
        $$ = $1;
    }
    ;

param_list
    : type_spec TOK_IDENT {
        auto* list = new std::vector<ParamDecl>();
        ParamDecl p;
        p.type_spec.reset($1);
        p.name = *$2;
        delete $2;
        p.loc = makeLoc(@1);
        list->push_back(std::move(p));
        $$ = list;
    }
    | param_list TOK_COMMA type_spec TOK_IDENT {
        ParamDecl p;
        p.type_spec.reset($3);
        p.name = *$4;
        delete $4;
        p.loc = makeLoc(@3);
        $1->push_back(std::move(p));
        $$ = $1;
    }
    ;

prim_type
    : TOK_VOID {
        $$ = TypeSpec::makePrimitive(TypeSpec::Kind::Void, makeLoc(@1)).release();
    }
    | TOK_INT {
        $$ = TypeSpec::makePrimitive(TypeSpec::Kind::Int, makeLoc(@1)).release();
    }
    | TOK_BOOL {
        $$ = TypeSpec::makePrimitive(TypeSpec::Kind::Bool, makeLoc(@1)).release();
    }
    | TOK_FLOAT {
        $$ = TypeSpec::makePrimitive(TypeSpec::Kind::Float, makeLoc(@1)).release();
    }
    | TOK_FLOAT TOK_UNIT_OPEN unit_expr TOK_UNIT_CLOSE {
        $$ = TypeSpec::makeDimensionedFloat(std::unique_ptr<UnitExpr>($3), makeLoc(@1)).release();
    }
    ;

type_spec
    : prim_type {
        $$ = $1;
    }
    | prim_type TOK_LBRACKET TOK_INT_LIT TOK_RBRACKET {
        $$ = TypeSpec::makeArray(std::unique_ptr<TypeSpec>($1), static_cast<int>($3), makeLoc(@1)).release();
    }
    | TOK_IDENT {
        auto s = *$1;
        delete $1;
        $$ = TypeSpec::makeStruct(std::move(s), makeLoc(@1)).release();
    }
    | TOK_IDENT TOK_LBRACKET TOK_INT_LIT TOK_RBRACKET {
        auto s = *$1;
        delete $1;
        auto base = TypeSpec::makeStruct(std::move(s), makeLoc(@1));
        $$ = TypeSpec::makeArray(std::move(base), static_cast<int>($3), makeLoc(@1)).release();
    }
    ;

unit_expr
    : unit_term {
        $$ = $1;
    }
    | unit_expr TOK_STAR unit_term {
        $$ = UnitExpr::makeBinary(UnitExpr::Kind::Mul,
            std::unique_ptr<UnitExpr>($1),
            std::unique_ptr<UnitExpr>($3), makeLoc(@2)).release();
    }
    | unit_expr TOK_SLASH unit_term {
        $$ = UnitExpr::makeBinary(UnitExpr::Kind::Div,
            std::unique_ptr<UnitExpr>($1),
            std::unique_ptr<UnitExpr>($3), makeLoc(@2)).release();
    }
    ;

unit_term
    : unit_atom {
        $$ = $1;
    }
    | unit_atom TOK_CARET unit_exp {
        $$ = UnitExpr::makePow(std::unique_ptr<UnitExpr>($1), static_cast<int>($3), makeLoc(@2)).release();
    }
    ;

unit_exp
    : TOK_INT_LIT { $$ = $1; }
    | TOK_MINUS TOK_INT_LIT { $$ = -$2; }
    ;

unit_atom
    : TOK_UNIT_IDENT {
        auto sym = *$1;
        delete $1;
        $$ = UnitExpr::makeAtom(std::move(sym), makeLoc(@1)).release();
    }
    | TOK_INT_LIT {
        if ($1 != 1 && g_parse_errors) {
            g_parse_errors->push_back(Diagnostic{"parser", "error", @1.first_line, @1.first_column,
                "Only '1' is valid as a numeric dimensionless unit", ""});
        }
        $$ = UnitExpr::makeOne(makeLoc(@1)).release();
    }
    | TOK_LPAREN unit_expr TOK_RPAREN {
        $$ = $2;
    }
    ;

block_stmt
    : TOK_LBRACE stmt_list TOK_RBRACE {
        auto* b = new BlockStmt(std::move(*$2), makeLoc(@1));
        delete $2;
        $$ = b;
    }
    ;

stmt_list
    : /* empty */ {
        $$ = new std::vector<std::unique_ptr<Stmt>>();
    }
    | stmt_list stmt {
        if ($2) $1->emplace_back($2);
        $$ = $1;
    }
    ;

stmt
    : block_stmt    { $$ = $1; }
    | var_decl_stmt { $$ = $1; }
    | if_stmt       { $$ = $1; }
    | while_stmt    { $$ = $1; }
    | for_stmt      { $$ = $1; }
    | return_stmt   { $$ = $1; }
    | expr_stmt     { $$ = $1; }
    ;

var_decl_stmt
    : prim_type TOK_IDENT TOK_SEMI {
        auto name = *$2;
        delete $2;
        $$ = new VarDeclStmt(false, std::unique_ptr<TypeSpec>($1), std::move(name), nullptr, makeLoc(@1));
    }
    | prim_type TOK_IDENT TOK_ASSIGN expr TOK_SEMI {
        auto name = *$2;
        delete $2;
        $$ = new VarDeclStmt(false, std::unique_ptr<TypeSpec>($1), std::move(name), std::unique_ptr<Expr>($4), makeLoc(@1));
    }
    | prim_type TOK_LBRACKET TOK_INT_LIT TOK_RBRACKET TOK_IDENT TOK_SEMI {
        auto name = *$5;
        delete $5;
        auto arr_ts = TypeSpec::makeArray(std::unique_ptr<TypeSpec>($1), static_cast<int>($3), makeLoc(@1));
        $$ = new VarDeclStmt(false, std::move(arr_ts), std::move(name), nullptr, makeLoc(@1));
    }
    | TOK_IDENT TOK_IDENT TOK_SEMI {
        auto tname = *$1; delete $1;
        auto vname = *$2; delete $2;
        auto ts = TypeSpec::makeStruct(std::move(tname), makeLoc(@1));
        $$ = new VarDeclStmt(false, std::move(ts), std::move(vname), nullptr, makeLoc(@1));
    }
    | TOK_IDENT TOK_IDENT TOK_ASSIGN expr TOK_SEMI {
        auto tname = *$1; delete $1;
        auto vname = *$2; delete $2;
        auto ts = TypeSpec::makeStruct(std::move(tname), makeLoc(@1));
        $$ = new VarDeclStmt(false, std::move(ts), std::move(vname), std::unique_ptr<Expr>($4), makeLoc(@1));
    }
    | TOK_LET TOK_IDENT TOK_ASSIGN expr TOK_SEMI {
        auto vname = *$2; delete $2;
        $$ = new VarDeclStmt(true, nullptr, std::move(vname), std::unique_ptr<Expr>($4), makeLoc(@1));
    }
    ;

if_stmt
    : TOK_IF TOK_LPAREN expr TOK_RPAREN stmt %prec LOWER_THAN_ELSE {
        $$ = new IfStmt(std::unique_ptr<Expr>($3), std::unique_ptr<Stmt>($5), nullptr, makeLoc(@1));
    }
    | TOK_IF TOK_LPAREN expr TOK_RPAREN stmt TOK_ELSE stmt {
        $$ = new IfStmt(std::unique_ptr<Expr>($3), std::unique_ptr<Stmt>($5), std::unique_ptr<Stmt>($7), makeLoc(@1));
    }
    ;

while_stmt
    : TOK_WHILE TOK_LPAREN expr TOK_RPAREN stmt {
        $$ = new WhileStmt(std::unique_ptr<Expr>($3), std::unique_ptr<Stmt>($5), makeLoc(@1));
    }
    ;

for_init_opt
    : /* empty */ { $$ = nullptr; }
    | prim_type TOK_IDENT TOK_ASSIGN expr {
        auto name = *$2; delete $2;
        $$ = new VarDeclStmt(false, std::unique_ptr<TypeSpec>($1), std::move(name), std::unique_ptr<Expr>($4), makeLoc(@1));
    }
    | prim_type TOK_IDENT {
        auto name = *$2; delete $2;
        $$ = new VarDeclStmt(false, std::unique_ptr<TypeSpec>($1), std::move(name), nullptr, makeLoc(@1));
    }
    | TOK_LET TOK_IDENT TOK_ASSIGN expr {
        auto name = *$2; delete $2;
        $$ = new VarDeclStmt(true, nullptr, std::move(name), std::unique_ptr<Expr>($4), makeLoc(@1));
    }
    | expr {
        $$ = new ExprStmt(std::unique_ptr<Expr>($1), makeLoc(@1));
    }
    ;

expr_opt
    : /* empty */ { $$ = nullptr; }
    | expr        { $$ = $1; }
    ;

for_stmt
    : TOK_FOR TOK_LPAREN for_init_opt TOK_SEMI expr_opt TOK_SEMI expr_opt TOK_RPAREN stmt {
        $$ = new ForStmt(
            std::unique_ptr<Stmt>($3),
            std::unique_ptr<Expr>($5),
            std::unique_ptr<Expr>($7),
            std::unique_ptr<Stmt>($9),
            makeLoc(@1)
        );
    }
    ;

return_stmt
    : TOK_RETURN TOK_SEMI {
        $$ = new ReturnStmt(nullptr, makeLoc(@1));
    }
    | TOK_RETURN expr TOK_SEMI {
        $$ = new ReturnStmt(std::unique_ptr<Expr>($2), makeLoc(@1));
    }
    ;

expr_stmt
    : expr TOK_SEMI {
        $$ = new ExprStmt(std::unique_ptr<Expr>($1), makeLoc(@1));
    }
    | TOK_SEMI {
        $$ = nullptr;
    }
    ;

expr
    : assign_expr { $$ = $1; }
    ;

assign_expr
    : logic_or_expr { $$ = $1; }
    | postfix_expr TOK_ASSIGN assign_expr {
        $$ = new AssignExpr(std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    ;

logic_or_expr
    : logic_and_expr { $$ = $1; }
    | logic_or_expr TOK_OR logic_and_expr {
        $$ = new BinaryExpr("||", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    ;

logic_and_expr
    : eq_expr { $$ = $1; }
    | logic_and_expr TOK_AND eq_expr {
        $$ = new BinaryExpr("&&", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    ;

eq_expr
    : rel_expr { $$ = $1; }
    | eq_expr TOK_EQ rel_expr {
        $$ = new BinaryExpr("==", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    | eq_expr TOK_NEQ rel_expr {
        $$ = new BinaryExpr("!=", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    ;

rel_expr
    : add_expr { $$ = $1; }
    | rel_expr TOK_LT add_expr {
        $$ = new BinaryExpr("<", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    | rel_expr TOK_LE add_expr {
        $$ = new BinaryExpr("<=", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    | rel_expr TOK_GT add_expr {
        $$ = new BinaryExpr(">", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    | rel_expr TOK_GE add_expr {
        $$ = new BinaryExpr(">=", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    ;

add_expr
    : mul_expr { $$ = $1; }
    | add_expr TOK_PLUS mul_expr {
        $$ = new BinaryExpr("+", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    | add_expr TOK_MINUS mul_expr {
        $$ = new BinaryExpr("-", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    ;

mul_expr
    : unary_expr { $$ = $1; }
    | mul_expr TOK_STAR unary_expr {
        $$ = new BinaryExpr("*", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    | mul_expr TOK_SLASH unary_expr {
        $$ = new BinaryExpr("/", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    | mul_expr TOK_PERCENT unary_expr {
        $$ = new BinaryExpr("%", std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    ;

unary_expr
    : postfix_expr { $$ = $1; }
    | TOK_MINUS unary_expr {
        $$ = new UnaryExpr("-", std::unique_ptr<Expr>($2), makeLoc(@1));
    }
    | TOK_PLUS unary_expr {
        $$ = new UnaryExpr("+", std::unique_ptr<Expr>($2), makeLoc(@1));
    }
    | TOK_NOT unary_expr {
        $$ = new UnaryExpr("!", std::unique_ptr<Expr>($2), makeLoc(@1));
    }
    ;

postfix_expr
    : primary_expr { $$ = $1; }
    | postfix_expr TOK_DOT TOK_IDENT {
        auto fld = *$3; delete $3;
        $$ = new FieldAccessExpr(std::unique_ptr<Expr>($1), std::move(fld), makeLoc(@2));
    }
    | postfix_expr TOK_LBRACKET expr TOK_RBRACKET {
        $$ = new ArrayIndexExpr(std::unique_ptr<Expr>($1), std::unique_ptr<Expr>($3), makeLoc(@2));
    }
    | TOK_IDENT TOK_LPAREN arg_list_opt TOK_RPAREN {
        auto callee = *$1; delete $1;
        auto args = std::move(*$3); delete $3;
        $$ = new CallExpr(std::move(callee), std::move(args), makeLoc(@1));
    }
    ;

arg_list_opt
    : /* empty */ {
        $$ = new std::vector<std::unique_ptr<Expr>>();
    }
    | arg_list { $$ = $1; }
    ;

arg_list
    : expr {
        auto* list = new std::vector<std::unique_ptr<Expr>>();
        list->emplace_back($1);
        $$ = list;
    }
    | arg_list TOK_COMMA expr {
        $1->emplace_back($3);
        $$ = $1;
    }
    ;

primary_expr
    : TOK_IDENT {
        auto name = *$1; delete $1;
        $$ = new IdentExpr(std::move(name), makeLoc(@1));
    }
    | TOK_INT_LIT {
        $$ = new IntLiteralExpr($1, makeLoc(@1));
    }
    | TOK_INT_LIT TOK_UNIT_OPEN unit_expr TOK_UNIT_CLOSE {
        $$ = new FloatLiteralExpr(static_cast<double>($1), std::unique_ptr<UnitExpr>($3), makeLoc(@1));
    }
    | TOK_FLOAT_LIT {
        $$ = new FloatLiteralExpr($1, nullptr, makeLoc(@1));
    }
    | TOK_FLOAT_LIT TOK_UNIT_OPEN unit_expr TOK_UNIT_CLOSE {
        $$ = new FloatLiteralExpr($1, std::unique_ptr<UnitExpr>($3), makeLoc(@1));
    }
    | TOK_TRUE {
        $$ = new BoolLiteralExpr(true, makeLoc(@1));
    }
    | TOK_FALSE {
        $$ = new BoolLiteralExpr(false, makeLoc(@1));
    }
    | TOK_LPAREN expr TOK_RPAREN {
        $$ = $2;
    }
    ;

%%

void yyerror(const char* msg) {
    if (g_parse_errors) {
        g_parse_errors->push_back(Diagnostic{
            "parser", "error", yylloc.first_line, yylloc.first_column,
            std::string("Syntax error: ") + (msg ? msg : "invalid syntax"), ""
        });
    }
}

namespace unilang {

ParseResult parseUniLangSource(const std::string& source) {
    ParseResult res;
    g_lex_line = 1;
    g_lex_col = 1;
    g_tokens = &res.tokens;
    g_parse_errors = &res.errors;
    g_parsed_program = std::make_unique<Program>();

    unilang_lexer_scan_string(source);
    int rc = yyparse();
    unilang_lexer_cleanup();

    g_tokens = nullptr;
    g_parse_errors = nullptr;

    res.success = (rc == 0 && res.errors.empty());
    res.program = std::move(g_parsed_program);
    return res;
}

} // namespace unilang
