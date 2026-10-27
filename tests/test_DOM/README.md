# RISC-V Dominance Builder: Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Dominators and immediate dominators (`DominanceBuilder`, `Dominance`)  
**Files analysed:** `Assembly_DOM.s` (input), `test_DOM.cpp` (test driver), `Result_02959e.txt` (output), `DominanceBuilder.h/.cpp`, `Dominance.h/.cpp`, `DepthFirstSearch.h`, `ControlFlowGraph.cpp`, `BasicBlockBuilder.cpp`

---

## Executive Summary

Block A **dominates** block B when every path from the entry block to B passes through A. The **immediate dominator** (idom) of B is the closest block that strictly dominates it, and the idom links form the **dominator tree**. Dominance is the foundation for finding loops (a back edge is an edge whose target dominates its source) and for the optimizations that depend on loops.

The test program (134 lines, 40 instructions) produces **24 basic blocks and 32 CFG edges**. Of the 24 blocks, **21 are reachable** and **3 are unreachable** (B18, B19, B20). The dominance builder computed a dominator set and an idom for each reachable block (107 dominator pairs in total, dominator tree depth 7), found **2 back edges** (B7 → B4 and B16 → B21), and the test detected **1 retreating edge that is not a back edge** (an irreducible region).

The output was verified three ways. First, it matches the expected idom table written in the header comment of `Assembly_DOM.s`. Second, a separate script that did not use the project's code computed dominators two different ways from edges derived by hand (from the definition, and by iterating to a fixed point), and both agreed with the output. Third, rebuilding the project and running the test reproduced `Result_02959e.txt` exactly. **The output is correct.**

This is the strongest test so far: it contains its own independent oracle, checks mathematical properties of the result, cross-checks against the depth-first search, and compares with a fixed expected table. Its remaining weaknesses are small and are listed in Section 9. One point deserves attention in later stages: the "back edge" B16 → B21 is not a real loop but an artefact of how a function called twice is represented in the graph (Section 8.3).

---

## 1. Purpose and Overview

Many optimizations need to know "does this block always run before that one?". Dominance answers exactly that question:

- **Loop detection.** A loop is found from a back edge whose target (the loop header) dominates its source. Loop-invariant code motion, loop unrolling and similar passes build on this.
- **Safe code movement.** Code can be hoisted into a block only if that block dominates every use.
- **Analyses that follow the structure of the program**, such as placing merge points when converting to SSA form.

