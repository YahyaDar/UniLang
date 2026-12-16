#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "ast/ast.hpp"
#include "codegen/x86_64_codegen.hpp"
#include "common/json.hpp"
#include "ir/ir_generator.hpp"
#include "optimizer/optimizer.hpp"
#include "semantic/semantic_analyzer.hpp"

using namespace unilang;

static void printUsage(const char* argv0) {
    std::cerr << "UniLang Compiler (unic) — CS424 Unit-Safe Compiler\n"
              << "Usage: " << argv0 << " <input.uni> [options]\n"
              << "Options:\n"
              << "  -o <file.s>     Write x86-64 GAS assembly to file\n"
              << "  --dump-json     Print full 6-phase compiler pipeline state as JSON to stdout\n"
              << "  --no-opt        Disable Phase 5 optimizations when generating machine code\n"
              << "  --abi=win64     Emit Windows x64 ABI assembly (default on Windows)\n"
              << "  --abi=sysv      Emit System V AMD64 ABI assembly (default on Linux/macOS)\n";
}

int main(int argc, char** argv) {
    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }

    std::string input_path;
    std::string output_path;
    bool dump_json = false;
    bool enable_opt = true;
    TargetABI abi = X86_64Codegen::defaultABI();

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--dump-json") {
            dump_json = true;
        } else if (arg == "--no-opt") {
            enable_opt = false;
        } else if (arg == "--abi=win64") {
            abi = TargetABI::Win64;
        } else if (arg == "--abi=sysv") {
            abi = TargetABI::SysV;
        } else if (arg == "-o" && i + 1 < argc) {
            output_path = argv[++i];
        } else if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if (arg[0] != '-') {
            input_path = arg;
        } else {
            std::cerr << "Unknown option: " << arg << "\n";
            return 1;
        }
    }

    if (input_path.empty()) {
        std::cerr << "Error: No input file specified.\n";
        return 1;
    }

    std::ifstream ifs(input_path);
    if (!ifs) {
        std::cerr << "Error: Could not open input file '" << input_path << "'.\n";
        return 1;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    std::string source = ss.str();

    using Clock = std::chrono::steady_clock;
    auto msSince = [](Clock::time_point t0, Clock::time_point t1) {
        return std::chrono::duration<double, std::milli>(t1 - t0).count();
    };

    auto t_start = Clock::now();

    // ========================================================
    // Phase 1 & 2: Lexical & Syntax Analysis (Flex + Bison)
    // ========================================================
    auto t0 = Clock::now();
    ParseResult parse_res = parseUniLangSource(source);
    auto t1 = Clock::now();
    double t_lex_parse = msSince(t0, t1);

    Json root = Json::object();
    Json tok_arr = Json::array();
    for (const auto& tk : parse_res.tokens) tok_arr.push_back(tk.toJson());
    root.set("tokens", std::move(tok_arr));
    root.set("abi", abi == TargetABI::Win64 ? "win64" : "sysv");
    root.set("optimization_enabled", enable_opt);

    if (!parse_res.success) {
        std::string stage = "parser";
        for (const auto& e : parse_res.errors) {
            if (e.stage == "lexer") { stage = "lexer"; break; }
        }
        root.set("success", false);
        root.set("stage_failed", stage);
        Json err_arr = Json::array();
        for (const auto& e : parse_res.errors) err_arr.push_back(e.toJson());
        root.set("errors", std::move(err_arr));
        root.set("ast", nullptr);
        root.set("semantics", nullptr);
        root.set("raw_ir", Json::array());
        root.set("optimized_ir", Json::array());
        root.set("ir_diff", Json::array());
        root.set("optimization_metrics", nullptr);
        root.set("assembly", "");

        Json timings = Json::object();
        timings.set("lex_parse_ms", t_lex_parse);
        timings.set("total_ms", msSince(t_start, Clock::now()));
        root.set("timings", std::move(timings));

        if (dump_json) {
            std::cout << root.dump(2) << "\n";
        } else {
            for (const auto& e : parse_res.errors) {
                std::cerr << "[" << e.stage << "] Line " << e.line << ", Col " << e.col
                          << ": " << e.message << "\n";
            }
        }
        return 1;
    }

    // ========================================================
    // Phase 3: Semantic Analysis & Dimensional Algebra Engine
    // ========================================================
    auto t2 = Clock::now();
    SemanticAnalyzer analyzer;
    SemanticResult sem_res = analyzer.analyze(*parse_res.program);
    auto t3 = Clock::now();
    double t_semantic = msSince(t2, t3);

    root.set("ast", parse_res.program->toJson());
    root.set("semantics", sem_res.toJson());

    if (!sem_res.success) {
        root.set("success", false);
        root.set("stage_failed", "semantic");
        Json err_arr = Json::array();
        for (const auto& e : sem_res.errors) err_arr.push_back(e.toJson());
        root.set("errors", std::move(err_arr));
        root.set("raw_ir", Json::array());
        root.set("optimized_ir", Json::array());
        root.set("ir_diff", Json::array());
        root.set("optimization_metrics", nullptr);
        root.set("assembly", "");

        Json timings = Json::object();
        timings.set("lex_parse_ms", t_lex_parse);
        timings.set("semantic_ms", t_semantic);
        timings.set("total_ms", msSince(t_start, Clock::now()));
        root.set("timings", std::move(timings));

        if (dump_json) {
            std::cout << root.dump(2) << "\n";
        } else {
            for (const auto& e : sem_res.errors) {
                std::cerr << "[semantic] Line " << e.line << ", Col " << e.col
                          << ": " << e.message << "\n";
                if (!e.detail.empty()) std::cerr << "  -> " << e.detail << "\n";
            }
        }
        return 1;
    }

    // ========================================================
    // Phase 4: Three-Address Code (3AC) Intermediate Code Gen
    // ========================================================
    auto t4 = Clock::now();
    IRGenerator ir_gen;
    IRProgram raw_ir = ir_gen.generate(*parse_res.program, sem_res);
    auto t5 = Clock::now();
    double t_ir = msSince(t4, t5);

    // ========================================================
    // Phase 5: Multi-Pass Unit-Aware 3AC Optimizer
    // ========================================================
    auto t6 = Clock::now();
    Optimizer optimizer;
    OptimizationResult opt_res = optimizer.optimize(raw_ir);
    auto t7 = Clock::now();
    double t_opt = msSince(t6, t7);

    // ========================================================
    // Phase 6: x86-64 Machine Code Generation (Zero-Cost Unit Erasure)
    // ========================================================
    auto t8 = Clock::now();
    X86_64Codegen codegen(abi);
    CodegenResult raw_asm = codegen.generate(raw_ir);
    CodegenResult opt_asm = codegen.generate(opt_res.optimized_ir);
    auto t9 = Clock::now();
    double t_codegen = msSince(t8, t9);

    opt_res.metrics.enabled = enable_opt;
    opt_res.metrics.raw_asm_lines = raw_asm.line_count;
    opt_res.metrics.optimized_asm_lines = opt_asm.line_count;

    const CodegenResult& active_asm = enable_opt ? opt_asm : raw_asm;

    if (!output_path.empty()) {
        std::ofstream ofs(output_path);
        if (!ofs) {
            std::cerr << "Error: Could not write assembly output to '" << output_path << "'.\n";
            return 1;
        }
        ofs << active_asm.assembly;
    }

    root.set("success", true);
    root.set("stage_failed", nullptr);
    root.set("errors", Json::array());
    root.set("raw_ir", raw_ir.toJson());
    root.set("optimized_ir", opt_res.optimized_ir.toJson());

    Json diff_arr = Json::array();
    for (const auto& d : opt_res.diff) diff_arr.push_back(d.toJson());
    root.set("ir_diff", std::move(diff_arr));

    root.set("optimization_metrics", opt_res.metrics.toJson());
    root.set("assembly", active_asm.assembly);

    Json asm_stats = Json::object();
    asm_stats.set("active_lines", active_asm.line_count);
    asm_stats.set("active_instructions", active_asm.instruction_count);
    asm_stats.set("raw_lines", raw_asm.line_count);
    asm_stats.set("raw_instructions", raw_asm.instruction_count);
    asm_stats.set("optimized_lines", opt_asm.line_count);
    asm_stats.set("optimized_instructions", opt_asm.instruction_count);
    asm_stats.set("rodata_constants", active_asm.rodata_constants);
    asm_stats.set("unit_metadata_bytes", 0);
    root.set("assembly_stats", std::move(asm_stats));

    Json timings = Json::object();
    timings.set("lex_parse_ms", t_lex_parse);
    timings.set("semantic_ms", t_semantic);
    timings.set("ir_gen_ms", t_ir);
    timings.set("optimize_ms", t_opt);
    timings.set("codegen_ms", t_codegen);
    timings.set("total_ms", msSince(t_start, Clock::now()));
    root.set("timings", std::move(timings));

    if (dump_json) {
        std::cout << root.dump(2) << "\n";
    } else if (output_path.empty()) {
        std::cout << active_asm.assembly;
    }

    return 0;
}
