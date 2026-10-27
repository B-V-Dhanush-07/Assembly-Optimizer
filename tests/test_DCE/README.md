# RISC-V Dead Code Elimination (DCE): Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Dead-code elimination (`DeadCodeElimination`)  
**Files analysed:** `Assembly_DCE.s` (input), `test_DCE.cpp` (test driver), `Result_67b3cd.txt` (output), `Elim_Dead_Code.h/.cpp`, `LivenessAnalysis.h/.cpp`, `AssemblyWriter.h/.cpp`

---

## Executive Summary

Dead-code elimination removes instructions whose results nothing will ever read. It uses the liveness analysis (see the liveness report): an instruction that writes a register that is not live afterwards, and that has no other effect, can be deleted.

The test program has **22 instructions in 6 basic blocks**. The pass removed **7** of them, leaving **15**, in **two rounds**: six instructions in round 1, and `li t0, 5` in round 2, which only became dead once the instructions that read `t0` were gone. The removed instructions are `li t0, 5`, `addi t1, t0, 1`, `slli t2, t1, 2`, `li t3, 1` (all in B0), `li t1, 3` (B1), `mul t6, t0, t0` (B3) and `li t0, 1` (B5).

The output was verified three ways. First, it matches the expected removal list in the header of `Assembly_DCE.s`. Second, a separate script that did not use the project's code derived each instruction's register reads and writes by hand and ran its own dead-code elimination to a fixed point: it removed the same 7 instructions in the same two rounds, and the written program equals the original minus those lines. Third, rebuilding the project and running the test reproduced `Result_67b3cd.txt` exactly. **The output is correct.**

The test is strong: it computes the expected result with its own reference implementation, uses a separately written list of side-effect-free instructions, and checks that nothing else about the program changed. I also ran your test on a small extra input of my own. It showed that the pass would remove a dead `lr.w` (a load-reserved) and a dead floating-point instruction, which the test correctly flags as errors. The default input contains neither, so this does not affect your result, but it is a gap in the pass worth closing (Sections 9 and 10).

---

## 1. Purpose and Overview

Programs often contain instructions that were useful once, or became useless after another optimization. Removing them makes the program shorter and faster. The key rule is **safety**: only instructions with no effect other than writing a register may be removed, and only when that register is not read afterwards.

