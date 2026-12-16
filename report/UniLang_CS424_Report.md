# CS424 Compiler Construction Term Project + OEL Report
## UniLang (`unic`) — A Unit-Safe Compiler & Engineering Simulation Workbench

---

## 1. Group Members

| No. | Student Name | Roll Number | Responsibilities |
| :-: | :--- | :--- | :--- |
| 1 | **Yahya Qadeer Dar** | `[Enter Roll No.]` | Compiler front-end (Flex/Bison), dimensional algebra semantic analyzer, 3AC IR & optimizer, x86-64 codegen, Workbench UI & testing |
| 2 | `[Optional Member 2]` | `[Roll No.]` | `[Optional]` |
| 3 | `[Optional Member 3]` | `[Roll No.]` | `[Optional]` |

---

## 2. Compiler Name & Overview

- **Compiler Name:** **UniLang** (CLI executable: `unic`)
- **Language:** UniLang (`.uni`) — statically typed, unit-safe programming language for aerospace/physics simulations and clinical drug-dosage calculations.
- **Target:** Native x86-64 GAS Assembly (SSE2 `xmm0`–`xmm15`, Win64 & SysV ABI) with **zero-cost unit erasure** (`0 bytes` runtime unit metadata).
- **Toolchain:** C++17, Flex (`win_flex 2.6.4`), Bison (`GNU Bison 3.8.2`), CMake + Ninja, MinGW-W64 `gcc/g++ 16.2.0`, Node.js/Express, React + Vite + Tailwind CSS + Recharts.

---

## 3. Sample Examples and Outputs for Lexer (Phase 1 — 5%)

Implemented in `compiler/src/lexer/lexer.l` using Flex exclusive start conditions (`<EXPECT_UNIT>`, `<UNIT_MODE>`, `<BLOCK_COMMENT>`) and trailing-context rules (`float/[ \t]*<`, `{FLOAT_STD}/{UNIT_TAIL}`) so unit brackets never collide with `<` / `>` comparisons.

**Live Token Output Excerpt (`examples/mars_orbiter_fixed.uni` — 271 total tokens):**

| # | Token Type | Category | Lexeme | Line:Col |
| -: | :--- | :--- | :--- | -: |
| 4 | `TOK_FLOAT` | `KEYWORD` | `float` | `8:5` |
| 5 | `TOK_UNIT_OPEN` | `UNIT` | `<` | `8:10` |
| 6 | `TOK_UNIT_IDENT` | `UNIT` | `N` | `8:11` |
| 7 | `TOK_UNIT_CLOSE` | `UNIT` | `>` | `8:12` |
| 8 | `TOK_IDENT` | `IDENT` | `thrust` | `8:14` |
| 9 | `TOK_SEMI` | `PUNCT` | `;` | `8:20` |
| 84 | `TOK_IDENT` | `IDENT` | `orbiter` | `25:5` |
| 85 | `TOK_DOT` | `PUNCT` | `.` | `25:12` |
| 86 | `TOK_IDENT` | `IDENT` | `altitude` | `25:13` |
| 87 | `TOK_ASSIGN` | `OPERATOR` | `=` | `25:22` |
| 88 | `TOK_FLOAT_LIT` | `LITERAL` | `150.0` | `25:24` |
| 89 | `TOK_UNIT_OPEN` | `UNIT` | `<` | `25:29` |
| 90 | `TOK_UNIT_IDENT` | `UNIT` | `km` | `25:30` |
| 91 | `TOK_UNIT_CLOSE` | `UNIT` | `>` | `25:32` |
| 92 | `TOK_SEMI` | `PUNCT` | `;` | `25:33` |
| 107 | `TOK_IDENT` | `IDENT` | `main_engine` | `29:5` |
| 108 | `TOK_DOT` | `PUNCT` | `.` | `29:16` |
| 109 | `TOK_IDENT` | `IDENT` | `thrust` | `29:17` |
| 110 | `TOK_ASSIGN` | `OPERATOR` | `=` | `29:24` |
| 111 | `TOK_FLOAT_LIT` | `LITERAL` | `22.0` | `29:26` |
| 112 | `TOK_UNIT_OPEN` | `UNIT` | `<` | `29:30` |
| 113 | `TOK_UNIT_IDENT` | `UNIT` | `lbf` | `29:31` |
| 114 | `TOK_UNIT_CLOSE` | `UNIT` | `>` | `29:34` |
| 115 | `TOK_SEMI` | `PUNCT` | `;` | `29:35` |
| 196 | `TOK_FOR` | `KEYWORD` | `for` | `46:5` |
| 197 | `TOK_LPAREN` | `PUNCT` | `(` | `46:9` |
| 198 | `TOK_INT` | `KEYWORD` | `int` | `46:10` |
| 199 | `TOK_IDENT` | `IDENT` | `i` | `46:14` |
| 200 | `TOK_ASSIGN` | `OPERATOR` | `=` | `46:16` |
| 201 | `TOK_INT_LIT` | `LITERAL` | `0` | `46:18` |

