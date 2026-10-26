# RISC-V Unreachable-Code Removal: Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Unreachable-code elimination (`Elim_Unreach_Code`) and writing the result back out (`AssemblyWriter`)  
**Files analysed:** `Assembly_UCR.s` (input), `test_UCR.cpp` (test driver), `Result_d27e59.txt` (output), `Elim_Unreach_Code.h/.cpp`, `ControlFlowGraph.cpp` (`removeBlock`, `rebuild`), `AssemblyWriter.h/.cpp`

---

## Executive Summary

Unreachable code is code that no execution can ever reach: a function that is never called, code after an unconditional jump, a return or an exit, and cycles that nothing enters. Removing it makes the program smaller and keeps later passes from wasting effort on dead code.

For the test program (106 lines, 33 instructions) the CFG has **21 basic blocks and 21 edges**. The entry block is **B5 (`main`)**. Starting from it, **11 blocks are reachable and 10 are not (B1, B2, B3, B4, B11, B13, B16, B17, B18, B20)**. The pass removed exactly those 10 blocks, leaving **11 blocks, 12 edges and 19 instructions**: a reduction of 47.6% of the blocks, 42.9% of the edges and 42.4% of the instructions.

The output was verified three ways. First, it matches the expected result written in the header comment of `Assembly_UCR.s`. Second, a separate script that did not use the project's code derived the CFG edges by hand, found the same 11 reachable and 10 unreachable blocks, and confirmed that the written program is exactly the original minus the removed instructions, in the original order, with every symbol the kept code uses still defined. Third, rebuilding the project and running the test reproduced `Result_d27e59.txt` exactly. **The output is correct.**

This test is the most thorough of the pipeline so far. It checks the CFG after the pass, runs the pass a second time, rebuilds the CFG from scratch, writes the program to a file, parses it again, and checks labels and symbols in the text. Its remaining limits are listed in Section 9. The most important one is that the test never exercises a function that is called from both live and dead code, where the CFG's return edges would keep a dead call site's return block alive.

---

## 1. Purpose and Overview

An unreachable block can only get in the way. Later passes analyse it, and it makes the program larger without ever running. The pass is also a good test of the whole toolchain, because it removes code at the block level but the result must still be valid assembly: every label the program still refers to must still exist, and nothing that is reachable may change.

