# RISC-V Extended Basic Block (EBB) Builder: Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Extended basic block construction (`ExtendedBasicBlockBuilder`)  
**Files analysed:** `Assembly_EBB.s` (input), `test_EBB.cpp` (test driver), `Result_139584.txt` (output), `ExtendedBasicBlockBuilder.h/.cpp`, `ExtendedBasicBlock.h/.cpp`, `ControlFlowGraph.cpp`, `BasicBlockBuilder.cpp`

---

## Executive Summary

An extended basic block (EBB) is a **leader block plus every block that can only be reached through it**: a tree of blocks hanging below one entry point. EBBs let optimizations such as constant propagation, copy propagation and common-subexpression elimination work across several blocks safely, because inside an EBB every block has exactly one predecessor.

For the test program (113 lines, 34 instructions) the earlier stages produced **18 basic blocks (B0 to B17) and 21 CFG edges**. The EBB builder found **6 leaders (B0, B5, B6, B10, B15, B17)** and built **6 EBBs** from them.

The output was verified three ways: against the expected result written in the header comment of `Assembly_EBB.s`; by a separate script that recomputed leaders and EBBs from edges derived by hand (without using the project's code); and by rebuilding the project and running the test, which reproduced `Result_139584.txt` exactly. **The output is correct.** The 6 EBBs match the expected ones block for block, they cover all 18 blocks exactly once, and they contain all 34 instructions.

The test has three built-in rule checks (leader rule, member rule, partition rule), and the run passed all three. As in the earlier stages, it has no comparison against an expected result, and the rules it checks come from the same logic as the builder (Section 9).

---

## 1. Purpose and Overview

A basic block is a straight line of code. Many useful facts (such as "register `a2` holds 9 here") do not survive a branch, because the next block may be reached from several places. But if a block has **exactly one predecessor**, then everything known at the end of that predecessor is still true at the start of the block. Chaining such blocks together gives an EBB, a larger region where facts can flow forward safely.

![Figure 1: What the test does, from assembly file to printed EBBs and rule checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to printed EBBs and rule checks.*

The test program covers nine situations that decide where an EBB starts or ends. They are listed in its header comment and summarised below.

---

## 2. The Test Input

`Assembly_EBB.s` contains the code for the nine cases and, in its header comment, the expected answer (18 blocks, 6 leaders, 6 EBBs). The main flow is: a nested branch in `main`, a join point, a loop containing an odd/even branch, and, after the loop, two function calls followed by an exit.

| # | Case | Where in the source | Effect on EBBs |
| :---: | :--- | :--- | :--- |
| 1 | Branch tree (entry, then/else, nested branch) | lines 42-60 | One EBB holds the whole tree |
| 2 | Join block (3 predecessors) | `.L_merge`, line 62 | Starts a new EBB |
| 3 | Loop header (2 predecessors, back edge) | `.L_loop_header`, line 65 | Starts a new EBB |
| 4 | Branch inside a loop; latch is a join | `.L_odd`, `.L_even`, `.L_latch` | Arms stay with the loop body; latch starts a new EBB |
| 5 | Loop exit (1 predecessor) | `.L_loop_exit`, line 83 | Stays in the header's EBB |
| 6 | Function called once | `single_fn`, line 104 | Callee joins the caller's EBB |
| 7 | Function called twice | `shared_fn`, line 111 | Callee starts its own EBB |
| 8 | Unreachable block (0 predecessors) | `.L_dead`, line 96 | Forms its own EBB |
| 9 | Exit `ecall` (`a7 = 93`) | lines 93-94 and 98-99 | Ends the program, no outgoing edges |

---

## 3. The Test Driver

`test_EBB.cpp` performs these steps:

1. Choose the input path (first command-line argument, otherwise `tests/test_EBB/Assembly_EBB.s`).
2. Parse the file, build the basic blocks, build the CFG (the EBB builder needs the predecessor lists).
3. Run `ExtendedBasicBlockBuilder::build()`.
4. Print the number of blocks, the leaders and the number of EBBs.
5. For each EBB, print its leader, its member blocks (with each member's predecessor), and all the instructions of its blocks.
6. Check three rules, and print an error and return 1 if any fails:

| Rule | What is checked |
| :---: | :--- |
| 1 | Every EBB leader is the entry block or does **not** have exactly one predecessor |
| 2 | Every non-leader block has exactly one predecessor, and that predecessor is in the same EBB |
| 3 | Every block is in exactly one EBB (the EBBs partition the program) |

7. Print "Partition check: every block is in exactly one EBB." and "EBB TEST COMPLETED".

---

## 4. Input to the EBB Stage: Blocks and Edges

The EBB builder works on the CFG, so the 18 blocks and their predecessors matter. The predecessor count is what decides everything.

| Block | Label | Source lines | Predecessors | Count |
| :---: | :--- | :---: | :--- | :---: |
| B0 | `main` | 43-45 | none (entry) | 0 |
| B1 | `.L_else` | 48-49 | B0 | 1 |
| B2 | `.L_else_nonzero` | 52-53 | B1 | 1 |
| B3 | `.L_else_zero` | 56-57 | B1 | 1 |
| B4 | `.L_then` | 60 | B0 | 1 |
| B5 | `.L_merge` | 63 | B2, B3, B4 | **3** |
| B6 | `.L_loop_header` | 66 | B5, B10 | **2** |
| B7 | `.L_loop_body` | 69-70 | B6 | 1 |
| B8 | `.L_odd` | 73-74 | B7 | 1 |
| B9 | `.L_even` | 77 | B7 | 1 |
| B10 | `.L_latch` | 80-81 | B8, B9 | **2** |
| B11 | `.L_loop_exit` | 84 | B6 | 1 |
| B12 | (after `single_fn`) | 86-87 | B16 | 1 |
| B13 | (after 1st `shared_fn`) | 89-90 | B17 | 1 |
| B14 | (after 2nd `shared_fn`) | 92-94 | B17 | 1 |
| B15 | `.L_dead` | 97-99 | none | **0** |
| B16 | `single_fn` | 105-106 | B11 | 1 |
| B17 | `shared_fn` | 112-113 | B12, B13 | **2** |

Three details of how the CFG treats calls explain several of these counts (see the CFG report):

- A `call` adds an edge to the callee but **no** fall-through edge. So B12, which follows the call in B11, is not reached from B11 directly.
- A `ret` adds an edge to **every** return site of calls that reach it. B16 returns to B12 (its only caller's return site). B17 returns to both B13 and B14, because `shared_fn` is called from B12 and B13.
- An exit `ecall` (`a7 = 93`) ends the program, so B14 and B15 have no successors.

![Figure 2: Number of predecessors for each block. Gold bars are the blocks that become EBB leaders.](images/fig4_predecessors.png)

*Figure 2: Number of predecessors for each block. Gold bars are the blocks that become EBB leaders.*

---

## 5. How the EBB Builder Works

![Figure 3: The three steps of ExtendedBasicBlockBuilder::build().](images/fig2_ebb_algorithm.png)

*Figure 3: The three steps of `ExtendedBasicBlockBuilder::build()`.*

**Step 1: choose the leaders.** The entry block is always a leader. So is every block whose predecessor count is anything other than exactly one: zero (nothing reaches it) or two or more (a join point or loop header).

**Step 2: grow an EBB from each leader.** Starting at the leader, the builder visits successors with a worklist. A successor is added to the EBB only if it is not a leader and is not already in some EBB. Blocks are added in this way until the worklist is empty. The entry block is processed first, then the remaining leaders in block order.

**Step 3: safety net.** Any block that is still in no EBB becomes a leader of its own EBB. This guarantees that every block lands in exactly one EBB. (In this test the safety net never triggers.)

Members of an EBB are stored in a set ordered by block ID, so they are printed in ID order, not in the order the builder reached them.

---

## 6. Expected Result (Hand Derivation)

**Leaders.** From the table in Section 4, the blocks whose predecessor count is not 1 are B0 (entry, 0), B5 (3), B6 (2), B10 (2), B15 (0) and B17 (2). That gives six leaders.

**EBBs.** Growing a tree from each leader and stopping at other leaders:

| EBB | Leader | Members | Why it stops there |
| :---: | :--- | :--- | :--- |
| 0 | B0 `main` | B0, B1, B2, B3, B4 | B2, B3 and B4 all lead to B5, which is a leader |
| 1 | B5 `.L_merge` | B5 | Its only successor B6 is a leader |
| 2 | B6 `.L_loop_header` | B6, B7, B8, B9, B11, B12, B16 | B8 and B9 lead to leader B10; B12 calls leader B17 |
| 3 | B10 `.L_latch` | B10 | Its only successor B6 is a leader |
| 4 | B15 `.L_dead` | B15 | No successors |
| 5 | B17 `shared_fn` | B17, B13, B14 | B13 calls B17 (a leader); B14 ends the program |

These are the same as the expected result written in the source file's header comment.

![Figure 4: The control-flow graph with the six EBBs outlined. Thick borders mark leaders; the red edge is the loop back edge; dashed blue edges are calls and dotted purple edges are returns.](images/fig3_cfg_with_ebbs.png)

*Figure 4: The control-flow graph with the six EBBs outlined. Thick borders mark leaders; the red edge is the loop back edge; dashed blue edges are calls and dotted purple edges are returns.*

---

## 7. Reading the Output

Each EBB in `Result_139584.txt` is printed like this:

```text
EBB 5  leader = B17 (shared_fn)
Blocks:
  B13  (pred: B17)
  B14  (pred: B17)
  B17 (shared_fn)  [leader]
```

- `EBB 5` is the order in which the EBB was created; `leader = B17 (shared_fn)` names its leader and the leader's first label.
- Each member line shows the block, its first label (blocks with no label show nothing), and for non-leaders its single predecessor. The leader is marked `[leader]`.
- The `Instructions:` section lists the instructions of **all member blocks, in block-ID order**. This is a print order, not an execution order. In EBB 2, for example, the lines of B12 (86-87) are printed before those of B16 (105-106), although at run time `single_fn` (B16) runs first.
- The line "Leaders: B0 B5 B6 B10 B15 B17" is the leader set, printed in ID order.

---

## 8. Result Analysis

### 8.1 EBB-by-EBB comparison

| EBB | Leader | Members in output | Instructions | Matches expected? |
| :---: | :---: | :--- | :---: | :---: |
| 0 | B0 | B0, B1, B2, B3, B4 | 10 | Yes |
| 1 | B5 | B5 | 1 | Yes |
| 2 | B6 | B6, B7, B8, B9, B11, B12, B16 | 11 | Yes |
| 3 | B10 | B10 | 2 | Yes |
| 4 | B15 | B15 | 3 | Yes |
| 5 | B17 | B13, B14, B17 | 7 | Yes |
| **Total** | **6 leaders** | **18 blocks, each exactly once** | **34** | |

The 34 instructions equal the instruction count of the source file, so nothing was lost or duplicated.

![Figure 5a: EBB 0, a branch tree.](images/fig5a_ebb0.png)

*Figure 5a: EBB 0 is a tree. Grey dashed arrows leave the EBB toward the leader of EBB 1.*

### 8.2 Interesting cases handled correctly

- **Branch tree (EBB 0).** B0 branches to B1 and B4; B1 branches again to B2 and B3. All five blocks have exactly one predecessor inside the tree, so they form one EBB.
- **Join point (EBB 1).** B5 has three predecessors (B2, B3, B4), so it starts its own EBB. A fact true on one arm may not be true on another.
- **Loop header (EBB 2 leader).** B6 has two predecessors (B5 on entry and B10 on the back edge), so it is a leader. Its loop body, its odd/even arms and its exit all hang below it.
- **Latch (EBB 3).** B10 is reached from both the odd and even arms, so it starts a new EBB even though it is inside the loop.
- **Loop exit stays with the header.** B11 has exactly one predecessor (B6), so it stays in EBB 2.
- **A function called once joins its caller.** `single_fn` (B16) has a single caller, so B16 and its return site B12 become part of EBB 2. The EBB therefore crosses a function boundary: B11 (call) → B16 (callee) → B12 (after the call).
- **A function called twice becomes a leader.** `shared_fn` (B17) has two callers, so it starts EBB 5.
- **Return sites follow the callee.** B13 and B14 each have exactly one predecessor, B17 (through its `ret`), so they join EBB 5. See the note below.
- **Unreachable code.** B15 has no predecessors, so it is a leader and forms its own EBB, rather than being dropped.
- **Exit `ecall`.** B14 and B15 end with an exit `ecall`, so they have no successors and end their EBBs.

![Figure 5b: EBB 2, which contains the loop and the function called once.](images/fig5b_ebb2.png)

*Figure 5b: EBB 2 contains the loop and the function called once.*

![Figure 5c: EBB 5, the function called twice and both of its return sites.](images/fig5c_ebb5.png)

*Figure 5c: EBB 5 contains the function called twice and both of its return sites.*

**A note on EBB 5.** B13 and B14 are not two steps on one execution path. They are alternative successors of B17's `ret`: execution goes to B13 when `shared_fn` was called from B12, and to B14 when it was called from B13. The CFG does not remember which call is active, so it connects the `ret` to both. Each of B13 and B14 still has only one predecessor in the graph, so the builder's rule places them in B17's EBB. This is consistent with the rule and with the expected result in the source file. It is also safe for optimization, because B17 is a leader (two predecessors), so any analysis starts there with nothing assumed.

---

## 9. What This Test Does and Does Not Prove

**What it proves:** for this program, the builder picks the right leaders, grows the right EBBs, covers every block exactly once, and respects the three structural rules. The result also agrees with an independent calculation and with the expected result written in the source file.

**What the test does not check:**

1. **No comparison with an expected result.** The test prints "COMPLETED" when its three rules pass. A wrong but structurally valid EBB split (for example, an EBB that is too small) would still pass. The expected result exists only as a comment in the `.s` file, and nothing reads it automatically.
2. **The rules are not independent of the builder.** The test's rules restate the builder's own logic (leaders are blocks without exactly one predecessor, members have exactly one). They catch a builder bug, but they trust the CFG's predecessor lists. A CFG mistake would pass through unnoticed.
3. **Print order is not execution order.** Members and instructions are printed by block ID, which can hide the shape of the tree.
4. **Missing cases.** The input has no case that triggers the safety net (Step 3), no self-looping block, no recursion, no indirect jump, and no empty program.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Compare against the expected result automatically.** Move the "EXPECTED RESULT" comment into a data file that the test reads and checks, so a different split makes the test fail.
2. **Print each EBB as a tree.** Show members indented under their predecessor, or in the order the builder visited them, so the shape of every EBB is visible.
3. **Add more inputs.** Useful cases are a self-looping block, a function that calls itself, an indirect jump, a program with no `main`, a single-instruction program, and one that exercises the safety net in Step 3.
4. **Test the CFG separately from the EBBs.** A second check on the predecessor lists would stop a CFG mistake from silently reshaping the EBBs.
5. **Decide whether EBBs should cross calls.** The current rule lets an EBB include a callee (EBB 2) and a callee's return sites (EBB 5). This is consistent with the stated rule, but later optimizations should be written knowing that an EBB can span a function boundary.

---

## 11. Conclusion

The EBB builder behaves correctly on the test program. The six leaders are exactly the blocks whose predecessor count is not one, the six EBBs match the expected result block for block, every one of the 18 blocks and 34 instructions appears exactly once, and the output matches an independent rebuild of the project. As in the earlier stages, the weakness is in the test rather than the builder: it validates structure but not content, so a plausible wrong answer could still print "COMPLETED". Adding an automatic comparison with the expected result, plus a few more inputs, would turn this into a dependable regression test for the passes that run on EBBs: constant propagation and folding, copy propagation, and common-subexpression elimination.
