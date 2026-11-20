# RISC-V Natural Loop Detection: Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Back edges and natural loops (`Natural_Loopdetection`)  
**Files analysed:** `Assembly_NLD.s` (input), `test_NLD.cpp` (test driver), `Result_1.txt` (output), `Natural_Loopdetection.h/.cpp`, `DominanceBuilder.h/.cpp`, `Dominance.h/.cpp`, `ControlFlowGraph.cpp`, `PassManager.cpp`, `Loop_Invariant_Motion.cpp`, `Loop_Unrolling.cpp`

---

## Executive Summary

A **back edge** is a CFG edge n → h where h dominates n (every path from the entry to n passes through h). The **natural loop** of a back edge is h plus every block that can reach n without passing through h. Back edges that share a header are merged into one loop. Loop-invariant code motion and loop unrolling both start from this list of loops.

The test program (144 lines, 55 instructions) produces **38 basic blocks and 52 CFG edges**, and all 38 blocks are reachable from `main`. The detector found **10 back edges** and **9 natural loops** (the two back edges of case N4 share one header and become one loop). 23 blocks belong to at least one loop and 15 belong to none. The program also contains one irreducible cycle (case N7), which has no back edge and correctly produces no loop.

The output was verified four ways. First, it matches the nine `EXPECT_LOOP` lines and the `EXPECT_NO_LOOP` line written in `Assembly_NLD.s`. Second, a separate Python script that did not use the project's code rebuilt the graph from the assembly, computed dominators from the definition (a block h dominates n when n cannot be reached once h is removed) and got the same 10 back edges and 9 loops, block for block. Third, I rebuilt the project and ran the test, and the output is byte-for-byte identical to `Result_1.txt`. Fourth, I ran the real detector on five small inputs of my own. **The output for this test is correct.**

The test is strong: it has its own independent reference (no `DominanceBuilder`), nine structural properties for every loop, and a repeat-run check. My extra inputs also found two behaviours that this input does not exercise, both described in Section 8.3. **First,** the detector's backward walk does not skip unreachable predecessors, so a dead block that jumps into a loop is pulled into it. The older copy of this test in the code base fails 4 checks for exactly this reason, and the current input simply no longer contains such a case. **Second,** a function called twice in a row is reported as a loop, because the CFG joins every `ret` to every return site. The two loop passes that use the detector (`Loop_Invariant_Motion`, `Loop_Unrolling`) already refuse any loop that contains a call, so this is harmless today, but it is worth knowing.

---

## 1. Purpose and Overview

Most of the time in a program is spent in loops, so loop optimizations pay off the most, and they all need to know exactly which blocks form a loop:

- **Loop-invariant code motion** moves a computation that gives the same result on every iteration out of the loop, into a block placed before the header.
- **Loop unrolling** copies the body of a small loop with a known number of iterations.
- Both must know the **header** (the single entry), the **body** (which blocks are inside) and the **back edges** (where the next iteration starts).

