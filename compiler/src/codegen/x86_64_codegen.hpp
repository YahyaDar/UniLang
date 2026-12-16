#pragma once

#include <string>
#include "ir/ir.hpp"

namespace unilang {

enum class TargetABI {
    Win64,
    SysV
};

struct CodegenResult {
    std::string assembly;
    int line_count = 0;
    int instruction_count = 0;
    int rodata_constants = 0;
};

class X86_64Codegen {
public:
    explicit X86_64Codegen(TargetABI abi = defaultABI()) : abi_(abi) {}

    static TargetABI defaultABI() {
#ifdef _WIN32
        return TargetABI::Win64;
#else
        return TargetABI::SysV;
#endif
    }

    CodegenResult generate(const IRProgram& program);

private:
    TargetABI abi_;
};

} // namespace unilang