---

## 4. Sample Examples and Outputs for Parser (Phase 2 — 15%)

Implemented in `compiler/src/parser/parser.y` as a conflict-free LALR(1) Bison grammar (**0 shift/reduce conflicts, 0 reduce/reduce conflicts** verified via `win_bison -Wcounterexamples`).

**Live Typed AST Output (`examples/mars_orbiter_fixed.uni`):**

```text
Program
  structs:
    [0] StructDecl (name=Thruster, total_bytes=16)
      fields:
        [0] FieldDecl (name=thrust, declared_type=float<N>, type=float<N>, dim=[L=1, M=1, T=-2], offset=0)
        [1] FieldDecl (name=burn_time, declared_type=float<s>, type=float<s>, dim=[L=0, M=0, T=1], offset=8)
    [1] StructDecl (name=Spacecraft, total_bytes=24)
      fields:
        [0] FieldDecl (name=mass, declared_type=float<kg>, type=float<kg>, dim=[L=0, M=1, T=0], offset=0)
        [1] FieldDecl (name=altitude, declared_type=float<m>, type=float<m>, dim=[L=1, M=0, T=0], offset=8)
        [2] FieldDecl (name=velocity, declared_type=float<m/s>, type=float<m/s>, dim=[L=1, M=0, T=-1], offset=16)
  functions:
    [0] FuncDecl (name=compute_impulse, return_type=float<N*s>, resolved_return_type=float<N*s>)
      params:
        [0] Param (name=t, declared_type=Thruster, type=Thruster)
      body: Block
        statements:
          [0] ReturnStmt
            value: BinaryExpr (type=float<N*s>, dim=[L=1, M=1, T=-1], op=*)
              left: FieldAccess (type=float<N>, dim=[L=1, M=1, T=-2], field=thrust, offset=0)
                object: Ident (type=Thruster, name=t)
              right: FieldAccess (type=float<s>, dim=[L=0, M=0, T=1], field=burn_time, offset=8)
                object: Ident (type=Thruster, name=t)
    [1] FuncDecl (name=main, return_type=void)
      body: Block
        statements:
          [0] VarDecl (name=orbiter, inferred=False, declared_type=Spacecraft, type=Spacecraft)
          [1] ExprStmt
            expr: AssignExpr (type=float<kg>, dim=[L=0, M=1, T=0])
              target: FieldAccess (type=float<kg>, dim=[L=0, M=1, T=0], field=mass, offset=0)
                object: Ident (type=Spacecraft, name=orbiter)
              value: UnitLiteral (type=float<kg>, dim=[L=0, M=1, T=0], value=338, unit=kg)
          [2] ExprStmt
            expr: AssignExpr (type=float<m>, dim=[L=1, M=0, T=0])
              target: FieldAccess (type=float<m>, dim=[L=1, M=0, T=0], field=altitude, offset=8)
                object: Ident (type=Spacecraft, name=orbiter)
              value: UnitConvert (type=float<m>, dim=[L=1, M=0, T=0], from_unit=km, to_unit=m, scale_factor=1000)
                inner: UnitLiteral (type=float<km>, dim=[L=1, M=0, T=0], value=150, unit=km)
          [3] ExprStmt
            expr: AssignExpr (type=float<m/s>, dim=[L=1, M=0, T=-1])
              target: FieldAccess (type=float<m/s>, dim=[L=1, M=0, T=-1], field=velocity, offset=16)
                object: Ident (type=Spacecraft, name=orbiter)
              value: UnitLiteral (type=float<m/s>, dim=[L=1, M=0, T=-1], value=0, unit=m/s)
          [4] VarDecl (name=main_engine, inferred=False, declared_type=Thruster, type=Thruster)
          [5] ExprStmt
            expr: AssignExpr (type=float<N>, dim=[L=1, M=1, T=-2])
              target: FieldAccess (type=float<N>, dim=[L=1, M=1, T=-2], field=thrust, offset=0)
                object: Ident (type=Thruster, name=main_engine)
              value: UnitConvert (type=float<N>, dim=[L=1, M=1, T=-2], from_unit=lbf, to_unit=N, scale_factor=4.4482216)
                inner: UnitLiteral (type=float<lbf>, dim=[L=1, M=1, T=-2], value=22, unit=lbf)
          [6] ExprStmt
            expr: AssignExpr (type=float<s>, dim=[L=0, M=0, T=1])
              target: FieldAccess (type=float<s>, dim=[L=0, M=0, T=1], field=burn_time, offset=8)
                object: Ident (type=Thruster, name=main_engine)
              value: UnitLiteral (type=float<s>, dim=[L=0, M=0, T=1], value=10, unit=s)
          [7] VarDecl (name=impulse, inferred=True, type=float<N*s>, dim=[L=1, M=1, T=-1])
            init: CallExpr (type=float<N*s>, dim=[L=1, M=1, T=-1], callee=compute_impulse)
              args:
                [0] Ident (type=Thruster, name=main_engine)
          [8] VarDecl (name=delta_v, inferred=True, type=float<m/s>, dim=[L=1, M=0, T=-1])
            init: BinaryExpr (type=float<m/s>, dim=[L=1, M=0, T=-1], op=/)
              left: Ident (type=float<N*s>, dim=[L=1, M=1, T=-1], name=impulse)
              right: FieldAccess (type=float<kg>, dim=[L=0, M=1, T=0], field=mass, offset=0)
                object: Ident (type=Spacecraft, name=orbiter)
          [9] VarDecl (name=alt_in_km, inferred=False, declared_type=float<km>, type=float<km>, dim=[L=1, M=0, T=0])
            init: UnitConvert (type=float<km>, dim=[L=1, M=0, T=0], from_unit=m, to_unit=km, scale_factor=0.001)
              inner: FieldAccess (type=float<m>, dim=[L=1, M=0, T=0], field=altitude, offset=8)
                object: Ident (type=Spacecraft, name=orbiter)
```