![Figure 1: What the test does, from assembly file to the written program.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to the written program. Purple boxes are checks.*

---

## 2. The Test Input

`Assembly_UCR.s` begins with its expected result and then contains twelve cases, seven that must be removed and five that must be kept.

| # | Case | Where in the source | Expected |
| :---: | :--- | :--- | :---: |
| 1 | A function that is never called, placed before `main` (so the first dead block is not the last) | `.L_dead_fn_before_main` and its blocks | Removed (B1-B4) |
| 2 | Code after an unconditional jump, which itself jumps into live code | `.L_dead_after_jump` | Removed (B11) |
| 3 | Code after a `ret` (an unlabelled block) | lines 105-106 | Removed (B20) |
| 4 | Code after an exit `ecall` (`a7 = 93`) | `.L_dead_after_exit` | Removed (B16) |
| 5 | A cycle that nothing enters | `.L_dead_cycle_a`, `.L_dead_cycle_b` | Removed (B17, B18) |
| 6 | Code after an indirect jump, which falls into live code | `.L_skipped_by_jr` | Removed (B13) |
| 7 | Dead blocks that point into live code: the live block must lose those predecessors | `.L_loop_exit`, `.L_indirect_target` | Live blocks kept, edges removed |
| 8 | A live function placed before `main` | `early_helper` | Kept (B0) |
| 9 | Code after a non-exit `ecall` (`a7 = 64`, write): the call returns | line 57-60 | Kept (B6, B7) |
| 10 | The fall-through of a branch that is never taken at run time (`beq zero, zero`) | `.L_never_executed` | Kept (B8): reachability is structural, not value-based |
| 11 | A loop, and functions reached through call and return edges | `.L_loop_header`, `late_helper` | Kept |
| 12 | The target of `la reg` followed by `jr reg` in the same block | `.L_indirect_target` | Kept (B14) |

---

## 3. The Test Driver

`test_UCR.cpp` is a long, self-checking program. Its steps are:

1. Parse the file, build the basic blocks and the CFG. Take a snapshot of every block's instructions, labels, predecessors and successors.
2. **Work out what should be removed** with a plain graph search from the entry over the successor edges. Print the block count, the entry and the unreachable blocks (this happens before the pass runs).
3. Run `Elim_Unreach_Code(cfg).run()` while capturing everything the pass prints.
4. **Check the set of removed blocks**: it must equal the unreachable set; the pass must have reported exactly those blocks; the entry must still be present.
5. **Check what the remaining blocks look like**: they keep their original order, instructions, labels and successors, and their predecessor lists equal the old lists minus the removed blocks. Nothing may still point at a removed block, and every remaining block must be reachable.
6. **Check that removed blocks are fully unlinked** (no predecessors or successors left).
7. **Precision check.** Compute a more careful reachability in which a return edge only counts if the call block that owns that return site is itself reachable. Any block kept only because of an imprecise return edge produces a warning, not a failure.
8. **Run the pass a second time** (nothing more may be removed) and **rebuild the CFG from scratch** (the edges must be identical).
9. **Write the program** with `AssemblyWriter` to a temporary file, parse that file again, rebuild its blocks and CFG, and compare: instruction count, every kept label present, every removed label gone, and no unreachable block in the written program.
10. **Symbol integrity.** Every label the kept code uses as an operand, or that a directive refers to, must still be defined in the output. This is what the assembler would complain about otherwise.
11. For the default input, compare with a **fixed expected result**: remove B1, B2, B3, B4, B11, B13, B16, B17, B18, B20; keep 11 blocks; no warnings; and the six named labels (`early_helper`, `.L_after_write`, `.L_never_executed`, `.L_loop_header`, `.L_indirect_target`, `late_helper`) must be kept.

At the end the test prints either "All unreachable-code-removal checks passed" or the number of failed checks, then the "COMPLETED" banner, and finally what the pass itself printed.

---

## 4. Input to the Pass: Blocks and Edges

The pass works on the CFG built by the earlier stages (see the basic-block and CFG reports). Notable features of the graph for this input:

- **The entry is B5, not B0.** `early_helper` is the first block in the file, but execution starts at `main`.
- A `call` has an edge to the callee but no fall-through edge, and a `ret` has an edge to every return site of the calls that reach it.
- The `la t4, .L_indirect_target` followed by `jr t4` in the same block is resolved: B12 has a single successor, B14.
- The `ecall` with `a7 = 64` is an ordinary instruction, so B6 falls through to B7. The `ecall` with `a7 = 93` ends the program, so B15 has no successor.

| Block | Label | Lines | Successors | Predecessors | Reachable |
| :---: | :--- | :---: | :--- | :--- | :---: |
| B0 | `early_helper` | 39-40 | B6 | B5 | yes |
| B1 | `.L_dead_fn_before_main` | 43 | B3, B2 | none | **no** |
| B2 | (unlabelled) | 44-45 | B4 | B1 | **no** |
| B3 | `.L_dead_fn_zero` | 48 | B4 | B1 | **no** |
| B4 | `.L_dead_fn_end` | 51 | none | B2, B3 | **no** |
| B5 | `main` | 54-55 | B0 | none (entry) | yes |
| B6 | (after the call) | 57-58 | B7 | B0 | yes |
| B7 | `.L_after_write` | 61-62 | B9, B8 | B6 | yes |
| B8 | `.L_never_executed` | 65 | B9 | B7 | yes |
| B9 | `.L_loop_header` | 68 | B12, B10 | B7, B8, B10 | yes |
| B10 | `.L_loop_body` | 71-72 | B9 | B9 | yes |
| B11 | `.L_dead_after_jump` | 75-76 | B12 | none | **no** |
| B12 | `.L_loop_exit` | 79-80 | B14 | B9, B11 | yes |
| B13 | `.L_skipped_by_jr` | 83 | B14 | none | **no** |
| B14 | `.L_indirect_target` | 86 | B19 | B12, B13 | yes |
| B15 | (after the call) | 88-89 | none | B19 | yes |
| B16 | `.L_dead_after_exit` | 92 | B17 | none | **no** |
| B17 | `.L_dead_cycle_a` | 95-96 | B18 | B16, B18 | **no** |
| B18 | `.L_dead_cycle_b` | 99 | B17 | B17 | **no** |
| B19 | `late_helper` | 102-103 | B15 | B14 | yes |
| B20 | (after the final `ret`) | 105-106 | none | none | **no** |

![Figure 2: The control-flow graph before the pass. Reachable blocks (green, right) are kept; unreachable blocks (red, left) are removed. Dashed blue is a call, dotted purple a return, orange the resolved indirect jump.](images/fig3_cfg_before.png)

*Figure 2: The control-flow graph before the pass. Reachable blocks (green, right) are kept; unreachable blocks (red, left) are removed. Dashed blue is a call, dotted purple a return, and orange is the resolved indirect jump.*

---

## 5. How the Pass Works

![Figure 3: The steps of Elim_Unreach_Code::run().](images/fig2_pass_algorithm.png)

*Figure 3: The steps of `Elim_Unreach_Code::run()`.*

**Step 1: copy the block list.** The CFG's own list shrinks as blocks are removed, so the pass loops over a copy.

**Step 2: one reachability search.** A depth-first search from the entry along successor edges gives the set of reachable blocks. One search is enough, because deleting a block that the entry cannot reach can never change what the entry can reach.

**Step 3: remove every block that is not in the set, in program order.** For each one the pass first prints the block's details, then calls `removeBlock`, which: refuses to remove the entry; deletes the block from each predecessor's successor list; deletes it from each successor's predecessor list; clears the block's own edges; and erases it from the CFG's list.

Blocks that are kept are never touched. Their relative order is preserved, and the only change to them is that they lose edges to removed blocks.

---

## 6. Expected Result (Hand Derivation)

Walking the edges from B5:

| Step | Reached | Via |
| :---: | :--- | :--- |
| 1 | B5 | entry |
| 2 | B0 | call early_helper |
| 3 | B6 | ret (return site) |
| 4 | B7 | fall-through (non-exit ecall) |
| 5 | B9, B8 | beq (taken, fall-through) |
| 6 | B12, B10 | bge (taken, fall-through); B10 jumps back to B9 |
| 7 | B14 | jr resolved to `.L_indirect_target` |
| 8 | B19 | call late_helper |
| 9 | B15 | ret (return site); ends with an exit ecall |

That gives 11 reachable blocks: B0, B5, B6, B7, B8, B9, B10, B12, B14, B15, B19. The other ten (B1, B2, B3, B4, B11, B13, B16, B17, B18, B20) cannot be reached. This agrees with the expected result in the source file's header comment.

Removing them also removes their edges: B1 (2), B2, B3, B11, B13, B16, B17 and B18 (1 each) leave **9 edges**, so the graph goes from 21 to **12 edges**.

![Figure 4: The control-flow graph after the pass: 11 blocks and 12 edges.](images/fig4_cfg_after.png)

*Figure 4: The control-flow graph after the pass: 11 blocks and 12 edges.*

---

## 7. Reading the Output

`Result_d27e59.txt` has six parts.

1. **Before the pass:** 21 blocks, entry B5, 11 reachable blocks, and the 10 unreachable blocks (worked out by the test's own search).
2. **After the pass:** the removed blocks (the same ten) and 11 remaining blocks.
3. **The written program:** the output file, 19 instructions (expected 19), 11 basic blocks when it is parsed again, and 0 unreachable blocks left in it.
4. **"Expected removal list checked for the default input."**
5. **Verdict:** "All unreachable-code-removal checks passed." (with no warnings).
6. **What the pass printed:** one block for each removed block, showing its ID, labels, instructions, predecessors and successors.

**Why the edges in part 6 look thin.** The pass prints each block *just before* it removes it, and earlier removals have already unlinked edges. So the lists show the graph as it stood at that moment, not as it was at the start:

| Removal order | Block | Predecessors printed | Successors printed | Explanation |
| :---: | :---: | :--- | :--- | :--- |
| 1 | B1 | none | B3, B2 | Nothing has been removed yet; B1 never had predecessors |
| 2 | B2 | none | B4 | B1 (its only predecessor) is already gone |
| 3 | B3 | none | B4 | B1 is already gone |
| 4 | B4 | none | none | B2 and B3 are already gone |
| 5 | B11 | none | B12 | Never had predecessors |
| 6 | B13 | none | B14 | Never had predecessors |
| 7 | B16 | none | B17 | Never had predecessors |
| 8 | B17 | B18 | B18 | The dead cycle: B16 is gone, but B18 is still there |
| 9 | B18 | none | none | B17 was just removed, which cut both of its edges |
| 10 | B20 | none | none | Never had edges |

Note that the pass prints "Block ID: 1" (without the letter B), while the test's own messages write "B1".

---

## 8. Result Analysis

### 8.1 Block-by-block comparison

| Block | Label | Expected | In output | Match |
| :---: | :--- | :---: | :---: | :---: |
| B0 | `early_helper` | kept | kept | Yes |
| B1 | `.L_dead_fn_before_main` | removed | removed | Yes |
| B2 | (dead function) | removed | removed | Yes |
| B3 | `.L_dead_fn_zero` | removed | removed | Yes |
| B4 | `.L_dead_fn_end` | removed | removed | Yes |
| B5 | `main` | kept (entry) | kept | Yes |
| B6 | (write ecall) | kept | kept | Yes |
| B7 | `.L_after_write` | kept | kept | Yes |
| B8 | `.L_never_executed` | kept | kept | Yes |
| B9 | `.L_loop_header` | kept | kept | Yes |
| B10 | `.L_loop_body` | kept | kept | Yes |
| B11 | `.L_dead_after_jump` | removed | removed | Yes |
| B12 | `.L_loop_exit` | kept | kept | Yes |
| B13 | `.L_skipped_by_jr` | removed | removed | Yes |
| B14 | `.L_indirect_target` | kept | kept | Yes |
| B15 | (exit block) | kept | kept | Yes |
| B16 | `.L_dead_after_exit` | removed | removed | Yes |
| B17 | `.L_dead_cycle_a` | removed | removed | Yes |
| B18 | `.L_dead_cycle_b` | removed | removed | Yes |
| B19 | `late_helper` | kept | kept | Yes |
| B20 | (after final `ret`) | removed | removed | Yes |

### 8.2 How much the program shrank

![Figure 5: Program size before and after the pass.](images/fig5_before_after.png)

*Figure 5: Program size before and after the pass.*

| Quantity | Before | After | Change |
| :--- | :---: | :---: | :---: |
| Basic blocks | 21 | 11 | −47.6% |
| CFG edges | 21 | 12 | −42.9% |
| Instructions | 33 | 19 | −42.4% |
| Labels | 17 | 9 | −47.1% |

The 14 removed instructions are the ones on lines 43, 44, 45, 48, 51, 75, 76, 83, 92, 95, 96, 99, 105 and 106. The 8 removed labels are `.L_dead_fn_before_main`, `.L_dead_fn_zero`, `.L_dead_fn_end`, `.L_dead_after_jump`, `.L_skipped_by_jr`, `.L_dead_after_exit`, `.L_dead_cycle_a` and `.L_dead_cycle_b`.

### 8.3 Interesting cases handled correctly

- **The first block of the file is dead, but the entry is later.** B1 to B4 come before `main`, and the pass still removes them. B0 (`early_helper`) also comes before `main` but is called from it, so it is kept. The entry is B5, not the first block.
- **Dead blocks that point into live code.** B11 jumps to `.L_loop_exit` and B13 falls into `.L_indirect_target`. After the pass, B12 lost its predecessor B11 and B14 lost B13, and the live blocks themselves are unchanged.
- **Reachability is structural, not value-based.** `beq zero, zero` is always taken at run time, so `.L_never_executed` (B8) never runs, but the CFG still has an edge to it, so it is kept. A pass that only used structure cannot know the branch is always taken, and removing B8 would need a different analysis.
- **A non-exit `ecall` returns.** B6 ends with `ecall` for a write call (`a7 = 64`), and the code after it (B7) is kept. The exit `ecall` (`a7 = 93`) ends the program, so what follows it (B16) is removed.
- **An indirect jump.** `la t4, .L_indirect_target` followed by `jr t4` resolves to a single target, so B14 is kept and B13, which only a fall-through could have reached, is removed.
- **A dead cycle.** B17 and B18 jump to each other, so each has a predecessor, but nothing outside the cycle enters it. A pass that removed only blocks with no predecessors would miss it; reachability from the entry finds it.
- **A function called once and a function placed after dead code.** `late_helper` (B19) is kept even though dead code lies on both sides of it in the file.

![Figure 6: Live blocks that lose their dead predecessors.](images/fig6_dead_into_live.png)

*Figure 6: Live blocks that lose their dead predecessors. B12 loses B11 and B14 loses B13.*

### 8.4 The written program

The test writes the program to `/tmp/ucr_test_output.s`, reads it back and deletes it, so the file is not in the result. I ran the same writer on the result of the pass to inspect it. The 19 instructions that remain, in order, are:

| Label | Instructions |
| :--- | :--- |
| `early_helper` | `addi a0, a0, 1` · `ret` |
| `main` | `li a0, 3` · `call early_helper` · `li a7, 64` · `ecall` |
| `.L_after_write` | `li t0, 0` · `beq zero, zero, .L_loop_header` |
| `.L_never_executed` | `li t1, 1` |
| `.L_loop_header` | `bge t0, a0, .L_loop_exit` |
| `.L_loop_body` | `addi t0, t0, 1` · `j .L_loop_header` |
| `.L_loop_exit` | `la t4, .L_indirect_target` · `jr t4` |
| `.L_indirect_target` | `call late_helper` · `li a7, 93` · `ecall` |
| `late_helper` | `slli a0, a0, 1` · `ret` |

This is exactly the original program minus the removed instructions, in the original order. All five symbols the kept code uses (`early_helper`, `late_helper`, `.L_loop_header`, `.L_loop_exit`, `.L_indirect_target`) are still defined, and none of the 8 removed labels is left. The writer also keeps the original comments, including the stale "EXPECTED RESULT" header and some extra blank lines where code was deleted. This is cosmetic.

---

## 9. What This Test Does and Does Not Prove

**What it proves:** the pass removes exactly the blocks the entry cannot reach, unlinks them completely, leaves every other block unchanged, is idempotent, and produces a valid program: the written file has the right instruction count, the right labels, no unreachable code and no undefined symbols. Four lines of evidence agree: the test's own checks, the expected list in the source file, a rebuild of the project, and my independent derivation.

**Limits:**

1. **The test and the pass share the same CFG.** The test's reference reachability is a plain search over the same successor edges the pass uses. So the test proves the removal mechanics (what is removed, how edges are unlinked, how the result is written) but cannot detect a wrong CFG edge. For example, an indirect jump that the CFG failed to resolve would simply look reachable or unreachable in both.
2. **The imprecise-return case is never exercised.** The CFG connects a `ret` to every return site of every call to its function. If dead code calls a function that is also called from live code, the dead call's return site would be kept because the function's `ret` leads to it. The test has a precise reachability check and a warning for this situation, but the input contains no such call, and the default run requires zero warnings, so that code path is untested.
3. **No behavioural check.** The test compares text, labels and symbols but does not assemble or run the program, so it cannot confirm that the optimized program behaves like the original.
4. **The pass's output format is part of the test.** The test finds the removed blocks by reading lines that start with "Block ID:" in the pass's printed text. If the print format changes, the check fails even though the pass is correct.
5. **The banner is printed even on failure.** "UNREACHABLE CODE REMOVAL TEST COMPLETED" appears whether or not checks failed. The reliable signs of success are the "All ... checks passed" line and exit code 0.
6. **The output file is deleted.** The written program cannot be inspected afterwards.
7. **Narrow variety.** No program without `main` (entry selection), no jump table or computed jump that cannot be resolved, no `.data` labels that point to code, and no program that has no dead code at all.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Add the imprecise-return case.** Include a function that is called from both live and dead code, and decide whether the pass should remove the dead call's return site (precise) or keep it (conservative, as now). Then make the test check that decision instead of only warning.
2. **Print or keep the written program.** Show the final instruction list in the test output (or keep the file when a flag is set), so the optimized program can be read and diffed.
3. **Stop depending on the print format.** Have the pass expose the list of removed blocks, so the test does not have to parse "Block ID:" lines.
4. **Fix the banner.** Print a failure banner instead of "COMPLETED" when any check fails.
5. **Clean up the output.** Collapse the blank lines that are left where dead code was removed, and drop comments that describe removed code.
6. **Test the CFG separately** (edges and entry) so that the reachability reference does not trust an unchecked graph.
7. **Add more inputs:** a program with no dead code, a program with no `main`, an unresolved indirect jump (which should keep all possible targets), a jump table, a data label that refers to code, a function called from dead code only, and a loop that is entered only from dead code.
8. **Consider a value-aware follow-up.** Branches such as `beq zero, zero` could be folded and their dead arm removed in a later pass, since this pass only reasons about structure.

---

## 11. Conclusion

The unreachable-code removal pass behaves correctly on the test program. It removes exactly the ten unreachable blocks, including a never-called function placed before `main`, code after a jump, a return, an exit and an indirect jump, and a dead cycle. It keeps the tricky live code: an early live function, code after a non-exit `ecall`, a never-executed branch arm, and an indirect-jump target. It unlinks all dead edges, leaves live blocks unchanged, and the program written from the result contains only the 19 expected instructions with every needed label defined. The output matches the expected result, an independent derivation and an exact rebuild. What remains is mostly about the test: it shares the CFG with the pass, never exercises the imprecise-return case, and cannot show the final program. Closing those gaps would make it a dependable regression test for the passes that run after unreachable-code removal.
