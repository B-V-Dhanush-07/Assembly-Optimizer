# RISC-V Depth-First Search (DFS): Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)
**Stage covered:** Depth-first search over the control-flow graph (`DepthFirstSearch`)
**Files analysed:** `Assembly_DFS.s` (input), `test_DFS.cpp` (test driver), `Result.txt` (output), `DepthFirstSearch.h/.cpp`, `ControlFlowGraph.cpp`, `ExtendedBasicBlockBuilder.cpp`

---

## Executive Summary

A depth-first search (DFS) walks the control-flow graph by always going as deep as possible before backing up. It gives every block two numbers, a **pre** number (when the block is first reached) and a **post** number (when the search is finished with it), and from them the **preorder**, **postorder** and **reverse postorder** lists that later stages such as dominance, loop detection and liveness rely on. For the test program (29 instructions) the earlier stages produced **17 blocks (B0 to B16)** and **20 edges**. **14 blocks are reachable** from the entry block B0 and **3 are not** (B13, B14, B15).

The output was verified three ways: by tracing the search by hand (Section 6), by a separate script that rebuilt the blocks, edges and DFS from the assembly file without using any project code and compared every number with `Result.txt`, and by rebuilding the project and running the test, which reproduced `Result.txt` exactly. **The output is correct.** All 20 edge labels, all three orders, all 17 pre/post pairs and all seven extended-basic-block searches agree.

The test is also stronger than the earlier CFG test: it checks the DFS properties itself and returns a non-zero exit code when one fails. Its weaknesses are that it cannot notice a change in the *order* in which successors are explored, that no **forward** edge occurs in the input (the edges are 14 tree, 3 back, 3 cross, 0 forward), and that deep recursion is untested (Section 9).

---

## 1. Purpose and Overview

The CFG says which block can follow which. A DFS turns that graph into **orderings** and **edge types** that other analyses need. Reverse postorder visits a block after all of its non-loop predecessors, so forward analyses converge in few passes. Back edges, which point to a block still being explored, are exactly the edges that close loops. A block the search never reaches from the entry is dead code. This test checks that `DepthFirstSearch` produces correct numbers and orders in its three modes for a program containing a diamond, two nested loops, a call, an exit and dead code.

