# RISC-V Liveness Analysis: Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Live-register analysis (`LivenessAnalysis`)  
**Files analysed:** `Assembly_LA.s` (input), `test_LA.cpp` (test driver), `Result_4fe204.txt` (output), `LivenessAnalysis.h/.cpp`, `ControlFlowGraph.cpp`, `BasicBlockBuilder.cpp`

---

## Executive Summary

A register is **live** at a point in the program if its current value may still be read later. Liveness analysis computes, for every basic block, which registers are live when the block is entered (**IN**) and when it is left (**OUT**), along with the registers the block reads before writing (**USE**) and the registers it writes (**DEF**). It is the basis for dead-code elimination, register allocation and safe code motion.

For the test program (24 instructions) the CFG has **9 basic blocks (8 reachable, 1 unreachable) and 10 edges**. The analysis reached a fixed point with **65 live-register entries in the IN sets and 65 in the OUT sets**, and the test found **3 dead definitions** (`li t2, 99`, `li t4, 1` and `add t5, t6, s2`).

The output was verified three ways. First, it matches the hand-derived table in the header of `Assembly_LA.s`. Second, a separate script that did not use the project's code derived each instruction's register reads and writes by hand and solved liveness with its own instruction-level backward scan; its USE, DEF, IN and OUT sets match the output for all 9 blocks. Third, rebuilding the project and running the test reproduced `Result_4fe204.txt` exactly. **The output is correct.**

The test is self-checking: it contains its own independent solver, checks the data-flow equations, checks register naming, runs the analysis twice, and compares with a hand-derived table. Its limits (Section 9) are that the independent solver shares some helper functions and the CFG with the code under test, the hand table only covers the default input, and the input has no memory instructions, floating-point registers, or external calls.

---

## 1. Purpose and Overview

Knowing which registers are live answers questions such as:

- **Is this write useful?** If a register written by an instruction is not live afterwards, the instruction is a *dead definition* and can be removed.
- **Which registers are free at this point?** A register that is not live can be reused for another value.
- **Is it safe to move this instruction?** Moving a write past a point where its register is live would change what the program reads.

