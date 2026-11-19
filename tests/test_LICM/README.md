# RISC-V Loop-Invariant Code Motion (LICM): Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Loop-invariant code motion (`Loop_Invariant_Motion`)  
**Files analysed:** `Assembly_LICM.s` (input), `test_LICM.cpp` (test driver), `Result.txt` (output), `Loop_Invariant_Motion.h/.cpp`, `Natural_Loopdetection.h/.cpp`, `LivenessAnalysis.h/.cpp`, `AssemblyWriter.h/.cpp`

---

## Executive Summary

A loop often recomputes the same value on every iteration: `7 * 3` is always 21, no matter how many times the loop runs. Loop-invariant code motion (LICM) moves such an instruction out of the loop, into a **preheader** block that runs once before the loop, so the work is done once instead of once per iteration.

The test program has **176 instructions in 62 basic blocks** and **14 loop cases** (`L1` to `L14`). With the default options the pass moved **12 instructions** out of loops and created **2 new preheader blocks**, giving 177 instructions in 64 blocks (the extra instruction is one `j` in a preheader placed at the end of the program). With `hoistLoads = true` it moved one more instruction, a load, so 13 in total.

Unlike the analysis tests, this test **runs the program**. A small RISC-V interpreter executes the original and the optimized program with two inputs (`a3 = 0` and `a3 = 1`) and compares every memory word and the return registers. They are identical in every run, and the optimized program executes fewer instructions: **464 → 418** for `a3 = 0` and **464 → 419** for `a3 = 1` (415 and 416 with `hoistLoads`).

The output was verified in four ways. First, every instruction line in `Assembly_LICM.s` carries a tag (`[HOIST:header]`, `[STAY]`, `[LOADHOIST:header]`) and the pass agrees with all of them, including *which* loop the instruction moved into. Second, I worked out the expected run-time saving by hand from the hoist list (Section 8.2): it gives exactly 46 and 45 fewer instructions, matching the output. Third, the test checks the structure of the result: no empty block, no dangling jump target, every loop entered through exactly one block, and the written file has 177 instructions. Fourth, I re-ran your test with `hoistLoads` and the extra counts (415 and 416) match my arithmetic. **The output is correct.**

The test is strong because it does not only compare against a list: it executes the program, so a hoist that is "allowed" by the tags but changes the result would still be caught. Three cases are built to catch exactly that: a loop that runs zero times (L2), a value used after the loop (L3), and an invariant inside an `if` (L12).

---

## 1. Purpose and Overview

Moving code out of a loop is only safe when the result is the same. Five conditions must hold for an instruction (Section 5), and the hardest one is the last: running the instruction **before** the loop must not change anything, even if the loop would have run zero times, or would have skipped that instruction on some iterations.