---

## 5. Semantic Analyzer & Dimensional Algebra Engine (Phase 3 — 15%)

Every dimensioned float carries `Unit = <L, M, T, scale, offset>` with relative tolerance `1e-9`.

### Automatic Conversions Inserted (`mars_orbiter_fixed.uni` & `drug_dosage.uni`)

| File | Line | Conversion | Factor | Dimension | Context |
| :--- | :---: | :--- | :---: | :--- | :--- |
| `mars_orbiter_fixed.uni` | L25 | `<km> -> <m>` | `×1000` | `[L=1, M=0, T=0]` | assignment to 'orbiter.altitude' |
| `mars_orbiter_fixed.uni` | L29 | `<lbf> -> <N>` | `×4.448222` | `[L=1, M=1, T=-2]` | assignment to 'main_engine.thrust' |
| `mars_orbiter_fixed.uni` | L36 | `<m> -> <km>` | `×0.001` | `[L=1, M=0, T=0]` | initialization of 'alt_in_km' |
| `mars_orbiter_fixed.uni` | L37 | `<km> -> <m>` | `×1000` | `[L=1, M=0, T=0]` | initialization of 'verified_alt' |
| `drug_dosage.uni` | L25 | `<lb> -> <kg>` | `×0.4535924` | `[L=0, M=1, T=0]` | assignment to 'patient.weight' |
| `drug_dosage.uni` | L30 | `<L> -> <mL>` | `×1000` | `[L=3, M=0, T=0]` | assignment to 'iv_bag.volume' |
| `drug_dosage.uni` | L40 | `<min> -> <hr>` | `×0.01666667` | `[L=0, M=0, T=1]` | initialization of 'dt' |