![Figure 1: What the test does, from assembly file to the six groups of checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to the six groups of checks. Purple boxes are the test's own work; the yellow box is the code under test.*

---

## 2. The Test Input

`Assembly_DCE.s` lists in its header seven instructions that must be removed and eight groups that must be kept.

| Instruction | Block | Why it must be removed |
| :--- | :---: | :--- |
| `li t0, 5` | B0 | Only read by the dead `mul` in another block, so it needs a second round |
| `addi t1, t0, 1` | B0 | Its result only feeds the next dead instruction |
| `slli t2, t1, 2` | B0 | Its result is never read |
| `li t3, 1` | B0 | Overwritten by `li t3, 2` before any read |
| `li t1, 3` | B1 | `t1` is not read after the join |
| `mul t6, t0, t0` | B3 | Its result is never read |
| `li t0, 1` | B5 | `t0` is never read after `double` returns |

| Instruction | Why it must be kept |
| :--- | :--- |
| `li s1, 10` | `s1` is callee-saved and live at the exit |
| `li t3, 2` | Read by the branch |
| `li t4, 7` and `sw t4, 0(sp)` | The value is stored to memory |
| `lw t5, 0(sp)` | The result is dead, but loads are never removed |
| `li t1, 8` and `sw t1, 4(sp)` | The else-arm value is stored |
| `li a0, 3` and `call double` | A call argument and the call itself |
| `li a7, 93` and `ecall` | The exit system call |
| `slli a0, a0, 1` and `ret` | The return value |

---

## 3. The Test Driver

`test_DCE.cpp` performs these steps:

1. Parse the file, build the blocks and the CFG. **Take a snapshot** of every block's instructions, labels and edges, and count the instructions by kind (store, load, call, return, system, jump or branch).
2. Run the liveness analysis and remember each block's IN and OUT sets.
3. **Compute the expected result with a reference implementation** written inside the test. It solves liveness again by round-robin iteration over copies of the blocks, then repeatedly drops every instruction that is on the test's own **allow-list of side-effect-free instructions** and whose result is dead, until none is left.
4. Run `DeadCodeElimination(cfg, liveness).run()` while capturing what it prints; count the "[DCE] Removing dead instruction" lines.
5. Print the removed instructions and the before/after instruction counts.
6. **Check the removed set**: exactly the instructions the reference says, and the pass printed as many removals as it made.
7. **Check that nothing else changed**: everything removed was on the allow-list; the survivors keep their order; labels, successors and predecessors are unchanged; the number of blocks is unchanged; the counts of stores, loads, calls, returns, system instructions and jumps are unchanged.
8. **Check the fixed point**: re-run liveness; no side-effect-free instruction with a dead result is left (a leftover would produce a warning); IN and OUT sets only shrank.
9. **Run the pass a second time**: nothing more may be removed.
10. **Write the program** with `AssemblyWriter`, parse the file again and require the same instruction count.
11. For the default input, require exactly the seven expected removals and that 13 named instructions survive.

---

## 4. Input to the Pass: Blocks, Edges and Liveness

The CFG for this input has 6 blocks and 6 edges. `call double` has an edge to `double` but no fall-through edge, and `double`'s `ret` returns to B4.

| Block | Label | Lines | Successors | Predecessors |
| :---: | :--- | :---: | :--- | :--- |
| B0 | `main` | 25-34 | B2, B1 | none (entry) |
| B1 | (unlabelled) | 35-36 | B3 | B0 |
| B2 | `.L_else` | 38-39 | B3 | B0 |
| B3 | `.L_join` | 41-43 | B5 | B1, B2 |
| B4 | (after the call) | 44-45 | none (exit `ecall`) | B5 |
| B5 | `double` | 48-50 | B4 | B3 |

Liveness before the pass (a1 to a6 are live at the entry because the exit `ecall` reads them and nothing writes them; "a0–a6" means a0, a1, ..., a6):

| Block | IN | OUT |
| :---: | :--- | :--- |
| B0 | a1–a6, sp | a1–a6, s1, sp, **t0** |
| B1 | a1–a6, s1, **t0** | a1–a6, s1, **t0** |
| B2 | a1–a6, s1, sp, **t0** | a1–a6, s1, **t0** |
| B3 | a1–a6, s1, **t0** | a0–a6, ra, s1 |
| B4 | a0–a6, s1 | a0, s1 |
| B5 | a0–a6, ra, s1 | a0–a6, s1 |

`t0` is live out of B0 only because B3's `mul t6, t0, t0` reads it. That is the key to the second round.

![Figure 2: The control-flow graph. Red struck-through instructions are removed (with the round), green ones are kept.](images/fig3_cfg_removed_kept.png)

*Figure 2: The control-flow graph. Red struck-through instructions are removed (with the round in which they were removed); green instructions are kept. Dashed blue is the call, dotted purple the return.*

---

## 5. How the Pass Works

![Figure 3: The steps of DeadCodeElimination::run().](images/fig2_dce_algorithm.png)

*Figure 3: The steps of `DeadCodeElimination::run()`.*

**Rounds.** The pass repeats: recompute liveness for the current code, then clean every block, until a round removes nothing. A final liveness run leaves the results matching the final code.

**Cleaning one block.** The block's live set starts as its OUT set, and its instructions are visited from last to first. For each instruction:

- If its destination is **not live** and it is **side-effect free**, it is removed and **its sources are not added** to the live set (a removed instruction reads nothing). This is what lets a whole chain such as `addi` then `slli` disappear in one sweep.
- Otherwise it is kept: its destination is taken out of the live set (the value is replaced here) and its sources are added (they are read here).

**What counts as side-effect free.** The pass uses a *deny-list*: any instruction with a destination register is removable unless it is one of these.

| Kept regardless of liveness | Examples |
| :--- | :--- |
| Jumps, branches, calls, returns | `j`, `beq`, `call`, `ret` |
| Stores | `sb`, `sh`, `sw`, `sd`, `fsw`, `fsd`, atomics (`amo*`), `sc.w`, `sc.d` |
| Loads | `lb`, `lh`, `lw`, `ld`, `lbu`, `lhu`, `lwu`, `flw`, `fld`, `c.l*` (can fault or touch I/O) |
| System | `ecall`, `ebreak`, `fence`, `fence.i`, `mret`, `sret`, `wfi` |
| Anything without a destination register | stores, branches, `nop` |

---

## 6. Expected Result (Hand Derivation)

**Round 1** uses the liveness from Section 4. Scanning each block backwards:

| Block | Scan (last to first) | Removed |
| :---: | :--- | :--- |
| B0 | `beq` reads t3; `lw t5` is a load, kept; `sw` reads t4 and sp; `li t4` live, kept; `li t3, 2` live, kept; **`li t3, 1`: t3 not live, removed**; **`slli t2`: t2 never read, removed**, so t1 is not live; **`addi t1`: t1 not live, removed**; `li t0, 5`: t0 is live out of B0 (B3 still reads it), kept; `li s1`: s1 live, kept | `li t3, 1`, `slli t2`, `addi t1` |
| B1 | `j` kept; **`li t1, 3`: t1 is not read after the join, removed** | `li t1, 3` |
| B2 | `sw t1` reads t1; `li t1, 8` live, kept | none |
| B3 | `call double` kept (call); `li a0, 3`: a0 live (read by `double`), kept; **`mul t6`: t6 never read, removed** | `mul t6` |
| B4 | `ecall` and `li a7, 93` kept | none |
| B5 | `ret` reads ra; **`li t0, 1`: t0 never read, removed**; `slli a0` live, kept | `li t0, 1` |

**Round 2.** Liveness is recomputed. Now neither `addi` nor `mul` exists, so nothing reads `t0`. In B0, **`li t0, 5` is dead and is removed**.

**Round 3.** Nothing more is removed, so the pass stops. Total: 6 + 1 = **7 removed**, 22 − 7 = **15 remaining**.

![Figure 4: Why each removed instruction is dead, and how one removal frees another.](images/fig4_removal_reasons.png)

*Figure 4: Why each removed instruction is dead, and how one removal frees another. `li t0, 5` becomes dead only after both `addi` and `mul` are gone.*

---

## 7. Reading the Output

`Result_67b3cd.txt` is short:

1. **Header:** the input path and "Basic blocks: 6".
2. **Removed instructions:** the seven, listed block by block in the order they appeared in the program (not in the order the pass removed them).
3. **Instruction counts:** "22 -> 15", and "Instructions in the written file: 15".
4. **Verdict:** "Expected removal list checked for the default input." and "All dead-code-elimination checks passed."

The "[DCE] Removing dead instruction" lines that the pass prints are captured by the test and only counted, so they are not in the result. Printing them in the run I made shows the real removal order: `li t3, 1`, `slli t2`, `addi t1` (B0, backwards), `li t1, 3` (B1), `mul t6` (B3), `li t0, 1` (B5), and in round 2 `li t0, 5`.

---

## 8. Result Analysis

### 8.1 Instruction-by-instruction comparison

| Line | Block | Instruction | Fate | Reason |
| :---: | :---: | :--- | :---: | :--- |
| 25 | B0 | `li s1, 10` | kept | `s1` is live at the exit |
| 26 | B0 | `li t0, 5` | **removed (round 2)** | Last readers of `t0` removed |
| 27 | B0 | `addi t1, t0, 1` | **removed (round 1)** | Only reader of `t1` removed |
| 28 | B0 | `slli t2, t1, 2` | **removed (round 1)** | `t2` never read |
| 29 | B0 | `li t3, 1` | **removed (round 1)** | Overwritten before any read |
| 30 | B0 | `li t3, 2` | kept | Read by `beq` |
| 31 | B0 | `li t4, 7` | kept | Stored by `sw` |
| 32 | B0 | `sw t4, 0(sp)` | kept | Store |
| 33 | B0 | `lw t5, 0(sp)` | kept | Load (result is dead, but loads are never removed) |
| 34 | B0 | `beq t3, zero, .L_else` | kept | Branch |
| 35 | B1 | `li t1, 3` | **removed (round 1)** | `t1` not read after the join |
| 36 | B1 | `j .L_join` | kept | Jump |
| 38 | B2 | `li t1, 8` | kept | Stored by `sw` |
| 39 | B2 | `sw t1, 4(sp)` | kept | Store |
| 41 | B3 | `mul t6, t0, t0` | **removed (round 1)** | `t6` never read |
| 42 | B3 | `li a0, 3` | kept | Argument read by `double` |
| 43 | B3 | `call double` | kept | Call |
| 44 | B4 | `li a7, 93` | kept | Read by `ecall` |
| 45 | B4 | `ecall` | kept | System call |
| 48 | B5 | `slli a0, a0, 1` | kept | Return value, read by the exit `ecall` |
| 49 | B5 | `li t0, 1` | **removed (round 1)** | `t0` never read |
| 50 | B5 | `ret` | kept | Return |

All 22 fates match the expected result in the source file and my independent calculation.

### 8.2 What changed and what did not

![Figure 5: Instructions per block and by kind, before and after.](images/fig5_counts.png)

*Figure 5: Instructions per block and by kind, before and after. Only register computations shrink (14 to 7); the stores, the load, the call, the return, the system call and the jumps are all unchanged.*

| Quantity | Before | After |
| :--- | :---: | :---: |
| Basic blocks | 6 | 6 |
| CFG edges | 6 | 6 |
| Instructions | 22 | 15 (−31.8%) |
| Register computations (ALU) | 14 | 7 (−50%) |
| Stores, loads, calls, returns, system calls, jumps and branches | 8 | 8 |

After the pass, `t0` disappears from the live sets of B0, B1, B2 and B3, so liveness only shrank, which the test also checks.

### 8.3 Interesting cases handled correctly

- **A chain removed in one sweep.** `slli t2` is dead, so `t1` is no longer needed, so `addi t1` is dead too, all in the same backwards pass.
- **A dead instruction that needs a second round.** `li t0, 5` stays alive in round 1 because B3's `mul` (in another block) reads `t0`. Only after `mul` is removed, and liveness recomputed, does it become dead. This is why the pass repeats until nothing changes.
- **A value overwritten before use.** `li t3, 1` is replaced by `li t3, 2` before any read.
- **A value dead on one path only.** `li t1, 3` is removed, while `li t1, 8` on the other path is kept because it is stored.
- **A dead result that is still kept.** `lw t5, 0(sp)` has a dead result, but it is a load, which is never removed.
- **A removal inside a called function.** `li t0, 1` in `double` is dead because `t0` is never read after the return.
- **Registers live because of the calling convention.** `li s1, 10` is kept because `s1` is callee-saved, and `slli a0, a0, 1` because `a0` is the return value.

![Figure 6: Why the other 15 instructions are kept.](images/fig6_kept_reasons.png)

*Figure 6: Why the other 15 instructions are kept.*

---

## 9. What This Test Does and Does Not Prove

**What it proves:** the pass removes exactly the dead, side-effect-free instructions, in as many rounds as needed; it never removes a store, load, call, return, system instruction or jump; it leaves block count, labels and edges unchanged; the survivors keep their order; a second run is a no-op; and the written program contains the expected 15 instructions. The expected list is checked against the test's own reference implementation, the file header, my independent calculation and an exact rebuild.

**Limits:**

1. **A gap in the pass that the default input does not reach.** The pass decides what is removable with a deny-list: anything with a destination register that is not on the list. I ran your test on a small extra file of my own (not part of your test) that had dead results from `lr.w t4, (a0)` and `fadd.s ft0, ft1, ft2`, plus `csrrw`, `csrr`, `rdcycle` and `sc.w`:

   | Instruction | Removed by the pass? | Comment |
   | :--- | :---: | :--- |
   | `lr.w t4, (a0)` | **yes** | A load that also sets a reservation, so it is not harmless. This contradicts the rule "loads are never removed" |
   | `fadd.s ft0, ft1, ft2` | **yes** | Pure apart from setting floating-point exception flags; whether that matters is a design decision |
   | `sc.w t5, t6, (a0)` | no | Protected as a store-like instruction |
   | `csrrw`, `csrr`, `rdcycle` | no | Not removed in my probe |

   Your test detected both removals as errors (five failed checks, including "removed but is needed"), so the test is sound. The default input simply has no atomic or floating-point instruction, so the problem stays hidden.
2. **The reference shares helpers with the code under test.** The reference uses the liveness class's rule for which registers an instruction reads and the same CFG, and it repeats the exit-live register list. A mistake in those would affect both sides equally. (The allow-list of removable instructions is written separately, which is a good design.)
3. **Dead cycles cannot be found.** Liveness-based elimination cannot remove a value that only feeds itself (for example a counter updated in a loop but never read otherwise). The test acknowledges this by reporting such a leftover as a warning, but the default input has no such case, so that path is untested.
4. **Exit-live is a design choice.** The analysis treats `s1`, `a0` and `a1` as live at the exit, so `li s1, 10` is kept. This follows the liveness report.
5. **Output not inspected.** The test writes the program, checks only the instruction count of the re-read file, and then deletes it. I regenerated it to inspect it: it contains exactly the 15 expected instructions, the original comments (including the stale "MUST BE REMOVED" header) and no extra blank lines inside the code.
6. **The pass's printed text is part of the test.** The test counts lines containing "[DCE] Removing dead instruction" to check the number of removals, so a change to that message would make the test fail. The removed lines themselves are not shown in the result.
7. **The banner is printed even on failure.** In my extra run, five checks failed and "DEAD CODE ELIMINATION TEST COMPLETED" was still printed. The reliable success signs are "All dead-code-elimination checks passed" and exit code 0.
8. **Narrow input variety.** No loop, no dead code inside a loop, no atomic or floating-point instructions, no unresolved call (where argument registers must stay live), no dead code after a conditional that sets flags for later instructions, and no program without a single removal.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Switch the pass to an allow-list** of known side-effect-free instructions (as the test already does), or at least add `lr.w`, `lr.d` and the other atomics and CSR instructions to the deny-list. Decide explicitly whether dead floating-point arithmetic may be removed.
2. **Add that case to the default input.** Include a dead `lr.w`, a dead floating-point instruction, a dead CSR read, and a dead `sc.w` with a live reservation, so a future change cannot reintroduce the gap unnoticed.
3. **Add loop cases:** dead code inside a loop body, and a counter that feeds only itself. State whether the pass is expected to remove the second, or leave it as a known limit.
4. **Add an unresolved call** (an external function), to check that its argument registers stay live and the instructions that set them are kept.
5. **Fix the banner.** Print a failure banner instead of "COMPLETED" when any check fails.
6. **Compare the written program's text**, not only its instruction count, and keep the output file when a flag is set.
7. **Stop depending on the pass's message text.** Let the pass report the number of removals, so the test does not have to count printed lines.

---

## 11. Conclusion

The dead-code elimination pass behaves correctly on the test program. It removes exactly the seven dead instructions, including a chain removed in a single sweep and one (`li t0, 5`) that needs a second round, and it keeps everything that matters: stores, the load with a dead result, the call, the return, the system call, the branch and jump, and the values that are live because of the calling convention. Block structure, labels and edges are untouched, a second run changes nothing, and the written program has the expected 15 instructions. The output matches the expected list, an independent recomputation and an exact rebuild. The one thing to act on is a gap the default input does not show: the pass's deny-list approach also removes a dead `lr.w` and floating-point arithmetic, which the test's stricter allow-list rightly rejects. Adding those cases to the test input and tightening the pass would make this a dependable regression test for the passes that follow.
