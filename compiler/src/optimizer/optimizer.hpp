#pragma once

#include <string>
#include <vector>

#include "common/json.hpp"
#include "ir/ir.hpp"

namespace unilang {

struct IRDiffRow {
    int raw_id = 0;
    std::string func_name;
    std::string raw_text;
    std::string raw_op;
    std::string raw_comment;
    std::string status; // "kept", "folded", "simplified", "eliminated"
    std::string opt_text;
    std::string reason;

    Json toJson() const {
        Json j = Json::object();
        j.set("raw_id", raw_id);
        j.set("func", func_name);
        j.set("raw_text", raw_text);
        j.set("raw_op", raw_op);
        if (!raw_comment.empty()) j.set("raw_comment", raw_comment);
        j.set("status", status);
        j.set("opt_text", opt_text);
        if (!reason.empty()) j.set("reason", reason);
        return j;
    }
};

struct OptimizationMetrics {
    bool enabled = true;
    int raw_instructions = 0;
    int optimized_instructions = 0;
    double reduction_percent = 0.0;
    int raw_conv_units = 0;
    int optimized_conv_units = 0;
    int conv_folded = 0;
    int redundant_conv_eliminated = 0;
    int constants_folded = 0;
    int algebraic_simplified = 0;
    int dead_code_eliminated = 0;
    int passes_run = 0;
    int raw_asm_lines = 0;
    int optimized_asm_lines = 0;

    Json toJson() const {
        Json j = Json::object();
        j.set("enabled", enabled);
        j.set("raw_instructions", raw_instructions);
        j.set("optimized_instructions", optimized_instructions);
        j.set("reduction_percent", reduction_percent);
        j.set("raw_conv_units", raw_conv_units);
        j.set("optimized_conv_units", optimized_conv_units);
        j.set("conv_folded", conv_folded);
        j.set("redundant_conv_eliminated", redundant_conv_eliminated);
        j.set("constants_folded", constants_folded);
        j.set("algebraic_simplified", algebraic_simplified);
        j.set("dead_code_eliminated", dead_code_eliminated);
        j.set("passes_run", passes_run);
        j.set("raw_asm_lines", raw_asm_lines);
        j.set("optimized_asm_lines", optimized_asm_lines);
        return j;
    }
};

struct OptimizationResult {
    IRProgram optimized_ir;
    OptimizationMetrics metrics;
    std::vector<IRDiffRow> diff;
};

class Optimizer {
public:
    OptimizationResult optimize(const IRProgram& raw_ir);

private:
    bool runUnitConversionPass(IRFunction& fn, OptimizationMetrics& m);
    bool runAlgebraicSimplificationPass(IRFunction& fn, OptimizationMetrics& m);
    bool runConstFoldAndPropPass(IRFunction& fn, OptimizationMetrics& m);
    bool runDeadCodeEliminationPass(IRFunction& fn, OptimizationMetrics& m);
};

} // namespace unilang