### Compile-Time Dimensional Bug Catch (`examples/mars_orbiter_bug.uni`)

```text
[semantic] Line 20, Col 5: Dimensional Mismatch in return from 'compute_impulse' — cannot convert 'float<N>' [L=1, M=1, T=-2] to 'float<N*s>' [L=1, M=1, T=-1]
  Target/Left : float<N*s> [L=1, M=1, T=-1]
  Source/Right: float<N> [L=1, M=1, T=-2]
  Detail      : Physical dimensions must match exactly across assignments, returns, and function arguments.
[semantic] Line 34, Col 42: Dimensional Mismatch — cannot add 'float<m>' [L=1, M=0, T=0] and 'float<s>' [L=0, M=0, T=1]
  Target/Left : float<m> [L=1, M=0, T=0]
  Source/Right: float<s> [L=0, M=0, T=1]
  Detail      : Addition and subtraction require identical physical dimensions [L, M, T].
```

---

## 6. Sample Examples: Intermediate Code Generation (Phase 4 — 15%)

**Complete Raw 3AC IR (`examples/mars_orbiter_fixed.uni` — 54 instructions, 4 explicit `CONV_UNIT` ops):**

```text
00  [compute_impulse]  LOAD_FIELD t0, t[+0]  ; .thrust
01  [compute_impulse]  LOAD_FIELD t1, t[+8]  ; .burn_time
02  [compute_impulse]  MUL t2, t0, t1  ; unit: N*s
03  [compute_impulse]  RET t2
04  [main]  STORE_FIELD orbiter[+0], 338.0  ; .mass
05  [main]  CONV_UNIT t0, 150.0, 1000.0  ; km -> m
06  [main]  STORE_FIELD orbiter[+8], t0  ; .altitude
07  [main]  STORE_FIELD orbiter[+16], 0.0  ; .velocity
08  [main]  CONV_UNIT t1, 22.0, 4.4482216  ; lbf -> N
09  [main]  STORE_FIELD main_engine[+0], t1  ; .thrust
10  [main]  STORE_FIELD main_engine[+8], 10.0  ; .burn_time
11  [main]  PARAM main_engine
12  [main]  CALL t2, compute_impulse, 1
13  [main]  MOV impulse, t2  ; inferred float<N*s>
14  [main]  LOAD_FIELD t3, orbiter[+0]  ; .mass
15  [main]  DIV t4, impulse, t3  ; unit: m/s
16  [main]  MOV delta_v, t4  ; inferred float<m/s>
17  [main]  LOAD_FIELD t5, orbiter[+8]  ; .altitude
18  [main]  CONV_UNIT t6, t5, 0.001  ; m -> km
19  [main]  MOV alt_in_km, t6
20  [main]  CONV_UNIT t7, alt_in_km, 1000.0  ; km -> m
21  [main]  MOV verified_alt, t7
22  [main]  STORE_FIELD orbiter[+8], verified_alt  ; .altitude
23  [main]  MOV dt, 1.0
24  [main]  PRINT impulse
25  [main]  PRINT delta_v
26  [main]  MOV i, 0
27  [main]  L_for_cond_0:
28  [main]  CMP_LT t8, i, 20
29  [main]  JMP_IF_FALSE t8, L_for_end_1
30  [main]  LOAD_FIELD t9, orbiter[+16]  ; .velocity
31  [main]  ADD t10, t9, delta_v
32  [main]  STORE_FIELD orbiter[+16], t10  ; .velocity
33  [main]  LOAD_FIELD t11, orbiter[+8]  ; .altitude
34  [main]  LOAD_FIELD t12, orbiter[+16]  ; .velocity
35  [main]  MUL t13, t12, dt  ; unit: m
36  [main]  SUB t14, t11, t13
37  [main]  STORE_FIELD orbiter[+8], t14  ; .altitude
38  [main]  LOAD_FIELD t15, orbiter[+8]  ; .altitude
39  [main]  STORE_IDX altitude_log[i], t15
40  [main]  INT_TO_FLOAT t16, i  ; int -> float
41  [main]  LOAD_FIELD t17, orbiter[+8]  ; .altitude
42  [main]  LOAD_FIELD t18, orbiter[+16]  ; .velocity
43  [main]  PARAM t16
44  [main]  PARAM t17
45  [main]  PARAM t18
46  [main]  EMIT_POINT 3
47  [main]  ADD t19, i, 1
48  [main]  MOV i, t19
49  [main]  JMP L_for_cond_0
50  [main]  L_for_end_1:
51  [main]  LOAD_IDX t20, altitude_log[19]
52  [main]  PRINT t20
53  [main]  RET
```