![Figure 1: What the test does, from assembly file to dominance results and checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to dominance results and checks.*

---

## 2. The Test Input

`Assembly_DOM.s` is designed so that every difficult dominance situation appears once. Its header comment lists nine cases and gives the full expected idom table.

| # | Case | Where in the source | What the test checks |
| :---: | :--- | :--- | :--- |
| 1 | Diamond and join | `.L_if_then`, `.L_if_else`, `.L_if_join` | Neither arm dominates the join; the join's idom is the branch block |
| 2 | Dead code jumping into live code | `.L_dead_a` jumps to `.L_if_join` | An unreachable predecessor must not weaken any dominator set |
| 3 | Natural loop | `.L_loop_header` ... `.L_loop_latch` | The header dominates the body, latch and exit |
| 4 | Loop with a break | `.L_loop_break`, `.L_after_loop` | A block with two predecessors at different depths gets the loop header as idom |
| 5 | Irreducible region | `.L_irr_a` and `.L_irr_b` | Either can be entered directly, so neither dominates the other |
| 6 | Function called twice | `helper`, two `call helper` | The second call site is reachable only through the callee |
| 7 | Function with two `ret` | `.L_helper_pos`, `.L_helper_zero` | The return sites have two predecessors inside the callee |
| 8 | Unreachable blocks, including a dead cycle | `.L_dead_a`, `.L_dead_b`, `.L_dead_c` | No dominators and no idom |
| 9 | Exit `ecall` | line 107-108 | Ends the program, no outgoing edges |

---

## 3. The Test Driver

`test_DOM.cpp` is far more than a printing program. Its steps are:

1. Parse the file, build the basic blocks and the CFG.
2. Run `DominanceBuilder::build()` (the code being tested).
3. **Build an independent oracle** that does not use data-flow iteration. It uses the definition: A dominates B when A equals B, or when B can no longer be reached from the entry once A is removed from the graph. From these dominator sets it also derives the idom of every block (the strict dominator that every other strict dominator also dominates).
4. Print a table with every block, its idom and its dominators.
5. **Compare with the oracle**: for every reachable block the dominator set and idom must be identical to the oracle's. For unreachable blocks the test requires an empty dominator set and no idom.
6. **Check mathematical properties**: the entry is dominated only by itself and has no idom; every block dominates itself and is dominated by the entry; dominance is antisymmetric and transitive; each idom is a strict dominator.
7. **Print the dominator tree** and check that it contains exactly the reachable blocks.
8. **Find back edges** (edges whose target dominates the source) and cross-check with a depth-first search: every back edge must also be a DFS retreating edge. Edges that are retreating but whose target does not dominate the source are counted as signs of irreducible control flow.
9. For the default input only, compare every idom with a **fixed expected table** and require exactly three unreachable blocks (B18, B19, B20), 2 back edges and 1 retreating non-back edge.
10. Count failures. If there are none, print "All dominance checks passed." Otherwise print each failure and return 1.

---

## 4. Input to the Dominance Stage: Blocks and Edges

Dominance is computed on the CFG from the earlier stages (see the basic-block and CFG reports). The 24 blocks and 32 edges are:

| Block | Label | Lines | Successors | Predecessors | Reachable |
| :---: | :--- | :---: | :--- | :--- | :---: |
| B0 | `main` | 48-50 | B2, B1 | none (entry) | yes |
| B1 | `.L_if_then` | 53-54 | B3 | B0 | yes |
| B2 | `.L_if_else` | 57 | B3 | B0 | yes |
| B3 | `.L_if_join` | 60 | B4 | B1, B2, **B18** | yes |
| B4 | `.L_loop_header` | 63 | B9, B5 | B3, B7 | yes |
| B5 | `.L_loop_body` | 66-67 | B8, B6 | B4 | yes |
| B6 | `.L_loop_work` | 70 | B7 | B5 | yes |
| B7 | `.L_loop_latch` | 73-74 | B4 | B6 | yes |
| B8 | `.L_loop_break` | 77-78 | B10 | B5 | yes |
| B9 | `.L_loop_exit` | 81 | B10 | B4 | yes |
| B10 | `.L_after_loop` | 84 | B11 | B8, B9 | yes |
| B11 | `.L_irr_entry` | 87 | B14, B12 | B10 | yes |
| B12 | `.L_irr_a` | 90-91 | B14, B13 | B11, B14 | yes |
| B13 | `.L_irr_a_out` | 94 | B15 | B12 | yes |
| B14 | `.L_irr_b` | 97-98 | B12, B15 | B11, B12 | yes |
| B15 | `.L_irr_done` | 101 | B21 | B13, B14 | yes |
| B16 | (return site 1) | 103-104 | B21 | B22, B23 | yes |
| B17 | (return site 2) | 106-108 | none | B22, B23 | yes |
| B18 | `.L_dead_a` | 111-112 | B3 | none | **no** |
| B19 | `.L_dead_b` | 115-116 | B20 | B20 | **no** |
| B20 | `.L_dead_c` | 119-120 | B19 | B19 | **no** |
| B21 | `helper` | 126 | B23, B22 | B15, B16 | yes |
| B22 | `.L_helper_pos` | 129-130 | B16, B17 | B21 | yes |
| B23 | `.L_helper_zero` | 133-134 | B16, B17 | B21 | yes |

Two features of the CFG matter for dominance and are explained in the CFG report: a `call` has an edge to the callee but no fall-through edge, and a `ret` has an edge to every return site, because the graph does not remember which call is active. That is why both `ret` blocks (B22, B23) lead to both return sites (B16, B17).

![Figure 2: The control-flow graph grouped by the case each region tests. The red edges are back edges, the orange edge is retreating but not a back edge, dashed blue is a call, dotted purple is a return, and dashed grey blocks are unreachable.](images/fig3_cfg_regions.png)

*Figure 2: The control-flow graph grouped by the case each region tests. Red edges are back edges, the orange edge is retreating but not a back edge, dashed blue is a call, dotted purple is a return, and dashed grey blocks are unreachable.*

---

## 5. How the Dominance Builder Works

![Figure 3: The steps of DominanceBuilder::build().](images/fig2_dominance_algorithm.png)

*Figure 3: The steps of `DominanceBuilder::build()`.*

**Step 0: find the reachable blocks.** A depth-first search from the entry collects the reachable blocks in reverse postorder. Dominance is only defined for blocks the entry can reach, so unreachable blocks are left out of everything that follows.

**Step 1: start from the most optimistic guess.** The entry's dominator set is just itself. Every other reachable block starts with *all* reachable blocks as dominators.

**Step 2: shrink the sets until nothing changes.** For each reachable block n other than the entry, in reverse postorder, the new dominator set is {n} plus the **intersection** of the dominator sets of all its predecessors. Predecessors that the entry cannot reach are ignored. The sweep repeats until a full sweep changes nothing. In my own re-implementation on this input, the sets settled after one changing sweep and one confirming sweep, because reverse postorder visits predecessors before their successors. (The project's code was not instrumented, so this count is a cross-check, not a measurement of the project.)

**Step 3: pick the immediate dominator.** For block n, take its strict dominators (its set without n itself). Remove every member that is also a dominator of another member. Exactly one member is left, and it is the idom. The entry has no idom.

Blocks that were never reached keep an empty dominator set and no idom.

---

## 6. Expected Result (Hand Derivation)

Working from the CFG in Section 4:

| Block | idom | Reason |
| :---: | :---: | :--- |
| B0 | none | Entry |
| B1, B2 | B0 | Each has the single predecessor B0 |
| B3 | B0 | Predecessors B1 and B2 share only B0; the unreachable B18 is ignored |
| B4 | B3 | Predecessors B3 and B7; B7 is reached only through B4, so the common dominator is B3 |
| B5 | B4 | Single predecessor B4 |
| B6 | B5 | Single predecessor B5 |
| B7 | B6 | Single predecessor B6 |
| B8 | B5 | Single predecessor B5 |
| B9 | B4 | Single predecessor B4 |
| B10 | B4 | Predecessors B8 (inside the loop) and B9 (the loop exit) share only B4 and above |
| B11 | B10 | Single predecessor B10 |
| B12 | B11 | Predecessors B11 and B14, but B14 can only be reached through B11 first |
| B13 | B12 | Single predecessor B12 |
| B14 | B11 | Can be entered directly from B11, not only through B12 |
| B15 | B11 | Predecessors B13 (via B12) and B14 share only B11 and above |
| B21 | B15 | Predecessors B15 and B16, but B16 is reachable only through B21 |
| B16, B17 | B21 | Both are reached only through B22 or B23, which are reached only through B21 |
| B22, B23 | B21 | Single predecessor B21 |

These agree with the expected table in the source file's header comment. Unreachable B18, B19, B20 have no dominators and no idom.

![Figure 4: The dominator tree. Dashed red arrows are back edges; the dashed orange arrow is the retreating edge that is not a back edge.](images/fig4_dominator_tree.png)

*Figure 4: The dominator tree (idom links). Dashed red arrows are back edges; the dashed orange arrow is the retreating edge that is not a back edge.*

![Figure 5: The full dominance relation as a matrix.](images/fig5_dominance_matrix.png)

*Figure 5: The full dominance relation. A dark cell means the block in the column dominates the block in the row. There are 107 such pairs, and the three unreachable rows are empty.*

---

## 7. Reading the Output

`Result_02959e.txt` has five parts.

1. **Header:** 24 blocks, entry B0, 21 reachable.
2. **Table:** one row per block, with its idom and its complete set of dominators. A row such as `B7 (.L_loop_latch)  B6  B0 B3 B4 B5 B6 B7` means B7's closest dominator is B6, and every path to B7 passes through B0, B3, B4, B5 and B6. Unreachable blocks are shown as `-   - (unreachable)`.
3. **Dominator tree:** each level of indentation is one idom link, so B21 (`helper`) appears under B15, and B16, B17, B22, B23 appear under B21.
4. **Back edges:** edges whose target dominates their source (B7 → B4 and B16 → B21), then a count of retreating edges whose target does not dominate their source (1). Only the count is printed, not which edge it is (it is B12 → B14, as the source file's comment states).
5. **Verdict:** "Expected idom table checked for the default input." and "All dominance checks passed."

---

## 8. Result Analysis

### 8.1 Block-by-block comparison

| Block | Label | idom in output | Expected idom | Dominators in output | Match |
| :---: | :--- | :---: | :---: | :---: | :---: |
| B0 | `main` | none | none | 1 | Yes |
| B1 | `.L_if_then` | B0 | B0 | 2 | Yes |
| B2 | `.L_if_else` | B0 | B0 | 2 | Yes |
| B3 | `.L_if_join` | B0 | B0 | 2 | Yes |
| B4 | `.L_loop_header` | B3 | B3 | 3 | Yes |
| B5 | `.L_loop_body` | B4 | B4 | 4 | Yes |
| B6 | `.L_loop_work` | B5 | B5 | 5 | Yes |
| B7 | `.L_loop_latch` | B6 | B6 | 6 | Yes |
| B8 | `.L_loop_break` | B5 | B5 | 5 | Yes |
| B9 | `.L_loop_exit` | B4 | B4 | 4 | Yes |
| B10 | `.L_after_loop` | B4 | B4 | 4 | Yes |
| B11 | `.L_irr_entry` | B10 | B10 | 5 | Yes |
| B12 | `.L_irr_a` | B11 | B11 | 6 | Yes |
| B13 | `.L_irr_a_out` | B12 | B12 | 7 | Yes |
| B14 | `.L_irr_b` | B11 | B11 | 6 | Yes |
| B15 | `.L_irr_done` | B11 | B11 | 6 | Yes |
| B16 | (return site 1) | B21 | B21 | 8 | Yes |
| B17 | (return site 2) | B21 | B21 | 8 | Yes |
| B21 | `helper` | B15 | B15 | 7 | Yes |
| B22 | `.L_helper_pos` | B21 | B21 | 8 | Yes |
| B23 | `.L_helper_zero` | B21 | B21 | 8 | Yes |

All 21 reachable blocks match, and the dominator-set sizes add up to 107, the same total as the independent calculation. B18, B19 and B20 correctly have empty sets and no idom.

### 8.2 Interesting cases handled correctly

- **Dead code that jumps into live code.** B3 has three CFG predecessors: B1, B2 and the unreachable B18. If B18's empty dominator set were included in the intersection, B3 would be left with only itself as a dominator. The builder ignores unreachable predecessors, so B3 keeps idom B0.
- **A diamond.** B1 and B2 each have idom B0, and the join B3 also has idom B0, because neither arm dominates it.
- **A natural loop.** The header B4 dominates the body (B5, B6, B7, B8), the exit (B9) and the code after the loop (B10).
- **A loop with a break.** B10 can be reached from B8 (inside the loop) and from B9 (the loop exit). The only block common to both paths is the header B4, so idom(B10) = B4 rather than something inside the loop.
- **The back edge B7 → B4.** Its target B4 dominates B7, so it is a back edge and forms a loop.
- **An irreducible region.** See below.
- **A function called twice.** See below.
- **A dead cycle.** B19 and B20 jump to each other but nothing reaches them, so they stay out of the dominator tree entirely.

![Figure 6: The irreducible region.](images/fig6_irreducible.png)

*Figure 6: The irreducible region. B12 and B14 can each be entered directly from B11, so neither dominates the other.*

**The irreducible region.** In a normal loop there is one entry, the header. Here the cycle B12 ↔ B14 has two entries from B11 (the fall-through to B12 and the taken branch to B14). Because there is a path to B14 that never visits B12, B12 does not dominate B14, and idom(B14) = B11, not B12. In the depth-first search the edge B12 → B14 goes back to a block that is still being explored (a *retreating* edge), but B14 does not dominate B12, so it is not a back edge. This is what the test counts as one case of irreducible control flow. A loop detector that only follows back edges will not report a loop here.

![Figure 7: The function called twice.](images/fig7_helper_calls.png)

*Figure 7: The function called twice, and why B16 → B21 appears as a back edge.*

### 8.3 The B16 → B21 "back edge" is not a real loop

`helper` is called twice in a row: first from B15, then from B16. The CFG joins every `ret` to every return site, so B22 and B23 lead to both B16 and B17. Seen from the graph alone, there is a path B21 → B22 → B16 → B21, a cycle whose header B21 dominates B16. The dominance builder correctly reports B16 → B21 as a back edge, because by the definition it is one.

In the running program this is **not** a loop: the second call happens once, after the first call returns. The cycle appears only because the graph does not distinguish the two call sites. The source file's comment states this on purpose ("the second call site is only reachable through helper"). The practical consequence is for the next stage: a loop detector built on these back edges will see a loop with header B21 and body B21, B22, B23, B16. Passes that move or unroll loop code should know that this "loop" comes from the call/return representation and is not real iteration (Section 10).

---

## 9. What This Test Does and Does Not Prove

**What it proves:** the dominator sets and immediate dominators are correct for every reachable block of a program that contains a diamond, a loop with a break, an irreducible region, a function called twice, and dead code that jumps into live code. Four separate lines of evidence agree: the project's output, an oracle built from the definition (inside the test), the fixed expected table, and my own independent calculation. Mathematical properties (antisymmetry, transitivity, idom is a strict dominator, tree covers exactly the reachable blocks) and the link to depth-first-search numbering also hold.

**Weaknesses and limits:**

1. **A shared CFG.** The oracle and the builder both read the same successor and predecessor lists. A mistake in the CFG itself would pass through unnoticed, because both would be computing dominance on the same wrong graph. (The CFG was checked separately in its own report.)
2. **The expected table applies only to the default input.** If another file is passed on the command line, the oracle and property checks still run, but the fixed table and the "exactly 3 unreachable / 2 back edges / 1 retreating edge" checks are skipped.
3. **The "COMPLETED" banner is printed even on failure.** When a check fails, the error goes to the error stream, the line "N dominance check(s) failed." is printed, and the program returns 1, but the final "DOMINANCE TEST COMPLETED" banner still appears. The reliable signs of success are the line "All dominance checks passed." and exit code 0.
4. **The irreducible edge is not named.** Only the count (1) is printed, not which edge it is. The identity (B12 → B14) is checked only through the count.
5. **Narrow input variety.** There is no single-block program, no self-loop, no nested loop, no loop at the entry block, no recursion, and no program that is entirely unreachable apart from the entry.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Print the irreducible edge itself**, not only how many there are, and label call-return back edges separately from ordinary loop back edges, so the output tells the reader which is which.
2. **Make the banner honest.** Print a "FAILED" banner instead of "COMPLETED" when any check fails, so a quick glance at the output is enough.
3. **Move the expected results into a data file** that sits next to each input, so the fixed idom check also runs for other input files.
4. **Add more inputs:** nested loops, a self-loop, a loop whose header is the entry block, a single-block program, a program with only unreachable code after the entry, a function called three times, a recursive function, and an irreducible region with three entries.
5. **Check the CFG on its own** (each successor edge matches a predecessor edge, and the edge list matches an expected list) so that the oracle is not trusting an unchecked graph.
6. **Decide how loop detection treats call and return edges.** The "loop" B21, B22, B23, B16 comes from the way a function called twice is represented. Before loop invariant code motion or loop unrolling use these back edges, either ignore edges that come from calls and returns when finding loops, or flag such loops so the passes do not transform them.

---

## 11. Conclusion

The dominance builder behaves correctly on the test program. Every one of the 21 reachable blocks gets the right immediate dominator and the right set of dominators, the unreachable blocks are correctly left out, the unreachable predecessor B18 does not weaken B3, and the irreducible region is handled correctly (B14's idom is B11, and B12 → B14 is retreating but not a back edge). The test is self-checking and much more rigorous than the earlier ones, and its output matches both the expected table and an independent recomputation. The two things to carry forward are small: the test's "COMPLETED" banner should reflect failures, and the B16 → B21 back edge is an artefact of how a function called twice is modelled, which the loop-based passes that follow should account for.
