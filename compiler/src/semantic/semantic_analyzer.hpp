#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "ast/ast.hpp"
#include "common/json.hpp"
#include "lexer/token.hpp"
#include "semantic/symbol_table.hpp"

namespace unilang {

struct ConversionRecord {
    int line = 1;
    int col = 1;
    std::string context;
    std::string from_unit;
    std::string to_unit;
    std::string dim_str;
    double factor = 1.0;

    Json toJson() const {
        Json j = Json::object();
        j.set("line", line);
        j.set("col", col);
        j.set("context", context);
        j.set("from_unit", from_unit);
        j.set("to_unit", to_unit);
        j.set("dim_str", dim_str);
        j.set("factor", factor);
        return j;
    }
};

struct EmitChannelInfo {
    std::string label;
    std::string type;
    std::string unit;
    std::string dim_str;

    Json toJson() const {
        Json j = Json::object();
        j.set("label", label);
        j.set("type", type);
        j.set("unit", unit);
        j.set("dim_str", dim_str);
        return j;
    }
};

struct SemanticResult {
    bool success = false;
    std::vector<Diagnostic> errors;
    std::vector<SymbolEntry> symbols;
    std::unordered_map<std::string, StructTypeInfo> structs;
    std::vector<std::string> struct_order;
    std::unordered_map<std::string, FuncSignature> functions;
    std::vector<std::string> func_order;
    std::vector<ConversionRecord> conversions;
    std::vector<EmitChannelInfo> emit_channels;

    int typeByteSize(const TypeInfo& t) const;
    Json toJson() const;
};

class SemanticAnalyzer {
public:
    SemanticResult analyze(Program& program);

private:
    SemanticResult result_;
    ScopedSymbolTable symtab_;
    const FuncSignature* current_func_ = nullptr;
    int block_counter_ = 0;

    void addError(SourceLoc loc, const std::string& msg, const std::string& detail = "",
                  const std::string& ltype = "", const std::string& ldim = "",
                  const std::string& rtype = "", const std::string& rdim = "");

    bool evalUnitExpr(const UnitExpr& uexpr, Unit& out_unit);
    TypeInfo resolveTypeSpec(const TypeSpec& ts);
    int computeByteSize(const TypeInfo& t) const;

    void analyzeStmt(Stmt& stmt);
    void analyzeBlock(BlockStmt& block, bool push_scope);
    void analyzeExpr(std::unique_ptr<Expr>& expr);
    bool checkAssignable(const TypeInfo& target, std::unique_ptr<Expr>& expr, SourceLoc loc, const std::string& context);
    bool isValidLValue(const Expr& expr) const;
    std::string exprLabel(const Expr& expr) const;
};

} // namespace unilang
