# UniLang: A Unit-Safe Compiler & Engineering Simulation Workbench

**CS424 — Compiler Construction (Term Project + OEL)**

UniLang is a statically typed, unit-safe programming language, 6-phase native x86-64 compiler (`unic`), and interactive split-screen engineering/medical simulation studio. It catches dimensional mismatches (such as the 1999 NASA Mars Climate Orbiter `lbf` vs. `N` failure) at compile time, inserts automatic SI scaling conversions, folds and eliminates conversions in Three-Address Code (3AC) IR, and emits zero-overhead x86-64 SSE2 assembly with complete unit erasure.

---

## Architecture (6 CS424 Compiler Phases)

| Phase | Implementation | Highlights |
| :--- | :--- | :--- |
| **1. Lexical Analyzer** | `compiler/src/lexer/lexer.l` (Flex) | Line/column tracking, `<UNIT_MODE>` start conditions avoiding `<`/`>` comparison collisions, JSON token export |
| **2. Syntax Analyzer** | `compiler/src/parser/parser.y` (Bison) | Conflict-free LALR(1) grammar supporting structs, fixed-size arrays, functions, recursion, `let` inference, loops, and typed AST JSON export |
| **3. Semantic Analyzer** | `compiler/src/semantic/` | Scoped symbol tables, canonical `[L, M, T]` dimensional algebra engine, automatic `UnitConvert` insertion, `sqrt`/`sin`/`cos` dimensional rules |
| **4. Intermediate Code Gen** | `compiler/src/ir/` | Typed Three-Address Code (3AC) with explicit `CONV_UNIT`, `LOAD_FIELD`/`STORE_FIELD`, `LOAD_IDX`/`STORE_IDX`, `PARAM`/`CALL`/`RET` |
| **5. Code Optimization** | `compiler/src/optimizer/` | Unit-conversion constant folding, redundant round-trip conversion elimination, constant folding/propagation, algebraic simplification, dead code elimination, side-by-side IR diff |
| **6. Machine Code Gen** | `compiler/src/codegen/x86_64_codegen.cpp` | Valid x86-64 GAS assembly using SSE2 scalar double registers (`xmm0`–`xmm15`), Win64 & SysV ABI support, **0 bytes runtime unit metadata** |

---

## Repository Structure

```text
├── compiler/
│   ├── CMakeLists.txt
│   ├── runtime/runtime.c             # Native C runtime (print, emit_point, math)
│   └── src/
│       ├── main.cpp                  # CLI (--dump-json, --no-opt, -o out.s, --abi=win64|sysv)
│       ├── common/json.hpp
│       ├── lexer/lexer.l
│       ├── parser/parser.y
│       ├── ast/ast.hpp & ast.cpp
│       ├── semantic/units.hpp, symbol_table.hpp, semantic_analyzer.cpp
│       ├── ir/ir.hpp & ir_generator.cpp
│       ├── optimizer/optimizer.cpp
│       └── codegen/x86_64_codegen.cpp
├── server/index.js                   # Express API invoking unic + gcc -O0 + native execution
├── web/                              # React + Vite + Tailwind + Recharts Workbench UI
└── examples/
    ├── mars_orbiter_fixed.uni
    ├── mars_orbiter_bug.uni
    ├── projectile_sim.uni
    └── drug_dosage.uni
```

---

## Quick Start

### 1. Build the Compiler (`unic`)
Requires CMake, a C++17 compiler (`g++`), Flex (`win_flex` or `flex`), and Bison (`win_bison` or `bison`):

```bash
cmake -S compiler -B compiler/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build compiler/build
```

### 2. Run the Compiler CLI Directly

```bash
# Compile with optimizations and dump full 6-phase JSON
./compiler/build/unic examples/mars_orbiter_fixed.uni --dump-json -o out.s

# Assemble & link with the C runtime (gcc -O0 so only UniLang Phase 5 optimizes)
gcc out.s compiler/runtime/runtime.c -O0 -lm -o orbiter
./orbiter

# Test compile-time dimensional safety catch
./compiler/build/unic examples/mars_orbiter_bug.uni
```

### 3. Launch the Interactive Workbench UI

```bash
npm --prefix server install
npm --prefix web install
npm --prefix web run build

# Serves both API and production Workbench UI at http://localhost:3001
npm --prefix server start
```

For frontend hot-reload development, run `npm --prefix server start` alongside `npm --prefix web run dev` (Vite proxies `/api` to port `3001`).