![Figure 1: What the test does, from assembly file to printed results and checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to printed results and checks.*

---

## 2. The Test Input

`Assembly_DFS.s` (29 instructions in 105 lines) computes nothing useful; it is shaped to produce every kind of DFS situation. A diamond (`.L_a`, `.L_b`, `.L_c`) and a skip path (`.L_skip`) all meet at `.L_join`. An outer loop contains an inner loop. `.L_done` calls `helper` and then exits with an `ecall`. Three blocks after the exit are never reached.

| Situation in the source | Lines | What the DFS must show |
| :--- | :---: | :--- |
| `beq a0, a1, .L_skip` | 45 | Two successors: the **taken** target `.L_skip` is explored first, then the fall-through `.L_a` |
| `blt a1, a0, .L_c` and `j .L_join` | 49, 53 | `.L_b` and `.L_c` reach `.L_join` after it was already discovered from `.L_skip`: **cross edges** |
| `j .L_inner_header` | 72 | Inner loop **back edge** |
| `j .L_outer_header` | 76 | Outer loop **back edge** |
| `call helper` | 83 | Call edge into `helper`, then a return edge to the next block; the search goes deeper through them |
| `li a7, 93` / `ecall` | 85-86 | Exit: a leaf of the DFS tree |
| `.L_dead1` jumps to `.L_done` | 88-90 | Unreachable block with an edge **into** reachable code (cross edge) |
| `.L_dead2` / `.L_dead3` | 92-98 | Unreachable **cycle** (a back edge inside dead code) |

---

## 3. The Test Driver

`test_DFS.cpp` performs these steps:

1. Choose the input path (first command-line argument, otherwise `tests/test_DFS/Assembly_DFS.s`).
2. Parse the file, build the basic blocks, build the CFG, and compute the set of reachable blocks with its **own** search (so the check does not depend on the class being tested).
3. **`runOverCFG`:** print the three orders and a table of pre/post numbers; label every edge as tree/forward, back or cross from the numbers; check that every block is listed, that the entry comes first, that pre/post equal each block's position in the orders, that no edge has crossing intervals, that reachable blocks come first in reverse postorder, and that every non-back edge goes from an earlier to a later block in reverse postorder.
4. **`runReachability`:** print the orders; check that exactly the reachable blocks are visited, that unreachable blocks keep the number -1, and that its reverse postorder equals the reachable part of the one from step 3.
5. **`runOverEBB`:** build the extended basic blocks and, for each one, run the search; check that it starts at the leader, visits exactly the blocks of that EBB and gives numbers only to them.
6. Print "All DFS checks passed" (or the number of failures) and return 0 or 1.

![Figure 2: How one visit of the search works (left) and the three ways the test starts it (right).](images/fig2_dfs_algorithm.png)

*Figure 2: How one visit of the search works (left) and the three ways the test starts it (right).*

---

## 4. Input to the DFS Stage: Blocks and Edges

The DFS does not read the assembly; it walks the graph built by `ControlFlowGraph`. For this input the basic block builder finds 17 blocks (Figure 3) and the CFG builder joins them with 20 edges (Figure 4). Block B12 has no label: it is the instruction pair right after `call helper`, where execution resumes when `helper` returns.

![Figure 3: The 17 blocks in source order, with the reason each one starts where it does.](images/fig3_blocks_in_source.png)

*Figure 3: The 17 blocks in source order, with the reason each one starts where it does. Red dashed blocks cannot be reached from `main`.*

| Block | Label | Last instruction | Successors, in the order the DFS will try them |
| :---: | :--- | :--- | :--- |
| B0 | `main` | `beq a0, a1, .L_skip` | B10, B1 |
| B1 | `.L_a` | `blt a1, a0, .L_c` | B3, B2 |
| B2 | `.L_b` | `j .L_join` | B4 |
| B3 | `.L_c` | `addi a1, a1, 3` | B4 |
| B4 | `.L_join` | `li t0, 0` | B5 |
| B5 | `.L_outer_header` | `bge t0, a0, .L_done` | B11, B6 |
| B6 | `.L_inner_init` | `li t1, 0` | B7 |
| B7 | `.L_inner_header` | `bge t1, a0, .L_outer_latch` | B9, B8 |
| B8 | `.L_inner_body` | `j .L_inner_header` | B7 |
| B9 | `.L_outer_latch` | `j .L_outer_header` | B5 |
| B10 | `.L_skip` | `j .L_join` | B4 |
| B11 | `.L_done` | `call helper` | B16 |
| B12 | (none) | `ecall` | - |
| B13 | `.L_dead1` | `j .L_done` | B11 |
| B14 | `.L_dead2` | `j .L_dead3` | B15 |
| B15 | `.L_dead3` | `j .L_dead2` | B14 |
| B16 | `helper` | `ret` | B12 |

For a conditional branch the **taken target comes first**, then the fall-through block. That order decides everything the DFS does next.

---

## 5. How `DepthFirstSearch` Works

### 5.1 The numbers

Each block gets two numbers from two separate counters, both starting at 0: **pre** when the block is first reached and **post** when all its successors have been handled. These are not one clock; to read an edge you compare both numbers of both blocks:

| For an edge A → B | Reading the numbers | Kind |
| :--- | :--- | :--- |
| B was discovered from A (or later, below A) | pre(B) > pre(A) and post(B) < post(A) | **tree** (or **forward**) |
| B is A itself (a block that jumps to itself) or an ancestor of A that is still on the stack | B = A, or pre(B) < pre(A) and post(B) > post(A) | **back** (a loop) |
| B was finished before A started | pre(B) < pre(A) and post(B) < post(A) | **cross** |

The remaining combination (B starts after A and finishes after A) cannot happen in a depth-first search; the test reports it as `IMPOSSIBLE`.

### 5.2 The three entry points

| Function | What it does | Unreachable blocks |
| :--- | :--- | :--- |
| `runOverCFG` | Search from the entry, then start again from every block still unvisited, in block order. Reverse postorder lists the reachable blocks first, then the unreachable ones. | Visited **last** and numbered |
| `runReachability` | Search from the entry only. | Never visited; `getPre` and `getPost` return -1 |
| `runOverEBB` | Search from the EBB leader, following a successor only if it is inside the same EBB. | Blocks outside the EBB are never visited |

### 5.3 Why the successor order matters

The search tries successors in the order the CFG stores them. Because the taken target of a branch is stored first, at `beq a0, a1, .L_skip` the search goes down the **skip** path before the fall-through path. That is why `.L_join` (B4) is first reached from `.L_skip` (B10), and why the two edges that come from the "normal" paths, B2 → B4 and B3 → B4, become **cross** edges.

---

## 6. Expected Result (Hand Derivation)

Starting at the entry B0 and always taking the first unvisited successor:

1. **B0** (pre 0) → first successor **B10** (1) → **B4** (2) → **B5** (3).
2. B5's successors are B11 then B6. **B11** (4) → **B16** (5, the call into `helper`) → **B12** (6, the return site). B12 ends with the exit `ecall`, so it has no successors and finishes first: **post 0**. Then B16 finishes (post 1) and B11 finishes (post 2).
3. Back in B5, **B6** (7) → **B7** (8). B7's successors are B9 then B8. **B9** (9) points back to B5, which is still on the stack: a **back edge**. B9 finishes (post 3). **B8** (10) points back to B7: a **back edge**. B8 finishes (post 4), then B7 (5), B6 (6), B5 (7), B4 (8) and B10 (9).
4. Back in B0, the second successor **B1** (11) → **B3** (12), whose successor B4 is already finished: a **cross edge**. B3 finishes (post 10). **B2** (13) → B4 again: a **cross edge**. B2 finishes (post 11), then B1 (12) and B0 (**13**).
5. `dfs(entry)` is finished with 14 blocks visited. `runOverCFG` now starts from the first block still unvisited: **B13** (14) → B11 is already finished: a **cross edge**. B13 finishes (14). Then **B14** (15) → **B15** (16) → B14 is on the stack: a **back edge**. B15 finishes (15), then B14 (16).

This gives the DFS tree below. The depth of the recursion at each step is drawn in Figure 5; the deepest point is 7 blocks (B0 → B10 → B4 → B5 → B11 → B16 → B12).

| Block | Label | Discovered from | Children | pre | post | Reachable |
| :---: | :--- | :---: | :--- | :---: | :---: | :---: |
| B0 | `main` | (root) | B10, B1 | 0 | 13 | yes |
| B1 | `.L_a` | B0 | B3, B2 | 11 | 12 | yes |
| B2 | `.L_b` | B1 | - | 13 | 11 | yes |
| B3 | `.L_c` | B1 | - | 12 | 10 | yes |
| B4 | `.L_join` | B10 | B5 | 2 | 8 | yes |
| B5 | `.L_outer_header` | B4 | B11, B6 | 3 | 7 | yes |
| B6 | `.L_inner_init` | B5 | B7 | 7 | 6 | yes |
| B7 | `.L_inner_header` | B6 | B9, B8 | 8 | 5 | yes |
| B8 | `.L_inner_body` | B7 | - | 10 | 4 | yes |
| B9 | `.L_outer_latch` | B7 | - | 9 | 3 | yes |
| B10 | `.L_skip` | B0 | B4 | 1 | 9 | yes |
| B11 | `.L_done` | B5 | B16 | 4 | 2 | yes |
| B12 | (none) | B16 | - | 6 | 0 | yes |
| B13 | `.L_dead1` | (root) | - | 14 | 14 | **no** |
| B14 | `.L_dead2` | (root) | B15 | 15 | 16 | **no** |
| B15 | `.L_dead3` | B14 | - | 16 | 15 | **no** |
| B16 | `helper` | B11 | B12 | 5 | 1 | yes |

**Preorder:** B0 B10 B4 B5 B11 B16 B12 B6 B7 B9 B8 B1 B3 B2 B13 B14 B15
**Postorder:** B12 B16 B11 B9 B8 B7 B6 B5 B4 B10 B3 B2 B1 B0 B13 B15 B14
**Reverse postorder:** B0 B1 B2 B3 B10 B4 B5 B6 B7 B8 B9 B11 B16 B12 B14 B15 B13
(the first 14 entries of the reverse postorder are the reachable blocks.)

![Figure 4: The control-flow graph with each block's pre/post numbers. Red edges are back edges, blue dashed edges are cross edges, black edges are tree edges; dashed red blocks are unreachable.](images/fig4_cfg_dfs.png)

*Figure 4: The control-flow graph with each block's pre/post numbers. Red edges are back edges, blue dashed edges are cross edges, black edges are tree edges; dashed red blocks are unreachable.*

![Figure 5: Depth of the recursion during runOverCFG. Each green circle is a block being entered, each purple square a block being finished.](images/fig5_dfs_trace.png)

*Figure 5: Depth of the recursion during `runOverCFG`. Each green circle is a block being entered, each purple square a block being finished. The dashed line marks the end of `dfs(entry)`; what follows is the unreachable code.*

---

## 7. Reading the Output

`Result.txt` has four parts, one for each mode of the search.

```text
---------- runOverCFG ----------
Preorder         : B0 B10 B4 B5 B11 B16 B12 B6 B7 B9 B8 B1 B3 B2 B13 B14 B15
Postorder        : B12 B16 B11 B9 B8 B7 B6 B5 B4 B10 B3 B2 B1 B0 B13 B15 B14
Reverse postorder: B0 B1 B2 B3 B10 B4 B5 B6 B7 B8 B9 B11 B16 B12 B14 B15 B13

Block                              pre  post  reachable
B0 (main)                            0    13  yes
B13 (.L_dead1)                      14    14  NO
```

- **Preorder** is the order blocks were first reached; **postorder** is the order they were finished.
- **Reverse postorder** is the postorder backwards, with the reachable blocks first. For the reachable part it starts at the entry and puts every block after the blocks that lead to it, except across back edges.
- The **table** shows each block's pre and post number and whether it is reachable from the entry.
- Each line of the **Edges** list names an edge and its kind (`tree/forward`, `back` or `cross`).
- `runReachability` prints the same three lists for the 14 reachable blocks only.
- `runOverEBB` prints the three lists for each extended basic block (Figure 7).
- The last line, **All DFS checks passed.**, means none of the test's own checks failed.

---

## 8. Result Analysis

### 8.1 Edge-by-edge comparison

Every edge was classified by hand (Section 6) and by the independent script. The test's `tree/forward` label covers two kinds; the script shows all 14 of them are **tree** edges and that **no forward edge exists** in this program.

| Edge | Kind | Reason | In output? | Expected? |
| :--- | :--- | :--- | :---: | :---: |
| B0 → B10 | tree | B10 was first discovered from B0 | Yes | Yes |
| B0 → B1 | tree | B1 was first discovered from B0 | Yes | Yes |
| B1 → B3 | tree | B3 was first discovered from B1 | Yes | Yes |
| B1 → B2 | tree | B2 was first discovered from B1 | Yes | Yes |
| B2 → B4 | **cross** | B4 had already finished when B2 looked at it | Yes | Yes |
| B3 → B4 | **cross** | B4 had already finished when B3 looked at it | Yes | Yes |
| B4 → B5 | tree | B5 was first discovered from B4 | Yes | Yes |
| B5 → B11 | tree | B11 was first discovered from B5 | Yes | Yes |
| B5 → B6 | tree | B6 was first discovered from B5 | Yes | Yes |
| B6 → B7 | tree | B7 was first discovered from B6 | Yes | Yes |
| B7 → B9 | tree | B9 was first discovered from B7 | Yes | Yes |
| B7 → B8 | tree | B8 was first discovered from B7 | Yes | Yes |
| B8 → B7 | **back** | B7 is still on the stack (an ancestor of B8) | Yes | Yes |
| B9 → B5 | **back** | B5 is still on the stack (an ancestor of B9) | Yes | Yes |
| B10 → B4 | tree | B4 was first discovered from B10 | Yes | Yes |
| B11 → B16 | tree | B16 was first discovered from B11 | Yes | Yes |
| B13 → B11 | **cross** | B11 had already finished when B13 looked at it | Yes | Yes |
| B14 → B15 | tree | B15 was first discovered from B14 | Yes | Yes |
| B15 → B14 | **back** | B14 is still on the stack (an ancestor of B15) | Yes | Yes |
| B16 → B12 | tree | B12 was first discovered from B16 | Yes | Yes |

All 20 edges match. The totals are 14 tree, 3 back, 3 cross and 0 forward.

![Figure 6: pre, post and reverse-postorder position of every block. Red background marks the unreachable blocks.](images/fig6_numbers_per_block.png)

*Figure 6: pre, post and reverse-postorder position of every block. Red background marks the unreachable blocks.*

### 8.2 Interesting cases handled correctly

- **Taken branch first.** The search leaves B0 through B10 (`.L_skip`) before B1 (`.L_a`), so the two normal paths into `.L_join` become cross edges.
- **Join point.** B4 has three predecessors (B2, B3, B10). In reverse postorder all three come before it (positions 2, 3 and 4 against B4 at 5), as they must.
- **Two loops.** The inner back edge B8 → B7 and the outer back edge B9 → B5 are both found, and B7 finishes (post 5) before B5 (post 7), as nested loops require.
- **Call and return.** The search enters `helper` (B16) through the call edge and reaches the return site B12 through the `ret` edge, so B12 is reached at recursion depth 7, the deepest the search goes (B9 and B8 reach it too).
- **Exit ecall.** B12 ends with `li a7, 93; ecall`, which the CFG treats as the end of the program, so it is a leaf and finishes first (post 0).
- **Dead code placed last.** `runOverCFG` numbers the three unreachable blocks after all reachable ones (pre 14-16) and puts them last in reverse postorder (B14 B15 B13). `runReachability` leaves them at -1.
- **Dead code that jumps into live code.** B13 → B11 is a cross edge. It does not make B13 reachable, because reachability is counted from the entry only.
- **Dead cycle.** B14 ↔ B15 is a loop with no way in; B15 → B14 is correctly labelled a back edge.
- **Reachability agrees across modes.** The reachable part of the reverse postorder from `runOverCFG` equals the one from `runReachability`.

### 8.3 Reverse postorder, block by block

| Position | Block |
| :--- | :--- |
| 0 | B0 |
| 1 | B1 |
| 2 | B2 |
| 3 | B3 |
| 4 | B10 |
| 5 | B4 |
| 6 | B5 |
| 7 | B6 |
| 8 | B7 |
| 9 | B8 |
| 10 | B9 |
| 11 | B11 |
| 12 | B16 |
| 13 | B12 |
| 14 | B14 |
| 15 | B15 |
| 16 | B13 |

### 8.4 The extended basic blocks

An extended basic block (EBB) is a leader plus the blocks below it that have exactly one predecessor. Seven EBBs exist. `runOverEBB` stays inside each one and visits exactly its blocks.

| EBB | Leader | Blocks | Preorder | Reverse postorder |
| :---: | :--- | :--- | :--- | :--- |
| 0 | B0 (0 preds) | B0 B1 B2 B3 B10 | B0 B10 B1 B3 B2 | B10 B3 B2 B1 B0 |
| 1 | B4 (3 preds) | B4 | B4 | B4 |
| 2 | B5 (2 preds) | B5 B6 | B5 B6 | B6 B5 |
| 3 | B7 (2 preds) | B7 B8 B9 | B7 B9 B8 | B9 B8 B7 |
| 4 | B11 (2 preds) | B11 B12 B16 | B11 B16 B12 | B12 B16 B11 |
| 5 | B13 (0 preds) | B13 | B13 | B13 |
| 6 | B14 (1 pred) | B14 B15 | B14 B15 | B15 B14 |

![Figure 7: The seven EBBs. Solid edges stay inside an EBB; dashed grey edges leave it and are ignored by runOverEBB.](images/fig7_ebb_dfs.png)

*Figure 7: The seven EBBs. Solid edges stay inside an EBB; dashed grey edges leave it and are ignored by `runOverEBB`.*

One case deserves a note. B14 and B15 each have exactly one predecessor (each other), so by the "not exactly one predecessor" rule neither would be a leader, and nothing would cover them. The EBB builder's last step promotes the first uncovered block (B14) to a leader, which gives EBB 6. The script had to model this step to agree with the C++ output, which confirms it is deliberate behaviour and works.

---

## 9. What This Test Does and Does Not Prove

**What it proves:** for a program with a diamond, nested loops, a call, an exit and dead code, `DepthFirstSearch` numbers every block consistently, finds all loop-closing edges, produces a correct reverse postorder, keeps unreachable code last (or unvisited), and restricts the EBB search to one EBB.

After the self-loop fix described in item 4, the test passes on all 17 assembly files in the project's tests folder, not only on `Assembly_DFS.s`.

**What the test does not check:**

1. **The order of exploration.** Every check is a *property* of a valid DFS (numbering matches the lists, intervals nest, reverse postorder respects edges). A search that tried successors in the opposite order would also satisfy all of them and the test would still print "All DFS checks passed". The exact orders appear only in the `.s` comment and in this report; nothing compares them automatically.
2. **Forward edges.** The input has none, so the case "B already finished and is a descendant of A" never occurs. The test also prints one label, `tree/forward`, for both kinds, so it could not tell them apart.
3. **Deep recursion.** `dfs` calls itself once per level. The deepest point here is 7. A long straight-line chain of thousands of blocks has not been tried, and could in principle exhaust the call stack.
4. **A block that jumps to itself.** The default input has none, so the self-loop case is not part of this report's results. (Running the test on `Assembly_LU.s`, which has such blocks, showed that the first version of the driver labelled a self-loop `IMPOSSIBLE` and failed its reverse-postorder check. That was a defect in the driver, not in `DepthFirstSearch`, which numbered those blocks correctly. The driver now treats a block that jumps to itself as a back edge.)
5. **Entry cases.** The entry is always `main` and always the first block. Programs that start with `_start`, put functions before `main`, or have an empty CFG are not covered.
6. **Reachability lives in the test.** The test computes reachability itself (a good independent check), but the `DepthFirstSearch` class does not offer it as a function other passes could call.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Compare against stored expected orders.** Keep the preorder, postorder and reverse postorder from this report in a file and make the test fail when they differ. This catches changes in successor order, which the present checks cannot.
2. **Add a forward edge.** A block whose first successor leads to its second successor, for example a branch whose taken path runs through the fall-through block, creates an edge to an already-finished descendant. Let the test print `forward` separately from `tree`.
3. **Add a single-block loop to the default input.** One block ending in a jump to its own label would keep the self-loop case covered by this test; today it is covered only when the test is run on other files.
4. **Add a stress input.** A generated file with a few thousand chained blocks would show whether the recursive search is safe; if it is not, an explicit stack avoids the limit.
5. **Add entry-selection inputs.** Include a file with `_start`, a file with functions before `main`, and an empty file.
6. **Let the class report reachability.** The set of blocks found by the first search from the entry is already computed inside `runOverCFG`; exposing it would remove the duplicate search in the test and in later passes.

---

## 11. Conclusion

`DepthFirstSearch` behaves correctly on the test program. The 17 pre/post pairs, the three orders in each of the three modes, the 20 edge classifications and the seven EBB searches all agree with a hand trace and with an independent re-computation, and the project's own test passes with exit code 0. Compared with the CFG test, the DFS test is a real regression check, because it fails automatically when a property is broken. Its remaining weakness is that it never compares against fixed expected orders and that its input contains no forward edge, no self-loop and no deep chain. Adding the expected orders, a forward edge and a long-chain input would make it a dependable safety net for dominance, loop detection, liveness and the optimization passes that build on the search.
