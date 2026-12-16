#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "ast/ast.hpp"
#include "ir/ir.hpp"
#include "semantic/semantic_analyzer.hpp"

namespace unilang {

class IRGenerator {
public:
    IRProgram generate(const Program& program, const SemanticResult& sem);

private:
    const SemanticResult* sem_ = nullptr;
    IRFunction* cur_func_ = nullptr;
    int temp_counter_ = 0;
    int label_counter_ = 0;
    std::unordered_map<std::string, int> name_counts_;

    struct ScopedVar {
        std::string ir_name;
        TypeInfo type;
    };
    std::vector<std::unordered_map<std::string, ScopedVar>> scopes_;

    static IRValType toIRValType(const TypeInfo& t);
    std::string newTempName();
    std::string newLabel(const std::string& prefix = "L");
    std::string makeUniqueVarName(const std::string& src_name);
    void pushScope();
    void popScope();
    const ScopedVar* lookupVar(const std::string& src_name) const;
    void declareLocalVar(const std::string& src_name, const TypeInfo& type, bool is_param);

    void emit(IROp op, IROperand dst, IROperand src1 = IROperand::none(),
              IROperand src2 = IROperand::none(), std::string comment = "", int extra_bytes = 8);

    void genStmt(const Stmt& stmt);
    IROperand genExpr(const Expr& expr);
    bool resolveStructFieldChain(const Expr& expr, std::string& base_ir_name, int& total_offset);
};

} // namespace unilang