![Figure 1: What the test does, from assembly file to loop results and checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to loop results and checks.*

---

## 2. The Test Input

`Assembly_NLD.s` is a chain of nine small cases. Each case exits by jumping to the head of the next one. The header comment explains the `EXPECT` lines that the test reads, and each case carries its own expectation right above it.

| # | Case | Labels | What the test checks |
| :---: | :--- | :--- | :--- |
| N1 | While loop | `n01_head`, `n01_body` | The test is at the top and the body jumps back. The loop is the header and the body only |
| N2 | Do-while, one block | `n02_loop` | A block that branches to itself is a loop of one block |
| N3 | Nested loops | `n03_outer`, `n03_inner`, `n03_ibody`, `n03_olatch` | Two loops, one inside the other: the outer loop must contain every block of the inner one |
| N4 | Two back edges, one header | `n04_head`, `n04_a`, `n04_b` | A "continue" gives two back edges to one header, and they must become **one** merged loop |
| N5 | Loop with if/else | `n05_cond`, `n05_then`, `n05_else`, `n05_latch` | Both arms of a diamond inside the loop belong to it |
| N6 | Loop with a break | `n06_body`, `n06_latch`, `n06_exit` | The block that the break jumps to stays outside the loop |
| N7 | Irreducible cycle | `n07_a`, `n07_b` | A cycle with two entries has no back edge, so there is **no** loop |
| N8 | Loop that calls a function | `n08_call`, `n08_func`, `n08_after` | The callee is entered from the loop and returns into it, so it is part of the loop |
| N9 | Infinite loop | `n09_spin` | A block that jumps to itself with no exit is a loop of one block |

Two blocks sit outside the cases: `main` (sets four registers and jumps to N1) and `n12_end` (the final `ret`).

---

## 3. The Test Driver

`test_NLD.cpp` is much more than a printing program. Its steps are:

1. Parse the file, build the basic blocks, the CFG, and the dominance information with the project's `DominanceBuilder`. Run `Natural_Loopdetection::detect()` (the code being tested).
2. Print the number of blocks, back edges and loops, then every loop as `header: blocks (back edge: ...)`. Blocks are named by their first label.
3. **Check against the file's `EXPECT` lines.** For every `EXPECT_LOOP` the loop must exist and have exactly the listed blocks and back edges. No loop may be reported that the file does not list, and no block of an `EXPECT_NO_LOOP` line may be in any loop.
4. **Check against a separate reference** that does not use `DominanceBuilder`. It computes dominance straight from the definition (h dominates n when n is unreachable from the entry once h is removed), takes the back edges as the edges n → h where h dominates n, and builds each loop as h plus every reachable block that reaches a back-edge source without passing through h. The detector's back-edge set, loop count and every loop's blocks must equal the reference's.
5. **Check nine properties of every loop:** each header appears in one loop only; the loop contains its header; every back edge goes to that header, starts inside the loop, and is a real CFG edge; every block is reachable; the header dominates every block; no block except the header can be entered from outside the loop; and the loops' back edges add up to `getBackEdges()`.
6. **Run `detect()` a second time** and require the same loops and back edges.
7. Print "All natural-loop-detection checks passed." or the number of failures. The exit code is 0 only when nothing failed.

---

## 4. Input to the Loop Detector: Blocks and Edges

The detector works on the CFG built by the earlier stages, plus the dominance sets from `DominanceBuilder`. The 38 blocks and 52 edges are below. Blocks are numbered in file order, and "In loop(s)" gives the header of every loop that contains the block.

| # | Block | Lines | Successors | Predecessors | In loop(s) |
| :---: | :--- | :---: | :--- | :--- | :--- |
| 0 | `main` | 20-24 | n01_head | none (entry) | - |
| 1 | `n01_head` | 29 | n01_exit, n01_body | main, n01_body | n01_head |
| 2 | `n01_body` | 31-32 | n01_head | n01_head | n01_head |
| 3 | `n01_exit` | 34 | n02_loop | n01_head | - |
| 4 | `n02_loop` | 39-40 | n02_loop, n02_exit | n01_exit, n02_loop | n02_loop |
| 5 | `n02_exit` | 42 | n03_outer | n02_loop | - |
| 6 | `n03_outer` | 48 | n03_exit, n03_inner | n02_exit, n03_olatch | n03_outer |
| 7 | `n03_inner` | 50 | n03_olatch, n03_ibody | n03_outer, n03_ibody | n03_inner, n03_outer |
| 8 | `n03_ibody` | 52-53 | n03_inner | n03_inner | n03_inner, n03_outer |
| 9 | `n03_olatch` | 55-56 | n03_outer | n03_inner | n03_outer |
| 10 | `n03_exit` | 58 | n04_head | n03_outer | - |
| 11 | `n04_head` | 63 | n04_exit, n04_a | n03_exit, n04_a, n04_b | n04_head |
| 12 | `n04_a` | 65-66 | n04_head, n04_b | n04_head | n04_head |
| 13 | `n04_b` | 68-69 | n04_head | n04_a | n04_head |
| 14 | `n04_exit` | 71 | n05_head | n04_head | - |
| 15 | `n05_head` | 76 | n05_exit, n05_cond | n04_exit, n05_latch | n05_head |
| 16 | `n05_cond` | 78 | n05_else, n05_then | n05_head | n05_head |
| 17 | `n05_then` | 80-81 | n05_latch | n05_cond | n05_head |
| 18 | `n05_else` | 83 | n05_latch | n05_cond | n05_head |
| 19 | `n05_latch` | 85-86 | n05_head | n05_then, n05_else | n05_head |
| 20 | `n05_exit` | 88 | n06_head | n05_head | - |
| 21 | `n06_head` | 93 | n06_exit, n06_body | n05_exit, n06_latch | n06_head |
| 22 | `n06_body` | 95 | n06_exit, n06_latch | n06_head | n06_head |
| 23 | `n06_latch` | 97-98 | n06_head | n06_body | n06_head |
| 24 | `n06_exit` | 100 | n07_entry | n06_head, n06_body | - |
| 25 | `n07_entry` | 106 | n07_b, n07_a | n06_exit | - |
| 26 | `n07_a` | 108-109 | n07_exit, n07_b | n07_entry, n07_b | - |
| 27 | `n07_b` | 111-112 | n07_a, n07_exit | n07_entry, n07_a | - |
| 28 | `n07_exit` | 114 | n08_head | n07_a, n07_b | - |
| 29 | `n08_head` | 120 | n08_exit, n08_call | n07_exit, n08_after | n08_head |
| 30 | `n08_call` | 122 | n08_func | n08_head | n08_head |
| 31 | `n08_after` | 124-125 | n08_head | n08_func | n08_head |
| 32 | `n08_exit` | 127 | n09_pre | n08_head | - |
| 33 | `n09_pre` | 132 | n09_spin, n09_next | n08_exit | - |
| 34 | `n09_next` | 134 | n12_end | n09_pre | - |
| 35 | `n09_spin` | 136 | n09_spin | n09_pre, n09_spin | n09_spin |
| 36 | `n12_end` | 139 | none (`ret`) | n09_next | - |
| 37 | `n08_func` | 143-144 | n08_after | n08_call | n08_head |

Two features of this CFG matter for loops and are explained in the CFG report: a `call` has an edge to the callee but no fall-through edge (`n08_call` goes only to `n08_func`), and a `ret` has an edge to every return site of that function (`n08_func` goes to `n08_after`, the only return site here). That is why the callee becomes part of loop N8. The conditional branches also fall through to the next block, so a block like `n03_inner` has both its branch target and the next block as successors.

![Figure 2: The control-flow graph grouped by the case each region tests. Loop blocks are shaded pink, loop headers have a thick red border, red edges are back edges, the orange edge is retreating but not a back edge, dashed blue is a call and dotted purple is a return.](images/fig2_cfg_cases.png)

*Figure 2: The control-flow graph grouped by the case each region tests. Loop blocks are shaded pink and loop headers have a thick red border. Red edges are back edges, the orange edge is retreating but not a back edge, dashed blue is a call, dotted purple is a return.*

---

## 5. How the Loop Detector Works

![Figure 3: The two phases of Natural_Loopdetection::detect().](images/fig3_loop_algorithm.png)

*Figure 3: The two phases of `Natural_Loopdetection::detect()`.*

`detect()` clears its results and then runs two phases.

**Phase 1: find the back edges (`findBackEdges`).** For every block n in CFG order, look up its dominance record. A block with no record, or with an empty dominator set, is unreachable and is skipped. For every successor h of n, if h is in n's set of dominators, then n → h is a back edge.

**Phase 2: build the loops (`constructNaturalLoops`).** For every back edge n → h, in the order they were found:

1. Find the loop whose header is h, or create it. This is what **merges** back edges that share a header.
2. Record the back edge in that loop, and add both h and n to its block set.
3. If n and h are the same block (a self-loop), stop: the loop is just that block.
4. Otherwise walk **backwards** from n. Take a block off the worklist and stop at h. For each predecessor p other than h, if p is new to the loop, add it and push it. The walk ends when the worklist is empty.

Because the walk starts from n and never goes past h, it collects exactly the blocks that can reach n without leaving through h. That is the definition of a natural loop. Blocks that only the break path reaches (such as `n06_exit`) are never collected, because they cannot reach the latch.

Two details are worth knowing for later: loops are stored in the order their first back edge is found, which is the CFG block order (that is why `n03_inner` is listed before `n03_outer`), and the block sets are ordered by block id.

---

## 6. Expected Result (Hand Derivation)

Working from the CFG in Section 4 and the dominator facts (the dominance report explains how they are computed):

| Case | Back edge(s) | Why the target dominates the source | Loop (blocks collected walking back from the source) |
| :---: | :--- | :--- | :--- |
| N1 | n01_body → n01_head | The only way into n01_body is through n01_head | n01_head, n01_body |
| N2 | n02_loop → n02_loop | A block dominates itself | n02_loop (self-loop, no walk) |
| N3 inner | n03_ibody → n03_inner | n03_ibody is reached only from n03_inner | n03_inner, n03_ibody |
| N3 outer | n03_olatch → n03_outer | n03_olatch is reached only from n03_inner, which is reached only from n03_outer | n03_olatch, then n03_inner and n03_ibody (the walk goes through n03_inner's predecessors), stopping at n03_outer. So: n03_outer, n03_inner, n03_ibody, n03_olatch |
| N4 | n04_a → n04_head and n04_b → n04_head | n04_head is the only entry to n04_a and n04_b | Both edges give n04_head, n04_a, n04_b, merged into one loop |
| N5 | n05_latch → n05_head | n05_head dominates the whole diamond | n05_latch, then n05_then and n05_else, then n05_cond, stopping at n05_head. So: n05_head, n05_cond, n05_then, n05_else, n05_latch |
| N6 | n06_latch → n06_head | n06_head dominates n06_body and n06_latch | n06_latch, n06_body. The break target n06_exit cannot reach the latch, so it is not collected |
| N7 | none | n07_entry can enter n07_a or n07_b directly, so neither dominates the other | no loop |
| N8 | n08_after → n08_head | The only way to n08_after is through n08_func, n08_call and n08_head | n08_after, n08_func (return edge), n08_call (call edge), stopping at n08_head. So: n08_head, n08_call, n08_func, n08_after |
| N9 | n09_spin → n09_spin | A block dominates itself | n09_spin (self-loop). `n09_pre` and `n09_next` are not in it |

That is **10 back edges** and **9 loops**, the numbers in `Result_1.txt`.

The dominator tree below has depth 19 because the cases are chained one after another (each exit jumps to the next case head). The tree also shows where the back edges point.

![Figure 4: The dominator tree. Loop headers have a thick red border and loop blocks are shaded pink. Dashed red arrows are back edges; the dashed orange arrow is the retreating edge in the irreducible cycle that is not a back edge.](images/fig4_dominator_tree.png)

*Figure 4: The dominator tree (immediate-dominator links, 432 dominator pairs in total). Loop headers have a thick red border and loop blocks are shaded pink. Dashed red arrows are back edges; the dashed orange arrow is the retreating edge in the irreducible cycle that is not a back edge.*

![Figure 5: Which blocks belong to which loop.](images/fig5_loop_membership.png)

*Figure 5: Which blocks belong to which loop. There are 25 block-in-loop memberships for 23 different blocks, because `n03_inner` and `n03_ibody` are in both of the nested loops. The 15 blocks with no filled cell belong to no loop.*

---

## 7. Reading the Output

`Result_1.txt` has these parts:

1. **Header:** the input path, then "Basic blocks: 38   back edges: 10   natural loops: 9".
2. **Loop list:** one line per loop, `header: blocks   (back edge: ...)`. The blocks are listed in alphabetical order of their names, not in program order, and a loop with two back edges lists both (`n04_a -> n04_head, n04_b -> n04_head`). So `n05_head: n05_cond n05_else n05_head n05_latch n05_then` is the loop of case N5.
3. **Verdict:** "Expected loops checked for the default input (9 loops)." and "All natural-loop-detection checks passed."

The "COMPLETED" banner is printed even when a check fails, so the reliable signs of success are the line "All natural-loop-detection checks passed." and exit code 0 (Section 9).

**Reproducing the result.** From the project root, with `g++` 17:

`g++ -std=c++20 -Isrc tests/test_NLD/test_NLD.cpp src/Natural_Loopdetection.cpp src/Dominance.cpp src/DominanceBuilder.cpp src/DepthFirstSearch.cpp src/ExtendedBasicBlock.cpp src/BasicBlock.cpp src/BasicBlockBuilder.cpp src/ControlFlowGraph.cpp src/Parser.cpp src/AssemblyLine.cpp src/AssemblyLines/*.cpp src/AssemblyLines/Instruction/*.cpp -o test_nld`

Then run `./test_nld`. The output I got was identical to `Result_1.txt`.

---

## 8. Result Analysis

### 8.1 Loop-by-loop comparison

| Loop header | Blocks in output | Back edge(s) in output | Expected (file) | Match |
| :--- | :--- | :--- | :---: | :---: |
| `n01_head` | n01_body, n01_head | n01_body → n01_head | same | Yes |
| `n02_loop` | n02_loop | n02_loop → n02_loop | same | Yes |
| `n03_inner` | n03_ibody, n03_inner | n03_ibody → n03_inner | same | Yes |
| `n03_outer` | n03_ibody, n03_inner, n03_olatch, n03_outer | n03_olatch → n03_outer | same | Yes |
| `n04_head` | n04_a, n04_b, n04_head | n04_a → n04_head, n04_b → n04_head | same | Yes |
| `n05_head` | n05_cond, n05_else, n05_head, n05_latch, n05_then | n05_latch → n05_head | same | Yes |
| `n06_head` | n06_body, n06_head, n06_latch | n06_latch → n06_head | same | Yes |
| `n08_head` | n08_after, n08_call, n08_func, n08_head | n08_after → n08_head | same | Yes |
| `n09_spin` | n09_spin | n09_spin → n09_spin | same | Yes |

All nine loops match the file, my independent calculation and the test's own reference. `n07_a` and `n07_b` are in no loop, as the `EXPECT_NO_LOOP` line requires, and no other loop was reported.

### 8.2 Interesting cases handled correctly

- **A merged loop.** Case N4 has two back edges (`n04_a → n04_head` and `n04_b → n04_head`) but the output has one loop with both edges. If the detector made one loop per back edge, `n04_head` would appear twice, and the test's "header appears in two loops" check would fail.
- **Nested loops.** The outer loop N3 contains every block of the inner loop (the walk back from `n03_olatch` goes through `n03_inner` and `n03_ibody`), and the inner loop has only its own two blocks.
- **A loop with a break.** `n06_exit` can be reached from the header and from `n06_body`, but it cannot reach the latch, so it stays outside the loop.
- **An if/else inside a loop.** Both arms and the condition block are collected through the two predecessors of `n05_latch`.
- **Self-loops.** `n02_loop` and `n09_spin` are one-block loops. The detector stops right after adding the block, so nothing around them is dragged in (`n09_pre` and `n09_next` stay out).
- **A loop that calls a function.** See Figure 7. The callee `n08_func` is placed after the loop in the file, yet it is part of the loop, because the CFG has a call edge into it and a return edge out of it.
- **An irreducible cycle.** See Figure 6.

![Figure 6: Three special cases.](images/fig6_special_loops.png)

*Figure 6: Three special cases. Nested loops (the inner loop is a subset of the outer one), two back edges that become one loop, and the irreducible cycle with no loop.*

**The irreducible cycle (N7).** `n07_entry` branches to `n07_b` and falls through to `n07_a`, and `n07_a` and `n07_b` jump to each other. The cycle can be entered at two points, so neither block dominates the other. In my depth-first search the edge `n07_a → n07_b` goes back to a block still being explored (a *retreating* edge), but `n07_b` does not dominate `n07_a`, so it is not a back edge. With no back edge, no loop is created. This is correct for natural loops, which by definition have a single entry. Which of the two cycle edges counts as retreating depends on the order in which the search visits blocks.

![Figure 7: A loop that calls a function, and a function called twice.](images/fig7_call_loops.png)

*Figure 7: Left: case N8, where the callee is truly part of the loop. Right: an input of my own (not in the test) where a function is called twice and the detector reports a loop that does not exist at run time.*

### 8.3 Behaviour not covered by this input (my extra inputs)

I wrote five tiny assembly files, each with an `EXPECT` line that states what is true of the program, and ran the real detector and the same test driver on them.

| Input | What it is | What the detector reported | Verdict |
| :--- | :--- | :--- | :--- |
| E5 | One `call f`, then `ret` | no loop | Correct |
| E2 | `main` is itself a loop (`addi`, `bnez main`) | loop `main: main` with back edge `main → main` | Correct: the entry block can be a header |
| E1 | `call f` twice in a row, no loop in the program | loop `f: f r1` with back edge `r1 → f` | **Spurious loop** |
| E4 | `call f` three times in a row, no loop | loop `f: f r1 r2` with two back edges | **Spurious loop** |
| E3 | A dead block jumps into the body of a real loop | loop `head: dead head mid` | **Dead block pulled into the loop** |

**The function called twice (E1, E4).** The CFG joins every `ret` to every return site, because it does not remember which call is active. After the first `call f`, `f` returns to `r1` **and** to `r2`. Seen from the graph alone, there is a path `f → r1 → f`, and `f` dominates `r1`, so by the definition `r1 → f` is a back edge and `{f, r1}` is a natural loop. In the running program the second call happens only once. The dominance report described this same artefact. This is not a bug in the detector: the graph it is given has the cycle. The test's own reference and the property checks accept the loop for the same reason (they read the same CFG), so only my hand-written `EXPECT_NO_LOOP` line flagged it (3 failed checks, all from the expectation lines). The effect on the optimizations is limited, because `Loop_Invariant_Motion` and `Loop_Unrolling` both reject a loop that contains a call (`isCallLike` in `Loop_Invariant_Motion.cpp` line 236, and in `Loop_Unrolling.cpp` lines 101 and 171). The loop N8 in this test is handled the same way: it is detected, and then left alone by those two passes.

**Dead code that jumps into a loop (E3).** `findBackEdges` skips unreachable blocks (they have no dominator set), but the backward walk in `constructNaturalLoops` adds **every** predecessor of a loop block without checking that it is reachable. A dead block that jumps into the loop body is therefore added to the loop. The test catches this (five failed checks: the expected blocks, the reference's extra blocks, and the properties "contains unreachable block" and "header dominates every block"). The header comment of the input says that the optimizer removes unreachable code before loop detection runs, and `PassManager.cpp` does run `Elim_Unreach_Code` before the loop passes, **but only when the `unreach` pass is switched on** (`if (on("unreach"))`). With `licm` or `lu` selected and `unreach` not selected, dead code can reach the detector.

**Why the input no longer has the dead-code cases.** The copy of `tests/test_NLD` in the code zip is an older version: a different driver (it prints its own PASS/FAIL list), 46 blocks, 10 loops, and dead-code cases N8 and N9. I built it against the current `Natural_Loopdetection.cpp`. It reports 34 checks passed and **4 failed**, all from the case "n09_head" where `n09_dead` is pulled into the loop (`expected {n09_head, n09_mid}, got {n09_dead, n09_head, n09_mid}`). The uploaded version drops those cases and adds the sentence about the optimizer to the header. The defect is still in the detector; it is just no longer tested.

---

## 9. What This Test Does and Does Not Prove

**What it proves:** for a program with a while loop, a one-block loop, nested loops, a merged two-back-edge loop, a loop with an if/else, a loop with a break, an irreducible cycle, a loop that calls a function and a one-block infinite loop, the detector reports exactly the right back edges, headers and blocks. Four lines of evidence agree: the project's output, the `EXPECT` lines, the test's own reference (built without `DominanceBuilder`), and my independent calculation. The structural properties of every loop and the repeat-run check also hold.

**Weaknesses and limits:**

1. **A shared CFG.** The reference and the detector both read the same successor and predecessor lists. A graph that is wrong, or that has a cycle only because of how calls are modelled (E1), passes every reference-based check. The hand-written `EXPECT` lines are written to match the graph as built, so they do not catch it either (N8 expects the callee inside the loop, which is right for this graph).
2. **No unreachable code.** This is the one situation where the detector is known to give a wrong answer (E3), and it is exactly what was removed from the input. The test can detect the problem (it did on E3), but nothing in the default input exercises it.
3. **Only one call site.** The callee of N8 is called from one place only. The input comment says so on purpose. A function called twice (E1) is not covered.
4. **Narrow variety.** There is no recursion, no three-level nesting, no two loops that overlap without being nested, no irreducible region that contains a natural loop, no `ecall` exit, no indirect jump, and no program with no loops at all. A loop whose header is the entry block works (E2) but is not in the input.
5. **The "COMPLETED" banner is printed even on failure.** I confirmed this on E1 and E3. The error goes to the error stream, the count of failures is printed and the exit code is 1, but the banner still appears. The reliable signs are "All natural-loop-detection checks passed." and exit code 0.
6. **The order of loops is not checked.** Loops and back edges are compared as sets, so a change in the order would not be noticed. Since later passes pick loops in that order (`Loop_Invariant_Motion` sorts by size; `Loop_Unrolling` takes them as listed), this matters little but is untested.
7. **Stale names in the input file.** A comment at line 141 says "callee used by N10 (only ever called from inside the N10 loop)", but the loop that calls it is N8, and the last label is `n12_end` although the last case is N9. These are leftovers from the longer older version. They do not affect the test.
8. **The repo copy is out of date.** `tests/test_NLD` in the code base still holds the older, longer test, which currently fails 4 checks. The uploaded files are newer.
9. **Block names.** Loops are compared by label. A block without a label is named `B<id>`, and the id depends on the block builder. Every block in this input has a label, so this does not show up.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Make the backward walk skip unreachable predecessors**, the same way `findBackEdges` already skips unreachable blocks. Then put the dead-code cases back into the test (a dead block jumping into a loop body, and a dead cycle) with `EXPECT_NO_LOOP` lines. If the intended rule is instead "unreachable code is always removed first", make the pass manager guarantee it (run `Elim_Unreach_Code` before any loop pass, or refuse to run `licm` and `lu` without it) and say so in the detector's header comment.
2. **Decide what the detector should say about loops that come from calls and returns.** Either ignore call and return edges when finding loops, or add a flag to each loop telling whether it contains a call edge, so passes do not have to rediscover it. Add the "function called twice" case (E1) to the test with the answer you decide on, so the behaviour is written down.
3. **Add more inputs:** a function called twice and three times, recursion, a loop whose header is the entry block, three levels of nesting, two loops that overlap without being nested, an irreducible region that contains a natural loop, a program with no loops, and a loop that ends in an exit `ecall`.
4. **Make the banner honest.** Print a "FAILED" banner instead of "COMPLETED" when any check fails.
5. **Check the order of loops** if later passes depend on it, or state that they must not.
6. **Clean up the input file's comments** (N10 and `n12_end`), and replace the older `tests/test_NLD` files in the code base with the current ones so the repository and this report describe the same test.
7. **Keep the dead-code and call-loop cases as separate small files** next to the main input, so the main case stays readable and each known limit has a test that documents it.

---

## 11. Conclusion

The natural loop detector behaves correctly on the test program. It finds all 10 back edges, builds exactly the 9 expected loops (including the merged loop of case N4, the nested pair of case N3, the loop that contains its callee in case N8, and the two one-block loops), and correctly reports no loop for the irreducible cycle. The test is strong, with an independent reference, loop properties and a repeat-run check, and its output matches the `EXPECT` lines, an independent recomputation, and a fresh build of the project.

Two behaviours are worth carrying forward, and neither is visible in the current input. A dead block that jumps into a loop is pulled into it, because the backward walk does not check reachability; the older version of this test failed on exactly that, and the current version no longer contains the case. A function called more than once appears as a loop, because the CFG joins every return to every return site; the two loop passes that use the detector already refuse loops containing calls, so there is no harm today. Fixing the first and documenting the second would make the detector's output as trustworthy as the test around it.