![Figure 1: What the test does, from assembly file to liveness results and checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to liveness results and checks. Purple boxes are checks.*

---

## 2. The Test Input

`Assembly_LA.s` is designed so that each tricky part of liveness occurs once. Its header lists the cases and ends with the expected table.

| # | Case | Where in the source | What it tests |
| :---: | :--- | :--- | :--- |
| 1 | A loop | `.L_loop` (B1) | Liveness must travel around the back edge |
| 2 | Dead definitions | `li t2, 99` (B0), `li t4, 1` (B6), `add t5, t6, s2` (B7) | A write that nothing reads is not live |
| 3 | A diamond | B3, B4, B5, B6 | `a1` is written on both arms; `t3` is overwritten on one arm and live across the other |
| 4 | A resolved call | `call square` (B2 to B8) | The call itself reads no argument register; the callee's own use of `a0` reaches the caller |
| 5 | The exit `ecall` | B6 | Reads `a0` to `a7`; `a0`, `a1` and `s1` stay live at the exit |
| 6 | Register aliases and the zero register | `x28` (is `t3`), `zero` | Numeric names are converted to ABI names; `zero` is never live |
| 7 | An unreachable block | `.L_dead` (B7) | Still gets USE, DEF, IN and OUT |

---

## 3. The Test Driver

`test_LA.cpp` performs these steps:

1. Parse the file, build the basic blocks and the CFG, run `LivenessAnalysis::run()`.
2. **Print USE, DEF, IN and OUT** for every block (unreachable blocks are marked).
3. **Build an independent oracle** that solves the same problem a different way: it scans each block's instructions backwards one at a time (live = (live − written) + read) and repeats round-robin over all blocks until nothing changes, instead of using USE/DEF summaries and a worklist.
4. **Compare** USE, DEF, IN and OUT of every block with the oracle.
5. **Check the data-flow equations**: IN = USE + (OUT − DEF), and OUT = the union of the successors' IN (blocks with no successors are exempt, because they receive the exit-live registers instead).
6. **Check naming**: sets hold ABI names only (no `x28`, `f5`), and the register `zero` never appears.
7. **Run the analysis twice more** and require identical sets.
8. **Find dead definitions**: walk each block backwards from its OUT set; an instruction whose destination is not live afterwards is a dead definition. The list is printed in sorted order.
9. **Check for a CFG problem that silently breaks liveness**: a call whose callee is not in the file has no successor, so the block after it has no way in, and liveness would stop at the call. The test reports this as a CFG defect.
10. For the default input, compare with a **hand-derived table** for all 9 blocks, require the exact list of three dead definitions and exactly 8 reachable blocks.

---

## 4. Input to the Analysis: Blocks, Edges and Register Effects

The analysis runs on the CFG from the earlier stages (see the basic-block and CFG reports).

| Block | Label | Lines | Successors | Predecessors | Reachable |
| :---: | :--- | :---: | :--- | :--- | :---: |
| B0 | `main` | 16-20 | B1 | none (entry) | yes |
| B1 | `.L_loop` | 22-24 | B1, B2 | B0, B1 | yes |
| B2 | (unlabelled) | 25-26 | B8 | B1 | yes |
| B3 | (return site) | 27 | B5, B4 | B8 | yes |
| B4 | (unlabelled) | 28-30 | B6 | B3 | yes |
| B5 | `.L_zero` | 32 | B6 | B3 | yes |
| B6 | `.L_join` | 34-38 | none (exit `ecall`) | B4, B5, B7 | yes |
| B7 | `.L_dead` | 41-42 | B6 | none | **no** |
| B8 | `square` | 45-46 | B3 | B2 | yes |

How the analysis decides what each instruction reads and writes matters for the result:

| Instruction kind | Reads | Writes |
| :--- | :--- | :--- |
| `li`, `mv`, arithmetic | their source registers (not `zero`) | the destination register |
| `bnez`, `beq` (branches) | their compared registers | nothing |
| `call square` (callee is a block in this file) | **nothing** (the callee's own use reaches the caller through the call edge) | `ra` |
| `call` to an unknown, external or indirect callee | `a0` to `a7` and `fa0` to `fa7` | `ra` |
| `ecall` | `a0` to `a7` | nothing |
| `ret` | `ra` | nothing |

The alias `x28` is converted to `t3` and the register `zero` is ignored, so neither appears in any set.

![Figure 2: The control-flow graph with each block's code and its USE, DEF, IN and OUT sets. "a3–a6" stands for a3, a4, a5, a6.](images/fig3_annotated_cfg.png)

*Figure 2: The control-flow graph with each block's code and its USE, DEF, IN and OUT sets. "a3–a6" stands for a3, a4, a5, a6. Dashed blue is the call, dotted purple the return.*

---

## 5. How the Analysis Works

![Figure 3: The steps of LivenessAnalysis::run().](images/fig2_liveness_algorithm.png)

*Figure 3: The steps of `LivenessAnalysis::run()`.*

**Step 1: USE and DEF for each block.** The instructions are read in order. A register an instruction reads goes into USE only if the block has not already written it (otherwise the block uses its own value). A register an instruction writes goes into DEF.

**Step 2: solve backwards until nothing changes.** Liveness flows *backwards*, because a register is live at a point when some later instruction reads it. For each block the analysis computes:

- OUT = the union of IN of all successors (a register is live at the end if it is live at the start of any block that can follow);
- IN = USE + (OUT − DEF) (a register is live at the start if the block reads it first, or it is live at the end and the block does not overwrite it).

A worklist, initially in depth-first postorder, drives this. Whenever a block's IN or OUT changes, its predecessors are put back on the list, because their OUT depends on this block's IN. The process ends when the list is empty, which is guaranteed because sets only grow and the number of registers is finite.

**The exit rule.** A block with no successors (here only B6) additionally has the *exit-live* registers in its OUT set: `a0`, `a1`, `fa0`, `fa1`, `sp`, `gp`, `tp` and `s0` to `s11`, but only those the function writes somewhere. These are the return-value and callee-saved registers a caller expects. In this input the function writes `a0`, `a1` and `s1`, so OUT(B6) = { a0, a1, s1 }.

---

## 6. Expected Result (Hand Derivation)

### 6.1 USE and DEF per block

| Block | Instruction effects (in order) | USE | DEF |
| :---: | :--- | :--- | :--- |
| B0 | writes `s1`, `t0`, `t1`, `t2`, `t3` | none | s1, t0, t1, t2, t3 |
| B1 | reads t0, t1, writes t0; reads t1, writes t1; reads t1 | t0, t1 | t0, t1 |
| B2 | reads t0, writes a0; call writes ra | t0 | a0, ra |
| B3 | `beq` reads a0 | a0 | none |
| B4 | writes a1; writes t3 | none | a1, t3 |
| B5 | writes a1 | none | a1 |
| B6 | reads a1, t3, writes a2; writes t4; reads a0, writes a0; writes a7; `ecall` reads a0-a7 | a0, a1, a3, a4, a5, a6, t3 | a0, a2, a7, t4 |
| B7 | reads t6, s2, writes t5 | s2, t6 | t5 |
| B8 | reads a0, writes a0; `ret` reads ra | a0, ra | a0 |

In B6 the `ecall` reads `a0` to `a7`, but `a2` and `a7` were written earlier in the block, and `a0` is read by `add a0, a0, zero` before it is written, so USE gets `a0`, `a1`, `a3` to `a6` and `t3`.

### 6.2 Solving backwards

1. **B6 (exit).** OUT = { a0, a1, s1 } from the exit rule. IN = USE + (OUT − DEF) = { a0, a1, a3-a6, t3 } + { s1 } = { a0, a1, a3-a6, s1, t3 }.
2. **B4 and B5** (predecessors of B6). Both have OUT = IN(B6). B4 writes `a1` and `t3`, so those are removed from its IN: IN(B4) = { a0, a3-a6, s1 }. B5 writes only `a1`: IN(B5) = { a0, a3-a6, s1, t3 }.
3. **B3.** OUT = IN(B4) + IN(B5) = { a0, a3-a6, s1, t3 }. B3 reads `a0`, so IN is the same.
4. **B8 (`square`).** OUT = IN(B3). It reads `a0` and `ra` and writes `a0`: IN = { a0, a3-a6, ra, s1, t3 }.
5. **B2.** OUT = IN(B8). It writes `a0` and `ra` (removed) and reads `t0` (added): IN = { a3-a6, s1, t0, t3 }.
6. **B1 (loop).** OUT(B1) = IN(B1) + IN(B2). Using IN(B2) first gives IN(B1) = { t0, t1 } + { a3-a6, s1, t3 } = { a3-a6, s1, t0, t1, t3 }. Feeding that back through the loop edge adds `t1` to OUT(B1), and IN(B1) does not change again, so the loop is settled. This is why `t1` appears in OUT(B1): it is live because the next iteration of the loop reads it.
7. **B0.** OUT = IN(B1). B0 writes `s1`, `t0`, `t1`, `t2`, `t3`, so all of them are removed, leaving IN(B0) = { a3, a4, a5, a6 }.
8. **B7 (unreachable).** OUT = IN(B6). It reads `s2` and `t6` and writes `t5`: IN = { a0, a1, a3-a6, s1, s2, t3, t6 }.

**Why `a3` to `a6` are live at the very start of `main`:** the exit `ecall` reads them and nothing in the program ever writes them, so liveness travels all the way back to the entry. The source file notes this too.

In my own re-implementation, which solves the problem by repeated sweeps over all blocks, the sets settled after two sweeps that changed something plus one confirming sweep. The project uses a worklist, so its number of steps differs.

![Figure 4: Which registers are live at the start (IN) and end (OUT) of every block.](images/fig4_liveness_heatmap.png)

*Figure 4: Which registers are live at the start (IN) and end (OUT) of every block. Dark means live. The dashed box marks the unreachable block B7.*

---

## 7. Reading the Output

Each block in `Result_4fe204.txt` is printed like this:

```text
B2
  USE { t0 }
  DEF { a0, ra }
  IN  { a3, a4, a5, a6, s1, t0, t3 }
  OUT { a0, a3, a4, a5, a6, ra, s1, t3 }
```

- The block name is followed by its first label, if any. `(unreachable)` is added for B7.
- **USE** is what the block reads before writing; **DEF** is what it writes; **IN** and **OUT** are the live registers at the start and end.
- The sets are sorted by name, which is why `a0` comes before `a3` and `ra` after `a6`.

After the nine blocks come the **dead definitions** (`B0: li t2, 99`, `B6: li t4, 1`, `B7: add t5, t6, s2`), the line "Hand-derived table checked for the default input.", and the verdict "All liveness checks passed."

---

## 8. Result Analysis

### 8.1 Block-by-block comparison

In this table "a3–a6" means a3, a4, a5, a6.

| Block | USE | DEF | IN | OUT |
| :---: | :--- | :--- | :--- | :--- |
| B0 | none | s1, t0, t1, t2, t3 | a3–a6 | a3–a6, s1, t0, t1, t3 |
| B1 | t0, t1 | t0, t1 | a3–a6, s1, t0, t1, t3 | a3–a6, s1, t0, t1, t3 |
| B2 | t0 | a0, ra | a3–a6, s1, t0, t3 | a0, a3–a6, ra, s1, t3 |
| B3 | a0 | none | a0, a3–a6, s1, t3 | a0, a3–a6, s1, t3 |
| B4 | none | a1, t3 | a0, a3–a6, s1 | a0, a1, a3–a6, s1, t3 |
| B5 | none | a1 | a0, a3–a6, s1, t3 | a0, a1, a3–a6, s1, t3 |
| B6 | a0, a1, a3–a6, t3 | a0, a2, a7, t4 | a0, a1, a3–a6, s1, t3 | a0, a1, s1 |
| B7 | s2, t6 | t5 | a0, a1, a3–a6, s1, s2, t3, t6 | a0, a1, a3–a6, s1, t3 |
| B8 | a0, ra | a0 | a0, a3–a6, ra, s1, t3 | a0, a3–a6, s1, t3 |

Every one of the 36 sets matches the hand-derived table in the source file and my independent calculation. The IN sets hold 65 register entries in total and the OUT sets another 65.

![Figure 5: The number of live registers at the start and end of each block.](images/fig7_set_sizes.png)

*Figure 5: The number of live registers at the start and end of each block.*

### 8.2 Dead definitions

| Instruction | Why it is dead |
| :--- | :--- |
| `B0: li t2, 99` | `t2` is never read anywhere in the program |
| `B6: li t4, 1` | `t4` is never read anywhere in the program |
| `B7: add t5, t6, s2` | `t5` is never read; B7 is also unreachable |

The test also confirms what is **not** reported, which matters just as much:

- `li s1, 10` is live because `s1` is callee-saved and stays live to the exit.
- `li x28, 1` in B0 and `li x28, 4` in B4 both write `t3`, but each reaches the read in B6 on a different path, so neither is dead.
- `add a2, a1, x28` is live because the exit `ecall` reads `a2`.
- `add a0, a0, zero` is live because the exit `ecall` reads `a0`, and `a0` is also an exit-live register.
- `mv a0, t0` in B2 is live because `square` reads `a0` (through the call edge).

### 8.3 Interesting cases handled correctly

- **A loop.** In B1, `t0` and `t1` are both read and written. They are live across the back edge, so they appear in IN and OUT of B1.
- **A diamond and a killed register.** `t3` is written in B4 on one arm. It is live *out of* B4 but not *into* it, because B4 overwrites it first. On the other arm, B5, it is live straight through. Figure 6 shows the full live range of `t3`.
- **A resolved call.** The call in B2 reads nothing. Instead `a0` is live at the end of B2 because the callee B8 reads it, and `ra` is live because B8's `ret` reads it. Neither is live at the start of B2, because B2 writes them. Figure 7 shows how this works.
- **The exit `ecall`.** B6 has no successors, so it receives `a0`, `a1` and `s1`. Only registers the function writes are added, which is why `s2` (only read, in B7) and `s0` are not in OUT(B6).
- **Register aliases.** `x28` is reported as `t3` everywhere, and `zero` never appears.
- **An unreachable block.** B7 still gets complete sets. They include `s2` and `t6`, which are never written, and `t3`, which is live through it toward B6.

![Figure 6: The live range of t3 (the register x28).](images/fig5_t3_live_range.png)

*Figure 6: The live range of `t3` (the register `x28`). Green blocks define it, blue blocks keep it live, orange is the last use.*

![Figure 7: How a resolved call, a return and the exit ecall are modelled.](images/fig6_call_ret_exit.png)

*Figure 7: How a resolved call, a return and the exit `ecall` are modelled.*

---

## 9. What This Test Does and Does Not Prove

**What it proves:** for this program, the analysis produces exactly the right USE, DEF, IN and OUT sets in every block, satisfies the data-flow equations, uses only ABI names, never lets `zero` appear, gives the same answer when run again, and finds exactly the three expected dead definitions. Four lines of evidence agree: the test's own oracle, the hand-derived table, a rebuild of the project, and my independent calculation.

**Limits:**

1. **The oracle shares helper functions and the CFG with the code under test.** The oracle solves the equations a different way, but it asks the analysis class which registers each instruction reads (including the rule for calls) and which it writes, and it reads the same CFG. A mistake in those, such as a wrong source list for some instruction type, would affect both sides equally. Only the hand-derived table would catch it, and that table only covers the default input.
2. **The exit-live list is copied into the test.** The test repeats the same list of registers as the code. If the list were wrong in both, nothing would notice.
3. **Exit-live at an exit `ecall` is a design choice.** After an exit `ecall` the program ends, so strictly nothing is live. The analysis treats the end of the function as a return to a caller, so `a1` and `s1` stay live there. This is conservative and is stated in the source file's header. Its effect is that `li s1, 10` is not reported as dead.
4. **Blocks only.** The analysis gives sets per block; the dead-definition search that works instruction by instruction is written inside the test, not in the analysis class.
5. **Narrow input variety.** The input has no loads or stores, no floating-point registers, no `tail` call, no indirect call, no call to a function outside the file (so the test's check for the "no successor after an external call" CFG defect never fires), no non-exit `ecall`, and no function that ends in `ret` with no caller.
6. **The expected table only applies to the default input.** With another file, only the oracle, the equations and the naming checks run.
7. **The banner is printed even on failure.** "LIVENESS TEST COMPLETED" appears whether or not checks failed. The reliable signs of success are "All liveness checks passed." and exit code 0.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Add more inputs:** loads and stores (the address register is read; a store reads its data register), floating-point registers, a call to an external function (to exercise the CFG-defect check), an indirect call, a `tail` call, an `ecall` that is not an exit, a function that ends in `ret` with no caller (where the exit rule applies), nested loops, and a program with several exit blocks.
2. **Check the register reads and writes independently.** Add a small table of expected reads and writes for each instruction type, so the helper the oracle trusts is itself tested.
3. **Move the dead-definition search into a reusable function** (it is the logic dead-code elimination needs) and test it directly, including cases that look dead but are not.
4. **Decide what is live after an exit `ecall`.** Either keep the conservative rule and document it as a design choice, or make the exit-live registers depend on the kind of exit.
5. **Mark or skip unreachable blocks** when later passes use the results, since their sets can contain registers that the program never writes (here `s2` and `t6`).
6. **Fix the banner.** Print a failure banner instead of "COMPLETED" when any check fails.
7. **Extend the expected-table check to other inputs** by keeping each expected table in a data file next to its input.

---

## 11. Conclusion

The liveness analysis behaves correctly on the test program. All 36 USE, DEF, IN and OUT sets are right, including the loop (`t1` live around the back edge), the diamond (`t3` killed on one arm and live across the other), the resolved call (the callee's use of `a0` and `ra` reaching the caller), the exit rule (`a0`, `a1` and `s1` live out of the exit block), register aliases and the zero register, and the unreachable block. The three dead definitions are found and the look-alikes are correctly left alone. The output matches the hand-derived table, an independent recomputation and an exact rebuild. As with the earlier stages, what remains is in the test: its oracle shares helpers and the CFG with the code, the expected table covers one input, and the input lacks memory operations, floating-point registers and external calls. Closing those gaps would make this a dependable base for the dead-code elimination and instruction-scheduling passes that use liveness.