---

## 7. Sample Examples of Code Optimization (Phase 5 — 10%)

Five iterative optimization passes in `compiler/src/optimizer/optimizer.cpp`:
1. Unit-Conversion Constant Folding
2. Redundant / Chained Conversion Elimination (`m -> km -> m` cancelled)
3. Algebraic Simplification (`x * 1.0`, `x + 0.0`, `CONV_UNIT x, 1.0`)
4. Basic-Block & Entry-Block Constant/Copy Propagation + Constant Folding
5. Dead Code Elimination (unreachable code + unused pure temporaries)

### Multi-Benchmark Results

| Program | Raw -> Opt IR | `CONV_UNIT` | Fold/RndTrip/Const/Alg/DCE | Raw -> Opt ASM | OPT == NO-OPT |
| :--- | :---: | :---: | :---: | :---: | :---: |
| `mars_orbiter_fixed.uni` | 54 -> 45 (-16.7%) | 4 -> 0 | 2/1/0/1/9 | 208 -> 172 | IDENTICAL |
| `projectile_sim.uni` | 80 -> 67 (-16.2%) | 5 -> 0 | 3/1/1/0/13 | 278 -> 233 | IDENTICAL |
| `drug_dosage.uni` | 58 -> 50 (-13.8%) | 3 -> 0 | 3/0/0/0/8 | 219 -> 191 | IDENTICAL |

---

## 8. Sample Examples of Machine Code Generation (Phase 6 — 15%)

**Generated x86-64 GAS Assembly Excerpt (`mars_orbiter_fixed.uni`, 0 bytes unit metadata):**