![Figure 1: What the test does, from assembly file to the six groups of checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to the six groups of checks. Purple boxes are the test's own work; the yellow box is the code under test.*

---

## 2. The Test Input

`Assembly_LICM.s` is a complete program that starts at `main` and ends with the exit `ecall`. Every case starts with its own `pro` block that sets `t0` (the counter) and `t3` (the accumulator), so the registers that hoisted code writes (`t2`, `t4`, `t5`, `a4`) are always dead after a loop. `a1 = 7` and `a2 = 3` are constants, `t1 = 4` and `t6 = 3` are loop bounds, and `a3` is the input (0 or 1) that chooses the path in L13 and L14.

Tags on instruction lines:

| Tag | Meaning |
| :--- | :--- |
| `[HOIST:<header>]` | Must leave its loop and end up in the block that flows into the loop whose header is `<header>` |
| `[STAY]` | Must not move |
| `[LOADHOIST:<header>]` | A load: stays by default, moves when the pass runs with `hoistLoads = true` |
| (no tag) | Must not move either |
| `# EXPECT_NEW_PREHEADER <header>` | This loop needs a new preheader block |

The 14 cases:

| Case | Loop shape | What it tests | Result |
| :---: | :--- | :--- | :--- |
| L1 | `while` loop | `mul`, `li` and `add t5,zero,a1` are invariant (the zero register is not a loop-defined source) | 3 hoisted |
| L2 | `while` loop that runs **zero** times | `mul t2` would change `t2`, which is read after the loop | stays |
| L3 | `do-while` | The header block is also the body; the value is used after the loop, but the body runs at least once | 1 hoisted |
| L4 | `while` loop | `addi t2,t2,3` reads its own previous value; `add t4,t0,a1` reads the counter | both stay |
| L5 | `while` loop | A chain: `mul`, then `addi` on its result, then `slli` on that | 3 hoisted |
| L6 | `while` loop | `t2` is written twice in the loop | both stay |
| L7 | `while` loop | `t2` is read before it is overwritten, so its old value is needed | stays |
| L8 | loop with a `call` | A call drags the callee into the loop, so the loop is skipped | stays |
| L9 | `do-while`, no stores | A load of an unchanging address | stays (moves with `hoistLoads`) |
| L10 | `do-while` with a store | The same load, but a store in the loop might change the memory | stays |
| L11 | nested loops | `mul t4` is invariant in both loops; `add t5,t0,a1` only in the inner one; `li t2,0` is the inner counter | 2 hoisted |
| L12 | `while` with an `if` | `mul t4` runs only on some iterations, but `t4` is dead afterwards | 1 hoisted |
| L13 | two entries into the loop | A new preheader is needed and both jumps must be redirected | 1 hoisted |
| L14 | loop tested at the bottom, two entries | The block before the header is inside the loop | 1 hoisted |

---

## 3. The Test Driver

`test_LICM.cpp` performs these steps:

1. Read the tags from the comments of `Assembly_LICM.s` (by line number).
2. For each of two runs (default options, and `hoistLoads = true`): parse the file, build the blocks and the CFG, **take a snapshot** of every instruction's block, and **linearize the program** into text for the interpreter.
3. Run `Loop_Invariant_Motion(cfg, options).run()` while capturing what it prints.
4. Compare with the snapshot: which instructions changed block, and which blocks they now share an edge with.
5. Re-run natural-loop detection on the result to find, for every loop, the blocks that enter it from outside.
6. **Execute** the original and the optimized program with `a3 = 0` and `a3 = 1`.
7. **Check every tagged line:** `[HOIST]` must have moved, into a block that flows only into the named header; `[STAY]`, untagged lines and (by default) `[LOADHOIST]` must not move; nothing else may move; the number of moved instructions equals the number of `[HOIST]` tags.
8. **Check `hoistLoads = true`:** the `[LOADHOIST]` loads move too, into the right block, and nothing else changes.
9. **Check the log:** the number of "Instruction hoisted" blocks equals the number `run()` returned, and the printed line numbers are exactly the lines that moved.
10. **Check the preheaders:** the number of new blocks equals the number of `EXPECT_NEW_PREHEADER` tags; every loop that received code is entered from exactly one outside block; for the tagged loops that block is a new `.L_preheader_*`.
11. **Check the structure:** no block is empty, every leader is its block's first instruction, a jump is last in its block, no jump target is missing, every instruction appears once, and none was lost (only a redirected jump may be replaced).
12. **Write the program** with `AssemblyWriter`, read it back and require the same instruction count (177).
13. **Check behaviour:** memory and the return registers are identical before and after for both inputs, the optimized program executes fewer instructions, and `hoistLoads` saves yet more.

---

## 4. Input to the Pass: Blocks, Loops and Liveness

The CFG has 62 blocks. Most of them are the four-to-six blocks of each case (`pro`, `head`, `body`, `exit`, ...). Natural-loop detection finds one loop per case, plus the inner loop of L11, and the callee `l08_func` is part of L8's loop through the call edge.

| Case | Loop header | Loop body | Entered from |
| :---: | :--- | :--- | :--- |
| L1 | `l01_head` | `l01_head`, `l01_body` | `l01_pro` |
| L2 | `l02_head` | `l02_head`, `l02_body` | `l02_pro` |
| L3 | `l03_loop` | `l03_loop` | `l03_pro` |
| L4 | `l04_head` | `l04_head`, `l04_body` | `l04_pro` |
| L5 | `l05_head` | `l05_head`, `l05_body` | `l05_pro` |
| L6 | `l06_head` | `l06_head`, `l06_body` | `l06_pro` |
| L7 | `l07_head` | `l07_head`, `l07_body` | `l07_pro` |
| L8 | `l08_head` | `l08_head`, `l08_body`, `l08_after` and the callee | `l08_pro` |
| L9 | `l09_loop` | `l09_loop` | `l09_pro` |
| L10 | `l10_loop` | `l10_loop` | `l10_pro` |
| L11 | `l11_outer` | `l11_outer`, `l11_init`, `l11_inner`, `l11_olatch` | `l11_pro` |
| L11 (inner) | `l11_inner` | `l11_inner` | `l11_init` |
| L12 | `l12_head` | `l12_head`, `l12_chk`, `l12_then`, `l12_skip` | `l12_pro` |
| L13 | `l13_loop` | `l13_loop` | **`l13_pro` and `l13_alt`** (two entries) |
| L14 | `l14_cond` | `l14_body`, `l14_cond` | **`l14_pro` and `l14_alt`** (two entries) |

---

## 5. How the Pass Works

![Figure 2: The steps of Loop_Invariant_Motion::run().](images/fig2_licm_algorithm.png)

*Figure 2: The steps of `Loop_Invariant_Motion::run()`.*

**Order.** The pass handles one loop at a time, **smallest first**, and after every change it rebuilds the CFG, the dominators, the loops and the liveness. That is why an instruction can move out of two loops: it is first hoisted out of the inner loop into the inner preheader (which lies inside the outer loop), and then out of the outer loop (L11).

**The five conditions.** An instruction is hoisted when all of these are true:

| # | Condition | Why |
| :---: | :--- | :--- |
| 1 | It is a pure operation (arithmetic, logic, shifts, `li`, `mv`, `la`, `mul`/`div`, ...). Loads only with `hoistLoads`, and never in a loop that contains a store | Stores, calls and system instructions have effects; a load can fault or read memory that changes |
| 2 | Every register it reads is not written in the loop, or is written only by an instruction that is itself being hoisted | Otherwise its value changes between iterations |
| 3 | It is the **only** instruction in the loop that writes its destination register | With two writers, moving one changes which value the other sees |
| 4 | Its destination is **not live at the loop header** | Otherwise something in the loop reads the old value of the register |
| 5 | Its block **dominates every loop exit**, or its destination is **dead on every exit edge** | Running it once before the loop must be harmless even if the loop runs zero times or skips the instruction on some iterations |

**Skipped loops.** A loop is left alone if it contains a call, an indirect jump whose targets are unknown, a header whose address is taken with `la`, or no entry from outside (the loop starts the program).

**The preheader.** Where the hoisted code goes depends on how the loop is entered (Figure 3):

- **A.** One outside entry that only leads to the header: that block is reused, and the code is placed before its final jump (L1, L3, L5, L11, L12).
- **B.** Several entries: a new `.L_preheader_<id>` block is inserted right before the header, and every entry jump is redirected to it (L13).
- **C.** The block just before the header belongs to the loop and falls into it, so a block cannot be inserted in between. The new block is placed at the **end of the program** and ends in `j <header>` (L14). This is only done if the program's last block cannot fall through.

![Figure 3: The three ways the pass provides a preheader.](images/fig3_preheaders.png)

*Figure 3: The three ways the pass provides a preheader: (A) reuse the existing block, (B) a new block inserted before the header with every entry redirected, (C) a new block at the end of the program that jumps to the header.*

---

## 6. Expected Result (Hand Derivation)

Applying the five conditions to every instruction:

| Case | Instruction | Verdict | Reason |
| :---: | :--- | :---: | :--- |
| L1 | `mul t2,a1,a2` | **hoist** | `a1`, `a2` not written in the loop; the only writer of `t2`; `t2` is dead after the loop |
| L1 | `li t4,100` | **hoist** | A constant; the only writer of `t4` |
| L1 | `add t5,zero,a1` | **hoist** | `zero` never changes, `a1` is outside |
| L2 | `mul t2,a1,a2` | stays | The loop runs zero times (`t0 = 4 ≥ t1`), the body does not dominate the exit, and `t2` (99) is read after the loop: running it early would store 21 instead of 99 |
| L3 | `mul t2,a1,a2` | **hoist** | In a `do-while` the body dominates the exit, so running it once early is the same as the first iteration |
| L4 | `addi t2,t2,3` | stays | Reads its own previous value (condition 2) |
| L4 | `add t4,t0,a1` | stays | `t0` changes every iteration (condition 2) |
| L5 | `mul`, `addi`, `slli` | **hoist ×3** | Each reads only outside registers or the result of one already chosen |
| L6 | both `li t2,...` | stay | `t2` has two writers (condition 3) |
| L7 | `li t2,9` | stays | `add t3,t3,t2` before it reads the old `t2`, so `t2` is live at the header (condition 4) |
| L8 | `mul t2,a1,a2` | stays | The loop contains a `call` and is skipped |
| L9 | `lw t2,40(sp)` | stays by default | A load; with `hoistLoads` it moves, because the loop has no store and the body dominates the exit |
| L10 | `lw t2,40(sp)` | stays | A store in the loop may change that memory |
| L11 | `mul t4,a1,a2` | **hoist, out of both loops** | Invariant in the inner loop, then in the outer loop |
| L11 | `add t5,t0,a1` | **hoist, out of the inner loop only** | `t0` is written in the outer loop |
| L11 | `li t2,0` | stays | `t2` is also the inner counter (two writers) |
| L12 | `mul t4,a1,a2` in the `if` | **hoist** | The body does not dominate the exit, but `t4` is dead on every exit edge |
| L13 | `mul t2,a1,a2` | **hoist** | Needs a new preheader (two entries) |
| L14 | `mul t2,a1,a2` | **hoist** | Needs a preheader at the end (the block before the header is in the loop) |

Total: 3 + 1 + 3 + 2 + 1 + 1 + 1 = **12 hoisted**, plus the load of L9 only with `hoistLoads`.

![Figure 4: The 12 hoisted instructions, by case.](images/fig4_hoisted.png)

*Figure 4: The 12 hoisted instructions, by case (and the one load that moves only with `hoistLoads`).*

---

## 7. Reading the Output

`Result.txt` is short:

1. **Header:** the input path and "Basic blocks: 62 -> 64   new preheaders: 2".
2. **Hoisted instructions:** the 12, each with the block it came from and the block it went to, then the load marked "(only with hoistLoads)".
3. **Counts:** "Instructions: 176 -> 177", "Instructions in the written file: 177", and the executed-instruction counts for both inputs.
4. **Verdict:** "Expected hoist list checked for the default input (12 hoists, 1 load only with hoistLoads, 2 new preheaders)" and "All loop-invariant-code-motion checks passed."

Two lines deserve a closer look:

- `mul t4, a1, a2   l11_inner -> l11_pro` and `add t5, t0, a1   l11_inner -> l11_init`. The arrow shows the block it started in and the block it **ended** in. The `mul` went all the way out to the outer loop's preheader, the `add` stopped at the inner loop's preheader.
- `mul t2, a1, a2   l13_loop -> .L_preheader_53` and `... l14_body -> .L_preheader_58`. The numbers come from the header's block id, so they change if blocks are added before them.

---

## 8. Result Analysis

### 8.1 Instruction-by-instruction comparison

| Line | Instruction | Moved from | Moved to | Case |
| :---: | :--- | :--- | :--- | :---: |
| 46 | `mul t2, a1, a2` | `l01_body` | `l01_pro` | L1 |
| 47 | `li t4, 100` | `l01_body` | `l01_pro` | L1 |
| 48 | `add t5, zero, a1` | `l01_body` | `l01_pro` | L1 |
| 84 | `mul t2, a1, a2` | `l03_loop` | `l03_pro` | L3 |
| 120 | `mul t2, a1, a2` | `l05_body` | `l05_pro` | L5 |
| 121 | `addi t4, t2, 5` | `l05_body` | `l05_pro` | L5 |
| 122 | `slli t5, t4, 1` | `l05_body` | `l05_pro` | L5 |
| 224 | `mul t4, a1, a2` | `l11_inner` | `l11_pro` | L11 |
| 225 | `add t5, t0, a1` | `l11_inner` | `l11_init` | L11 |
| 249 | `mul t4, a1, a2` | `l12_then` | `l12_pro` | L12 |
| 269 | `mul t2, a1, a2` | `l13_loop` | `.L_preheader_53` (new) | L13 |
| 290 | `mul t2, a1, a2` | `l14_body` | `.L_preheader_58` (new, at the end) | L14 |
| 189 | `lw t2, 40(sp)` | `l09_loop` | `l09_pro` | L9, only with `hoistLoads` |

All 12 match the `[HOIST]` tags, and every `[STAY]` line stayed.

### 8.2 What changed, and the saving at run time

![Figure 5: Blocks before and after, and instructions executed before and after.](images/fig5_counts.png)

*Figure 5: Left, basic blocks (62 to 64). Right, instructions executed by the interpreter, for both inputs, original against the default options and against `hoistLoads`.*

The saving can be derived by hand. A loop that runs `n` times executes a hoisted instruction `n` times before the pass and once after, so each hoisted instruction saves `n - 1` executions. (The loop bound `t1 = 4` gives 4 iterations; `t6 = 3` gives the inner loop of L11 3 iterations.)

| Case | Hoisted | Iterations | Executions saved |
| :---: | :---: | :---: | :---: |
| L1 | 3 | 4 | 3 × 3 = 9 |
| L3 | 1 | 4 | 3 |
| L5 | 3 | 4 | 3 × 3 = 9 |
| L11 | `mul t4` | 4 outer × 3 inner = 12 → 1 | 11 |
| L11 | `add t5` | 3 per outer iteration → 1 | 2 × 4 = 8 |
| L12 | 1 | runs only for odd `t0` (2 of 4) → 1 | 1 |
| L13 | 1 | 4 | 3 |
| L14, `a3 = 0` | 1 | 4 (saves 3), minus the extra `j` in the new block | 3 − 1 = 2 |
| L14, `a3 = 1` | 1 | 3 (saves 2), minus the extra `j` | 2 − 1 = 1 |
| **Total, `a3 = 0`** | | | 9 + 3 + 9 + 11 + 8 + 1 + 3 + 2 = **46** (464 → 418) |
| **Total, `a3 = 1`** | | | 9 + 3 + 9 + 11 + 8 + 1 + 3 + 1 = **45** (464 → 419) |

Both totals match `Result.txt`. With `hoistLoads`, L9's load (4 iterations → 1) saves 3 more: 415 and 416, which is what the test measured when I ran it. The cost of the appended preheader in L14 (one extra executed `j` per run) explains why the two inputs do not save the same amount, and why the static instruction count rose from 176 to 177.

| Quantity | Before | After |
| :--- | :---: | :---: |
| Basic blocks | 62 | 64 |
| Instructions | 176 | 177 |
| Instructions executed (`a3 = 0`) | 464 | 418 (−9.9%) |
| Instructions executed (`a3 = 1`) | 464 | 419 (−9.7%) |
| Memory words written, return registers | identical | identical |

### 8.3 Interesting cases handled correctly

- **Zero iterations (L2).** The body would overwrite `t2 = 99`, which is read after the loop. The pass refuses, and the interpreter confirms the stored value is still 99.
- **`do-while` versus `while` (L3 against L2).** The same `mul t2` is hoisted in L3 because the loop body is the first thing executed, and refused in L2 because it might not run at all.
- **A conditional instruction (L12).** The `mul` runs only on odd iterations, but `t4` is dead after the loop, so running it once early is invisible.
- **A chain (L5).** Hoisting one instruction makes the next one invariant, found by repeating the search until nothing new qualifies.
- **A nested loop (L11).** One instruction leaves both loops, another leaves only the inner one, and the inner counter stays.
- **Two ways in (L13).** Both the `beq` and the `j` are redirected to the new block. Both inputs (`a3 = 0` and `1`) exercise one entry each, and both give the correct result.
- **A loop that cannot get a block in front (L14).** The preheader is appended at the end and jumps to the header; both entry jumps are redirected to it.
- **Loads (L9, L10).** Never moved by default; with `hoistLoads`, moved only when the loop has no store.
- **A call (L8).** The whole loop is skipped.

![Figure 6: Why the 9 tagged [STAY] instructions do not move.](images/fig6_stay_reasons.png)

*Figure 6: Why the 9 tagged `[STAY]` instructions do not move.*

---

## 9. What This Test Does and Does Not Prove

**What it proves:** every tagged instruction moves, or stays, exactly as expected, and the hoisted ones land in the block that leads only into the right loop; no other instruction moves; the pass's printed log agrees with what happened; every loop that received code is entered from exactly one block; the new blocks are well formed and no instruction is lost or duplicated; the written file has the expected 177 instructions; and, most importantly, **the optimized program computes the same memory and registers as the original for both inputs**, in fewer executed instructions.

**Limits:**

1. **Two inputs only.** The program is run with `a3 = 0` and `a3 = 1`. That covers both entries of L13 and L14, but a case with more paths would need more inputs.
2. **The interpreter is small.** It supports `li`, `mv`, the common integer ALU instructions (including `mul`), `lw`/`sw`, branches, `j`, `call`/`ret` and the exit `ecall`. A program using `div`, floating-point or byte loads cannot be run by it. A hoist of such an instruction would be checked by the tags but not by execution.
3. **No input where the loop runs zero times and the hoisted value is dead.** L2 runs zero times, which tests the unsafe direction; there is no zero-iteration case where hoisting is allowed and must still be harmless (a `while` loop whose hoisted register is dead afterwards, run with a bound of 0).
4. **`hoistLoads` is checked once.** Only L9 exercises it. There is no case for a load whose address register changes in the loop, or one after a store that the loop does not contain but a callee does.
5. **The pass's printed text is part of the test.** The test counts "[Loop Invariant Code Motion] Instruction hoisted" blocks and reads the "Line:" lines. Rewording the message would fail the test while the optimization stays correct.
6. **Unreachable code is not tested.** The test input has no dead blocks, because the final pipeline removes unreachable code before loop analysis. The natural-loop detector itself would include an unreachable predecessor of a loop body in the loop, so this order must be kept.
7. **Preheader label numbers are not checked.** The test only requires the prefix `.L_preheader`, so `.L_preheader_53` and `_58` could change without a failure (which is what you want, as they depend on block ids).
8. **The banner is printed even on failure.** If a check fails, `FAILED:` lines are printed and the exit code is 1, but "TEST COMPLETED" still appears. The reliable success signs are "All loop-invariant-code-motion checks passed." and exit code 0.

---

## 10. Recommendations

1. **Add a zero-iteration case where hoisting is allowed:** a loop with a bound of 0 whose hoisted register is dead afterwards. The interpreter would then show that the early execution is harmless, and not only that the unsafe case is refused.
2. **Add `div`, byte loads and shifts to the interpreter**, then add cases that hoist them, so the run-time check also covers those instructions.
3. **Add more `hoistLoads` cases:** a changing base register, a load behind an `if`, and a store hidden inside a callee (the loop is skipped because of the call, which would document that choice).
4. **Add a third input** (for example `a3 = 2`) or make the entry choice depend on more than one value, so each path through the loops is exercised separately.
5. **Let the pass report what it did as data** (the list of moved instructions and new blocks) so the test does not have to read printed text.
6. **Print a failure banner** instead of "TEST COMPLETED" when a check fails.

---

## 11. Conclusion

The loop-invariant code motion pass behaves correctly on the test program. It moves exactly the 12 invariant instructions that are safe to run early (and one more load when `hoistLoads` is on), leaves every unsafe look-alike where it is (the zero-iteration loop, the two-writer registers, the register read before it is written, the call, the load next to a store), provides a preheader in all three ways it can (reuse, insert, append), and redirects every entry to it. Block structure stays valid, the written program has the expected 177 instructions, and the program computes exactly the same results before and after for both inputs while executing 46 (or 45) fewer instructions, a figure that matches an independent hand calculation. The most useful next step is to widen the run-time check with a zero-iteration case where hoisting is allowed, and a few more instruction types in the interpreter.
