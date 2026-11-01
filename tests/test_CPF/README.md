# RISC-V Constant Propagation and Folding (CPF): Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Constant propagation and folding over extended basic blocks (`Constant_Prop_Flod`)  
**Files analysed:** `Assembly_CPF.s` (input), `test_CPF.cpp` (test driver), `Output.txt` (output)  
**Not available to me:** `Constant_Prop_Flod.h/.cpp` and the other project sources. I did not rebuild or run the project. What I say about how the pass works comes from the test driver's reference implementation, which is written to mirror it (see Section 9).

---

## Executive Summary

Constant propagation follows the values that are known for certain through the program. When an instruction's result can be worked out at compile time, the instruction is replaced by a plain `li rd, value`. Values flow down an **extended basic block (EBB)**, which is a leader block plus every block below it that has exactly one predecessor, and they are forgotten at every leader.

The test program has **44 instructions in 8 basic blocks**, which form **3 EBBs**. The pass rewrote **19** instructions into `li`. The instruction count stays 44, because each rewrite replaces an instruction in place. Of the 27 instructions that compute a register value (everything except `li`, branches, jumps, calls, returns and `ecall`), 19 were folded, 5 were correctly left alone, and 3 could have been folded but were not (`mv a4, t0`, `add a5, a4, t1` and `mul s5, t2, t0`). The test reports these three as warnings, not errors, because the pass is not meant to evaluate `mv`, `mul`, `neg` or `not`.

The output was verified three ways. First, the 19 rewrites are exactly the table in the footer of `Assembly_CPF.s`. Second, I wrote my own constant propagation in Python without using any project code. It rebuilt the same 3 EBBs, made the same 19 rewrites with the same values, and found the same 3 missed folds. Third, I ran the original and the rewritten code from random starting registers along every path through every EBB (8 paths, 200 random starts each): the final registers were identical every time. **The output is correct.**

The test is strong: it computes the expected result with its own reference, compares every instruction, checks that nothing but plain computations was touched, executes the paths before and after, and checks that a second run changes nothing. The one thing to act on is a conflict between the warnings and the test itself. If the pass is improved to fold `mv` and `mul`, the test as written will fail, because it lists `mv` and `mul` as instructions that must never be rewritten (Sections 9 and 10).

---

## 1. Purpose and Overview

Programs often compute values that are already known when the program is compiled. Replacing `add t2, t0, t1` by `li t2, 30` removes a dependency, and it lets later instructions be folded in turn. The key rule is **safety**: a value may only be used when it is the same on every way of reaching the instruction. That is why the pass forgets everything at a point where two paths meet, and forgets the caller-saved registers at a call.