```asm
# ================================================================
# UniLang x86-64 GAS Assembly (Zero-Cost Unit Erasure Verified)
# Target ABI: Windows x64 (Microsoft ABI)
# All physical units erased -> raw IEEE-754 doubles (xmm0-xmm15)
# ================================================================

.text

.globl compute_impulse
compute_impulse:
    pushq %rbp
    movq %rsp, %rbp
    subq $64, %rsp
    movq %rcx, -8(%rbp)
    movq -8(%rbp), %rax
    movsd 0(%rax), %xmm0
    movsd %xmm0, -16(%rbp)
    movq -8(%rbp), %rax
    movsd 8(%rax), %xmm0
    movsd %xmm0, -24(%rbp)
    movsd -16(%rbp), %xmm0
    movsd -24(%rbp), %xmm1
    mulsd %xmm1, %xmm0
    movsd %xmm0, -32(%rbp)
    movsd -32(%rbp), %xmm0
    jmp .L_ret_compute_impulse
.L_ret_compute_impulse:
    movq %rbp, %rsp
    popq %rbp
    ret

.globl main
main:
    pushq %rbp
    movq %rsp, %rbp
    subq $432, %rsp
    leaq -24(%rbp), %rax
    movsd .LC_f0(%rip), %xmm0
    movsd %xmm0, 0(%rax)
    leaq -24(%rbp), %rax
    movsd .LC_f1(%rip), %xmm0
    movsd %xmm0, 8(%rax)
    leaq -24(%rbp), %rax
    movsd .LC_f2(%rip), %xmm0
    movsd %xmm0, 16(%rax)
    leaq -40(%rbp), %rax
    movsd .LC_f3(%rip), %xmm0
    movsd %xmm0, 0(%rax)
    leaq -40(%rbp), %rax
    movsd .LC_f4(%rip), %xmm0
    movsd %xmm0, 8(%rax)
    leaq -40(%rbp), %r10
    leaq -392(%rbp), %rax
    movq 0(%r10), %r11
    movq %r11, 0(%rax)
    movq 8(%r10), %r11
    movq %r11, 8(%rax)
    leaq -392(%rbp), %rcx
    call compute_impulse
    movsd %xmm0, -256(%rbp)
    leaq -24(%rbp), %rax
    movsd 0(%rax), %xmm0
    movsd %xmm0, -264(%rbp)
    movsd -256(%rbp), %xmm0
    movsd -264(%rbp), %xmm1
    divsd %xmm1, %xmm0
    movsd %xmm0, -272(%rbp)
    movsd -272(%rbp), %xmm0
    movsd %xmm0, -56(%rbp)
    leaq -24(%rbp), %rax
    movsd 8(%rax), %xmm0
    movsd %xmm0, -280(%rbp)
    leaq -24(%rbp), %rax
    movsd -280(%rbp), %xmm0
    movsd %xmm0, 8(%rax)
    movsd -256(%rbp), %xmm0
    call unilang_print_float
    movsd -272(%rbp), %xmm0
    call unilang_print_float
    movq $0, %rax
    # ... (20-iteration orbital loop and epilogue omitted for brevity) ...
.section .rodata
.align 8
.LC_f0:
    .quad 0x4075200000000000    # 338
.align 8
.LC_f1:
    .quad 0x41024f8000000000    # 150000
.align 8
.LC_f2:
    .quad 0x0000000000000000    # 0
.align 8
.LC_f3:
    .quad 0x40587718944b7c00    # 97.8608752
.align 8
.LC_f4:
    .quad 0x4024000000000000    # 10
```

**Native Binary Execution Outputs (`gcc out.s compiler/runtime/runtime.c -O0 -lm`):**

```text
# mars_orbiter_fixed.uni
[PRINT] 978.608752
[PRINT] 2.895292
[POINT] [0, 149997.1047, 2.895292166]
[POINT] [1, 149991.3141, 5.790584331]
[POINT] [2, 149982.6282, 8.685876497]
[POINT] [3, 149971.0471, 11.58116866]
... (13 telemetry points omitted) ...
[POINT] [17, 149504.905, 52.11525898]
[POINT] [18, 149449.8945, 55.01055115]
[POINT] [19, 149391.9886, 57.90584331]
[PRINT] 149391.988645

# drug_dosage.uni
[PRINT] 17.500000
[PRINT] true
[POINT] [0, 0, 500]
[POINT] [0.5, 17.5, 491.25]
[POINT] [1, 34.99999999, 482.5]
[POINT] [1.5, 52.49999999, 473.75]
... (19 telemetry points omitted) ...
[POINT] [11.5, 402.4999999, 298.75]
[POINT] [12, 419.9999999, 290]
[PRINT] 437.500000
[PRINT] 281.250000

# projectile_sim.uni
[POINT] [0, 30.48, 150]
[POINT] [0.5, 83.51300859, 146.572683]
[POINT] [1, 134.0935172, 143.2313543]
[POINT] [1.5, 182.2215258, 139.9821715]
[POINT] [2, 227.8970344, 136.8316991]
... (38 telemetry points omitted) ...
[POINT] [21.5, 96.29186933, 149.1419096]
[POINT] [22, 43.86737792, 152.630065]
[PRINT] 630.678689
[PRINT] 2386.485386
```

---

## 9. Interface of Compiler Construction (Workbench UI)

Screenshots captured live from `http://localhost:3001`:
- ![Mars Orbiter Fixed](screenshots/ui_mars_orbiter_opt.png)
- ![Mars Orbiter 1999 Bug](screenshots/ui_mars_orbiter_bug.png)
- ![Clinical IV Dosage](screenshots/ui_drug_dosage_sem.png)
- ![Rocket Trajectory x86-64 ASM](screenshots/ui_projectile_asm.png)