![Figure 1: What the test does, from assembly file to the five groups of checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to the five groups of checks. Purple boxes are the test's own work; the yellow box is the code under test.*

---

## 2. The Test Input

`Assembly_CPF.s` is designed so that every comment says either what the value is, or why an instruction is deliberately **not** folded. Its header explains the EBB rule, and a table at the end lists the 19 expected rewrites.

**What it exercises (the folded cases):**

| Instruction | Folds to | What it tests |
| :--- | :---: | :--- |
| `add t2, t0, t1` | `li t2, 30` | Plain constant arithmetic; the start of a chain `t2` → `t3` → `t4` |
| `sub t5, t0, t1`, `srai t6, t5, 1` | `-10`, `-5` | Negative numbers; arithmetic shift keeps the sign |
| `lui a0, 0x80000`, `addiw a1, a0, -1` | `-2147483648`, `2147483647` | `lui` sign-extends bit 31; 32-bit wrap-around |
| `slt a2, t5, t0`, `sltu a3, t5, t0` | `1`, `0` | Signed and unsigned comparison of the same two values |
| `addi a7, a6, 1` | `-9223372036854775808` | 64-bit wrap-around |
| `sll s11, s9, s10` | `2` | Shift amount 65 is masked to 6 bits |
| `lui s2, 0x12345`, `addi s2, s2, 0x678` | `305418240`, `305419896` | Building a constant in two steps |
| `add s3, zero, zero` | `0` | `x0` is a known constant |
| `addi t2, t2, 1` (then arm) | `31` | The then-arm inherits the constants of `main` |
| `add t3, t2, t2` (else arm) | `198` | A value set in the arm itself |
| `addi s7, s7, 1` (`helper`) | `5` | Value flows **into** a called function that has one caller |
| `add s4, s7, s7` (return site) | `10` | ...and back out to the return site; `s7` survives the call |
| `add t1, t0, t0` (`.L_join`) | `2` | A fresh EBB builds its own constants |

**What it must leave alone (the "NOT FOLDED on purpose" cases):**

| Instruction | Why it must not change |
| :--- | :--- |
| `addi zero, t0, 5` | Writes `x0`, which is never written |
| `mv a4, t0` and `add a5, a4, t1` | `mv` is not evaluated by the pass, so `a4` becomes unknown |
| `mul s5, t2, t0` | `mul` is not evaluated by the pass |
| `add s6, t0, t1` (return site) | The call destroyed `t0` and `t1` |
| `add t4, t0, t1` (`.L_join`) | Two paths meet here, and the one through the call has lost `t0`/`t1` |
| `addi t2, t2, 2` (`.L_loop`) | The loop header: `t2` is 0 only on the first pass |
| `addi t3, t2, 5` (`.L_done`) | `t2` is unknown after the loop |

---

## 3. The Test Driver

`test_CPF.cpp` performs these steps:

1. Parse the file, build the blocks, the CFG and the EBBs. **Take a snapshot** of every block's instruction text, labels, successors and predecessors.
2. **Compute two expected results with the test's own reference implementation** before the pass runs. The *strict* reference follows the pass's rules (only `li`, `lui` and the ALU operations are evaluated). The *full* reference also evaluates `mv`, `neg`, `not` and `mul`.
3. Run `Constant_Prop_Flod().run(ebbs)` while capturing what it prints, and count the "[Constant Propagation] Instruction changed" lines.
4. Print the block and EBB summary and the list of changed instructions.
5. **Check 1, exact rewrite:** every instruction must equal what the strict reference predicts. Where the full reference folds more, print a warning (not an error). Also, the number of printed changes must equal the number of changed instructions, and each block must keep its instruction count.
6. **Check 2, shape:** the block list, labels, successors and predecessors are unchanged. Only plain computations may change, and only into an `li`. The test lists loads, stores, branches, jumps, `ret`, `call`, `ecall`, `mv` and `mul` as instructions that must never be rewritten.
7. **Check 3, meaning preserved:** for every block, take the chain from its EBB leader down to it, and run it before and after the pass from 3 pseudo-random register states. A call or `ecall` replaces the registers it destroys with a repeatable pseudo-random value, so both runs see the same unknowns. All registers must be equal at the end.
8. **Check 4, second run:** run the pass again; nothing may change from the first result.
9. **Check 5, default input only:** exactly the 19 expected rewrites, and 8 named instructions that must not change.
10. Print "All constant-propagation checks passed" with the warning count. Failures go to the error stream, and the exit code is 0 only when there are none.

---

## 4. Input to the Pass: Blocks, Edges and EBBs

The CFG has 8 blocks. `call helper` has an edge to `helper` but no fall-through edge, and the `ret` in `helper` returns to the return site (B2). I rebuilt the blocks and edges from the source; they agree with the EBB listing in `Output.txt`.

| Block | Label | Lines | Instr. | Successors | Predecessors |
| :---: | :--- | :---: | :---: | :--- | :--- |
| B0 | `main` | 15-37 | 23 | B1, B3 | none (entry) |
| B1 | (then arm) | 39-42 | 4 | B7 (call) | B0 |
| B2 | (return site) | 44-46 | 3 | B4 | B7 (ret) |
| B3 | `.L_else` | 49-51 | 3 | B4 | B0 |
| B4 | `.L_join` | 54-57 | 4 | B5 | B2, B3 |
| B5 | `.L_loop` | 59-60 | 2 | B5, B6 | B4, B5 |
| B6 | `.L_done` | 62-64 | 3 | none (exit `ecall`) | B5 |
| B7 | `helper` | 67-68 | 2 | B2 (ret) | B1 |

A block with exactly one predecessor continues its predecessor's EBB. Every other block starts a new one:

| EBB | Leader | Blocks | Why |
| :---: | :--- | :--- | :--- |
| 0 | B0 `main` | B0, B1, B2, B3, B7 | B1 and B3 have one predecessor each. `helper` (B7) has a single caller, and the return site B2 has a single predecessor, `helper` |
| 1 | B4 `.L_join` | B4 | Two predecessors (B2 and B3) |
| 2 | B5 `.L_loop` | B5, B6 | B5 has two predecessors (B4 and itself). B6 has one |

![Figure 2: The control-flow graph grouped into EBBs. Green rows were folded (old instruction struck through, new one in bold), orange rows were left although they compute a value, grey rows are `li`, branches, jumps, calls, returns and `ecall`.](images/fig3_cfg_ebb_folded.png)

*Figure 2: The control-flow graph grouped into EBBs. Green rows were folded (old instruction struck through, new one in bold), orange rows compute a value but were left, grey rows are `li` or control instructions. Dashed blue is the call, dotted purple the return.*

---

## 5. How the Pass Works

![Figure 3: The steps for one EBB, as the test's reference implements them.](images/fig2_cpf_algorithm.png)

*Figure 3: The steps for one EBB, as the test's reference implements them.*

**The table of known values.** At the leader of an EBB the table is empty. Each instruction is then handled in this order:

- **call, `jal`, `jalr`:** forget `ra`, `t0`-`t6` and `a0`-`a7`. The saved registers (`s0`-`s11`) are kept.
- **`ecall`:** forget `a0`, because a system call returns its result there.
- **No destination register** (stores, branches, jumps, `ret`, `nop`), or a write to `x0`: nothing changes. `x0` is always 0 and is never recorded as written.
- **Otherwise** the pass tries to compute the result from the table. If it can, the value is recorded and, unless the instruction is already an `li`, it is rewritten as `li rd, value`. If it cannot, the destination is forgotten.

**What can be computed.** `li`, `lui`, and 28 ALU mnemonics (add, sub, and, or, xor, shifts, set-less-than, and the 32-bit `w` versions), with `x0` always known as 0. The 32-bit versions wrap and sign-extend, and shift amounts are masked (6 bits, or 5 for the `w` versions).

**Between blocks.** When a block ends, its table is handed to each successor that is in the same EBB. A leader starts empty again, so nothing is carried over a join or a loop.

---

## 6. Expected Result (Hand Derivation)

**EBB 0** (B0, then B1, B7, B2 along the call, and B3 from B0):

| Step | Known after it | Result |
| :--- | :--- | :--- |
| `li t0, 10`, `li t1, 20` | t0 = 10, t1 = 20 | already `li` |
| `add t2, t0, t1` | t2 = 30 | `li t2, 30` |
| `addi t3, t2, -5` | t3 = 25 | `li t3, 25` |
| `slli t4, t3, 2` | t4 = 100 | `li t4, 100` |
| `sub t5, t0, t1` | t5 = -10 | `li t5, -10` |
| `srai t6, t5, 1` | t6 = -5 | `li t6, -5` |
| `lui a0, 0x80000` | a0 = -2147483648 | `li a0, -2147483648` |
| `addiw a1, a0, -1` | a1 = 2147483647 (wraps in 32 bits) | `li a1, 2147483647` |
| `slt a2, t5, t0`, `sltu a3, t5, t0` | a2 = 1, a3 = 0 | `li a2, 1`, `li a3, 0` |
| `li a6, 2^63-1`, `addi a7, a6, 1` | a7 = -2^63 (wraps in 64 bits) | `li a7, -9223372036854775808` |
| `li s9, 1`, `li s10, 65`, `sll s11, s9, s10` | s11 = 1 << (65 & 63) = 2 | `li s11, 2` |
| `lui s2, 0x12345`, `addi s2, s2, 0x678` | s2 = 305418240, then 305419896 | both rewritten |
| `add s3, zero, zero` | s3 = 0 | `li s3, 0` |
| `addi zero, t0, 5` | nothing (x0) | unchanged |
| `mv a4, t0` | a4 forgotten (`mv` not evaluated) | unchanged |
| `add a5, a4, t1` | a5 forgotten (a4 unknown) | unchanged |
| `beq t2, zero, .L_else` | none | unchanged; the table goes to B1 and B3 |
| **B1:** `addi t2, t2, 1` | t2 = 31 | `li t2, 31` |
| `mul s5, t2, t0` | s5 forgotten | unchanged |
| `li s7, 4`, `call helper` | t- and a-registers forgotten, s7 = 4 stays | the table goes to B7 |
| **B7:** `addi s7, s7, 1` | s7 = 5 | `li s7, 5`; `ret` passes the table to B2 |
| **B2:** `add s4, s7, s7` | s4 = 10 | `li s4, 10` |
| `add s6, t0, t1` | t0 and t1 are gone | unchanged |
| **B3** (from B0, so t2 = 30): `li t2, 99`, `add t3, t2, t2` | t3 = 198 | `li t3, 198` |

**EBB 1** (B4, empty table): `add t4, t0, t1` is unknown, so it is unchanged. `li t0, 1` is recorded, then `add t1, t0, t0` becomes `li t1, 2`. `li t2, 0` is recorded but is lost at the next leader.

**EBB 2** (B5, B6): `addi t2, t2, 2` uses an unknown `t2`, so `t2` is forgotten. In B6, `addi t3, t2, 5` therefore stays. `li a7, 93` and `ecall` are not rewritten.

**Total: 14 (B0) + 1 (B1) + 1 (B2) + 1 (B3) + 1 (B4) + 1 (B7) = 19 rewrites.**

![Figure 4: How the known values flow in EBB 0. Blue boxes are the `li` starting points, green boxes are folded results.](images/fig4_value_flow.png)

*Figure 4: How the known values flow in EBB 0. Blue boxes are the `li` starting points, green boxes are folded results. The orange box is the call: the t- and a-registers are forgotten, `s7` survives and reaches `helper` and then the return site.*

---

## 7. Reading the Output

`Output.txt` has these parts:

1. **Header:** the input path, "Basic blocks: 8   EBBs: 3", and the three EBBs with their leaders and members.
2. **Changed instructions:** the 19 rewrites, listed block by block in program order, each as `old -> new`.
3. **Warnings:** three "could be folded" lines for instructions the full reference can fold but the pass does not.
4. **Counts and verdict:** "Execution paths compared before/after: 8", "Expected fold table checked for the default input.", and "All constant-propagation checks passed (3 warning(s))."

The "[Constant Propagation] Instruction changed" lines that the pass prints are captured by the test and only counted, so they are not in the output. The "passed" line is printed only when no check failed, and failures go to the error stream, so a captured `Output.txt` containing that line is a reliable sign of success.

---

## 8. Result Analysis

### 8.1 Instruction-by-instruction comparison

| Line | Block | Instruction | Fate | Reason |
| :---: | :---: | :--- | :---: | :--- |
| 15 | B0 | `li t0, 10` | kept (`li`) | Already a constant load |
| 16 | B0 | `li t1, 20` | kept (`li`) | Already a constant load |
| 17 | B0 | `add t2, t0, t1` | **folded** → `li t2, 30` | t0 = 10, t1 = 20 |
| 18 | B0 | `addi t3, t2, -5` | **folded** → `li t3, 25` | t2 = 30 |
| 19 | B0 | `slli t4, t3, 2` | **folded** → `li t4, 100` | t3 = 25 |
| 20 | B0 | `sub t5, t0, t1` | **folded** → `li t5, -10` | t0 - t1 |
| 21 | B0 | `srai t6, t5, 1` | **folded** → `li t6, -5` | Arithmetic shift keeps the sign |
| 22 | B0 | `lui a0, 0x80000` | **folded** → `li a0, -2147483648` | `lui` sign-extends bit 31 |
| 23 | B0 | `addiw a1, a0, -1` | **folded** → `li a1, 2147483647` | 32-bit wrap-around |
| 24 | B0 | `slt a2, t5, t0` | **folded** → `li a2, 1` | Signed: -10 < 10 |
| 25 | B0 | `sltu a3, t5, t0` | **folded** → `li a3, 0` | Unsigned: -10 is huge |
| 26 | B0 | `li a6, 9223372036854775807` | kept (`li`) | Already a constant load |
| 27 | B0 | `addi a7, a6, 1` | **folded** → `li a7, -9223372036854775808` | 64-bit wrap-around |
| 28 | B0 | `li s9, 1` | kept (`li`) | Already a constant load |
| 29 | B0 | `li s10, 65` | kept (`li`) | Already a constant load |
| 30 | B0 | `sll s11, s9, s10` | **folded** → `li s11, 2` | Shift amount 65 is masked to 1 |
| 31 | B0 | `lui s2, 0x12345` | **folded** → `li s2, 305418240` | Upper 20 bits |
| 32 | B0 | `addi s2, s2, 0x678` | **folded** → `li s2, 305419896` | Builds on the `lui` above |
| 33 | B0 | `add s3, zero, zero` | **folded** → `li s3, 0` | `x0` is a known 0 |
| 34 | B0 | `addi zero, t0, 5` | **left** | Writes `x0`: must be left alone |
| 35 | B0 | `mv a4, t0` | **left** | `mv` is not evaluated (value would be 10) |
| 36 | B0 | `add a5, a4, t1` | **left** | `a4` is unknown because the `mv` was not evaluated (value would be 30) |
| 37 | B0 | `beq t2, zero, .L_else` | kept | Branch |
| 39 | B1 | `addi t2, t2, 1` | **folded** → `li t2, 31` | Then-arm inherits main's constants (t2 = 30) |
| 40 | B1 | `mul s5, t2, t0` | **left** | `mul` is not evaluated (value would be 310) |
| 41 | B1 | `li s7, 4` | kept (`li`) | Already a constant load |
| 42 | B1 | `call helper` | kept | Call: forgets caller-saved registers |
| 44 | B2 | `add s4, s7, s7` | **folded** → `li s4, 10` | Helper is entered only from this call, so s7 = 5 |
| 45 | B2 | `add s6, t0, t1` | **left** | The call destroyed t0 and t1 |
| 46 | B2 | `j .L_join` | kept | Jump |
| 49 | B3 | `li t2, 99` | kept (`li`) | Already a constant load |
| 50 | B3 | `add t3, t2, t2` | **folded** → `li t3, 198` | t2 = 99 |
| 51 | B3 | `j .L_join` | kept | Jump |
| 54 | B4 | `add t4, t0, t1` | **left** | New EBB: nothing is known, constants of main must not leak in |
| 55 | B4 | `li t0, 1` | kept (`li`) | Already a constant load |
| 56 | B4 | `add t1, t0, t0` | **folded** → `li t1, 2` | t0 = 1 |
| 57 | B4 | `li t2, 0` | kept (`li`) | Already a constant load |
| 59 | B5 | `addi t2, t2, 2` | **left** | Loop header: t2 is 0 only on the first iteration |
| 60 | B5 | `blt t2, t0, .L_loop` | kept | Branch |
| 62 | B6 | `addi t3, t2, 5` | **left** | t2 is unknown after the loop |
| 63 | B6 | `li a7, 93` | kept (`li`) | Already a constant load |
| 64 | B6 | `ecall` | kept | System call |
| 67 | B7 | `addi s7, s7, 1` | **folded** → `li s7, 5` | s7 = 4 enters from the single caller |
| 68 | B7 | `ret` | kept | Return |

All 44 fates match the expected table in the source file and my independent calculation.

### 8.2 What changed and what did not

![Figure 5: Instructions per block by fate, and what happened to the 27 register computations.](images/fig5_counts.png)

*Figure 5: Instructions per block by fate (left), and what happened to the 27 register computations (right).*

| Quantity | Before | After |
| :--- | :---: | :---: |
| Basic blocks | 8 | 8 |
| EBBs | 3 | 3 |
| Instructions | 44 | 44 |
| `li` instructions | 10 | 29 |
| Branches, jumps, calls, returns, `ecall` | 7 | 7 |
| Other register computations | 27 | 8 |

The number of `li` goes from 10 to 29. Of the 27 computations, 19 were folded (70%). Another 5 were correct non-folds, and 3 were missed folds. If the pass also evaluated `mv`, `neg`, `not` and `mul`, 22 of 27 (81%) would fold.

### 8.3 Interesting cases handled correctly

- **A chain in one pass.** `t2` → `t3` → `t4` is folded in a single walk, because each result is recorded before the next instruction is read.
- **Wrap-around and sign.** `addiw` wraps at 32 bits and sign-extends, `addi` wraps at 64 bits, and `sll` masks 65 to 1. `srai` keeps the sign and `slt` and `sltu` give different answers (1 and 0) on the same inputs.
- **A value that crosses a call.** `s7 = 4` is set in B1, survives `call helper`, becomes 5 inside `helper`, and reaches the return site, where `add s4, s7, s7` folds to 10. The pass follows the real path into the function and back rather than assuming anything about the callee.
- **A call that destroys values.** In the same EBB, `add s6, t0, t1` is left alone because the call forgot `t0` and `t1`.
- **A join that must not leak.** `add t4, t0, t1` in B4 looks foldable from the else arm (10 + 20), but the path through the call has lost both registers, so folding it would be wrong. The pass starts B4 empty and leaves it.
- **A loop.** `addi t2, t2, 2` is left alone although `t2` is 0 on entry, since it is not 0 on later passes. `addi t3, t2, 5` after the loop is also left.
- **The zero register.** `add s3, zero, zero` folds, while `addi zero, t0, 5` is left untouched.
- **Nothing added or lost.** Blocks, labels and edges are unchanged, the instruction counts per block are unchanged, and a second run changes nothing.

![Figure 6: Why the 8 register computations were left, and whether that was right.](images/fig6_not_folded.png)

*Figure 6: Why the 8 register computations were left, and whether that was right. Five are correct. Three are missed folds that the pass does not attempt.*

---

## 9. What This Test Does and Does Not Prove

**What it proves:** the pass rewrites exactly the instructions whose value is known, with the right value; it never rewrites a load, store, branch, jump, call, return or `ecall`; it never turns anything into something other than an `li`; blocks, labels and edges stay the same; the rewritten paths compute the same registers as the originals; and a second run is a no-op. The expected list is checked against the test's own reference, the file footer, my independent Python recomputation, and my own execution of all 8 paths from 200 random starts each (zero differences).

**Limits:**

1. **The warnings conflict with the test's own rules.** The test lists `mv` and `mul` as instructions that must never be rewritten, it compares against the strict reference, it expects exactly 19 rewrites, and it requires `mv a4, t0`, `add a5, a4, t1` and `mul s5, t2, t0` to stay unchanged. If the pass is improved to evaluate `mv`, `mul`, `neg` and `not` (22 rewrites instead of 19), all of these checks fail at once. Until the test is updated, the warnings cannot be acted on.
2. **Most of the arithmetic is never tried.** The pass supports 28 ALU mnemonics. The input uses 9 of them (`add`, `addi`, `sub`, `sll`, `slli`, `srai`, `slt`, `sltu`, `addiw`) plus `lui`. These are never exercised: `and`, `andi`, `or`, `ori`, `xor`, `xori`, `srl`, `srli`, `sra`, `slti`, `sltiu`, `addw`, `subw`, `sllw`, `slliw`, `srlw`, `srliw`, `sraw`, `sraiw`. The 32-bit shifts and the unsigned shifts of negative values are the most error-prone, and none appears.
3. **The reference and the pass share a design.** The reference follows the same rules (the same list of caller-saved registers, `ecall` forgets `a0`, `x0` is never written), and it uses the project's register-name helper, call detection, and the CFG and EBB structure. A mistake in a shared piece would affect both sides. The execution-path check is the independent guard, but it uses the reference's own evaluator and the same model of a call. I reduced this risk by rebuilding the EBBs and the folds in separate code (identical result), but my model makes the same assumptions about calls.
4. **No memory instructions.** The input has no load and no store. A load's destination must be forgotten (its value is unknown), but this is never exercised, and the path check does not model memory at all.
5. **Control flow variety is narrow.** Not covered: `jal` and `jalr`, `tail`, a call to an external function, a helper with two callers (which would make `helper` a leader and break the chain through the call), a value set before a loop and never changed inside it, and a block with several constants arriving from different paths.
6. **EBB scope is a design limit.** Everything is forgotten at a leader, so in B5 the loop bound `t0 = 1` (set in B4 and never changed) is not known inside the loop. This is a missed optimisation by design, not an error, but it is not mentioned anywhere in the test.
7. **Warnings do not fail the test.** Three warnings and a passing exit code is the intended state today. Nothing makes the test fail if the number of missed folds grows.
8. **The written program is never produced.** Unlike the dead-code test, this test does not write the assembly and read it back. Because the comparison strips comments, it would also not notice if a comment or the indentation were lost in a rewrite. I could not inspect this, as I did not have the pass.
9. **The pass's printed text is part of the test.** The test counts lines containing "[Constant Propagation] Instruction changed", so changing that message makes the test fail. The changed lines themselves are not in the output.
10. **The banner is printed even on failure.** "CONSTANT PROPAGATION / FOLDING TEST COMPLETED" appears whatever the result. The reliable success signs are the "All constant-propagation checks passed" line and exit code 0.
11. **Large literals.** The test parses numbers with a signed 64-bit reader. A literal outside that range (for example `0xFFFFFFFFFFFFFFFF`) is treated as unknown by the reference; what the pass does with it is not tested.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Decide whether the pass should evaluate `mv`, `neg`, `not` and `mul`.** It is cheap, and it would fold three more instructions here (including a chain, since `add a5` fails only because of the `mv`). If yes, update the test at the same time: take `mv` and `mul` off the must-never-change list, use the full reference as the expected result, expect 22 rewrites, and drop the three "must stay" entries. If no, state that in the test and the file header so the warnings stop looking like open problems.
2. **Cover the untried arithmetic.** Add one instruction for each mnemonic that is never used, with values that expose sign and width mistakes: a logical right shift of a negative number, a 32-bit shift of a value with bit 31 set, `subw` that overflows, `sltiu` with a negative immediate, `andi` with a sign-extended immediate, and `neg` and `not`.
3. **Add control-flow cases:** a helper with two callers, a call to an unknown external function, `jal` and `jalr`, a value set before a loop that the loop never changes (and state whether it is expected to fold), and a join where both paths agree on a value.
4. **Add memory cases:** a load into a register that held a known value (it must be forgotten), and a store that must be left alone.
5. **Let warnings be strict on request,** for example with a flag, so a team can fail the build when the number of missed folds changes.
6. **Fix the banner.** Print a failure banner instead of "COMPLETED" when any check fails.
7. **Write the program out and read it back,** as the dead-code test does, and compare the text including comments and indentation.
8. **Stop depending on the pass's message text.** Let the pass report the number of rewrites, so the test does not have to count printed lines.
9. **Run it together with dead-code elimination.** After folding, some `li` instructions that fed the folded ones may no longer be read. A combined test would show the two passes working as a pair.

---

## 11. Conclusion

The constant propagation and folding pass behaves correctly on the test program. It rewrites exactly the 19 instructions whose values are known, with the right values, including 32-bit and 64-bit wrap-around, masked shifts, signed and unsigned comparisons, and a value that travels through a call into `helper` and back. It leaves alone everything it must: the write to `x0`, the instructions that depend on a call, a join or a loop, and every branch, jump, call, return and system call. Blocks, labels and edges are untouched, a second run changes nothing, and the rewritten paths compute the same registers as the originals. The output matches the expected table, an independent recomputation, and an execution check on every path. The one thing to act on is that the test and the warnings disagree: the three missed folds cannot be fixed without first changing the test's must-never-rewrite rule. Widening the arithmetic and control-flow coverage would make this a dependable regression test for the passes that follow.
