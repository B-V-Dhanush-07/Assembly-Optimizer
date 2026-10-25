# RISC-V Control-Flow Graph (CFG) Builder: Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Control-flow graph construction (`ControlFlowGraph`)  
**Files analysed:** `Assembly_CFG.s` (input), `test_CFG.cpp` (test driver), `Result_d32501.txt` (output), `ControlFlowGraph.h/.cpp`, `BasicBlockBuilder.cpp`, `BasicBlock.h`

---

## Executive Summary

The control-flow graph (CFG) connects basic blocks with directed edges that show which block can run after which. For the test program (36 lines, 15 instructions) the previous stage produced **8 blocks (B0 to B7)** and the CFG builder added **8 edges**. It chose **B0 (`main`) as the entry block** and the test found **B7 to be the only unreachable block**.

The output was verified three ways: by deriving the blocks and edges by hand from the source, by a separate script that recomputed leaders, edges and reachability without using the project's code, and by rebuilding the project and running the test, which reproduced `Result_d32501.txt` exactly. **The output is correct.** Every edge in the output is expected, and no expected edge is missing.

The test also contains a built-in consistency check (every edge must appear on both its source and destination block), which the run passed. Like the earlier tests, it has no comparison against expected results, and it does not exercise function calls, `ret` edges, `ecall`, or indirect jumps (Section 9).

---

## 1. Purpose and Overview

Basic blocks tell us *what* the straight-line pieces of the program are. The CFG tells us *how control moves between them*. Almost every later analysis depends on it: dominance, loop detection, liveness, dead-code elimination, loop-invariant code motion and scheduling across blocks. A missing edge can make live code look dead; an extra edge only makes an analysis more cautious. This test checks that the builder adds exactly the right edges for a program containing a branch, a join, a loop and dead code.

![Figure 1: What the test does, from assembly file to printed graph and checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to printed graph and checks.*

---

## 2. The Test Input

`Assembly_CFG.s` is a small counting loop. The loop counter `t0` starts at 3; each pass adds 1 to `t1` if `t0` is odd and 2 if it is even, then decrements `t0`. When `t0` reaches zero the function returns `t1`. A last block after the `ret` is intentionally never reached.

| Situation in the source | Lines | What the CFG must show |
| :--- | :---: | :--- |
| Straight-line start (`main`) | 8-9 | Entry block that falls into the loop |
| Loop test `beq t0, zero, done` | 12 | Two exits: to `done`, or fall into the loop body |
| Odd/even test `beq t2, zero, even_path` | 15 | Two paths: `even_path`, or fall into `odd_path` |
| `j loop_continue` | 19 | Unconditional edge that skips `even_path` |
| Fall-through from `even_path` into `loop_continue` | 22-25 | Edge without any jump instruction |
| `j loop_header` | 26 | A back edge that forms the loop |
| `ret` | 30 | A block with no outgoing edge |
| Code after `ret` | 34-36 | A block with no incoming edge (unreachable) |

---

## 3. The Test Driver

`test_CFG.cpp` performs these steps:

1. Choose the input path (first command-line argument, otherwise `tests/test_CFG/Assembly_CFG.s`).
2. Parse the file, build the basic blocks, and build the CFG with `ControlFlowGraph::build()`.
3. Print the number of blocks and the entry block.
4. For each block, print its labels, instructions, predecessors and successors, and count its outgoing edges.
5. **Consistency check:** for every edge A → B, confirm that A appears in B's predecessor list. If not, print an error and return 1.
6. **Reachability:** starting from the entry block, follow successor links until nothing new is found; every block not found is reported as unreachable.
7. Print the total edge count and the unreachable blocks, then "CFG TEST COMPLETED".

Note that the reachability search (step 6) is written inside the test, not inside the `ControlFlowGraph` class.

![Figure 2: The reachability search performed by the test.](images/fig5_reachability.png)

*Figure 2: The reachability search performed by the test.*

---

## 4. Input to the CFG Stage: The Basic Blocks

The CFG builder does not read the assembly directly; it receives the blocks produced by `BasicBlockBuilder` (see the basic block report). For this input the builder finds eight leaders (lines 8, 12, 14, 18, 22, 25, 29 and 34) and therefore eight blocks:

![Figure 3: The eight blocks in source order, with the reason each one starts where it does.](images/fig3_blocks_in_source.png)

*Figure 3: The eight blocks in source order, with the reason each one starts where it does. The left column is B0 to B3 and the right column is B4 to B7.*

Inline comments such as `# loop counter` are stored as separate comment lines by the parser, so they are not part of any block. The instruction text in the output still carries the spaces that preceded the comment, which is why lines 8, 9, 12 and 26 appear with trailing spaces in `Result_d32501.txt`. This is harmless.

---

## 5. How the CFG Builder Works

### 5.1 Choosing the entry block

The entry block is the block whose label is `_start`; if there is none, the block labelled `main`; if there is none, the first block. Here `main` is in B0, so B0 is the entry. This matters because the entry is not always the first block when functions are written before `main`.

### 5.2 Adding edges

`ControlFlowGraph::build()` visits every block in program order and looks only at its **last instruction**:

![Figure 4: How an edge decision is made for each block.](images/fig2_cfg_build.png)

*Figure 4: How an edge decision is made for each block.*

| Last instruction of the block | Edges added |
| :--- | :--- |
| Ordinary instruction (no jump) | One fall-through edge to the next block |
| Conditional branch (`beq`, `bne`, `blt`, `beqz`, ...) | An edge to the branch target, **then** a fall-through edge to the next block |
| Unconditional jump (`j`, `jal` with no return address) | One edge to the target only |
| Call (`call`, `jal ra, ...`) | An edge to the called block, but no fall-through edge; execution resumes after the call through the callee's `ret` |
| `ret` | No edge at this point; return edges are added after all blocks are processed |

Duplicate edges are ignored, and every edge is stored on both ends: as a successor of the source block and as a predecessor of the destination block. For a conditional branch the target edge is added before the fall-through edge, which is why the output lists the successors of B1 as "B6 B2" and of B2 as "B4 B3".

---

## 6. Expected Graph (Hand Derivation)

Applying the rules to each block's last instruction:

| Block | Last instruction | Edges expected |
| :---: | :--- | :--- |
| B0 | `li t1, 0` (no jump) | B0 → B1 (fall-through) |
| B1 | `beq t0, zero, done` | B1 → B6 (taken), B1 → B2 (fall-through) |
| B2 | `beq t2, zero, even_path` | B2 → B4 (taken), B2 → B3 (fall-through) |
| B3 | `j loop_continue` | B3 → B5 |
| B4 | `addi t1, t1, 2` (no jump) | B4 → B5 (fall-through) |
| B5 | `j loop_header` | B5 → B1 (**back edge**) |
| B6 | `ret` | none |
| B7 | `ret` | none |

That makes **8 edges**, drawn in Figure 5.

![Figure 5: The control-flow graph of the test program. The red edge is the loop back edge; B7 has no incoming edge.](images/fig4_cfg.png)

*Figure 5: The control-flow graph of the test program. The red edge is the loop back edge; the dashed block B7 has no incoming edge.*

---

## 7. Reading the Output

Each block in `Result_d32501.txt` is printed like this:

```text
Block B1
Labels: loop_header 
Instructions:
BTypeInstruction          : LineNumber-12      Line - "beq     t0, zero, done  "
Predecessors: B0 B5 
Successors:   B6 B2 
```

- `Labels` lists the labels attached to the block (`-` means none, as for B2).
- Each instruction line shows the class chosen by the parser, the original line number, and the text.
- `Predecessors` are the blocks that can run immediately before this block. B1 has two: B0 (entering the loop) and B5 (going around again).
- `Successors` are the blocks that can run immediately after. B1 has two because it ends with a conditional branch.
- A dash means the list is empty.

The summary lines at the end report **Total edges: 8** and **Unreachable blocks: B7**.

---

## 8. Result Analysis

### 8.1 Edge-by-edge comparison

| Edge | Kind | In output? | Expected? |
| :--- | :--- | :---: | :---: |
| B0 → B1 | fall-through | Yes | Yes |
| B1 → B6 | branch taken | Yes | Yes |
| B1 → B2 | fall-through | Yes | Yes |
| B2 → B4 | branch taken | Yes | Yes |
| B2 → B3 | fall-through | Yes | Yes |
| B3 → B5 | unconditional `j` | Yes | Yes |
| B4 → B5 | fall-through | Yes | Yes |
| B5 → B1 | unconditional `j` (back edge) | Yes | Yes |

All eight edges match, and the predecessor lists agree with the successor lists: B1 has predecessors B0 and B5, B5 has B3 and B4, and B2, B3, B4 and B6 each have one. B0 and B7 have none. The total of 8 edges equals both the sum of the successor counts (1+2+2+1+1+1+0+0) and the sum of the predecessor counts (0+2+1+1+1+2+1+0).

![Figure 6: Incoming and outgoing edges for each block.](images/fig6_edges_per_block.png)

*Figure 6: Incoming and outgoing edges for each block.*

### 8.2 Interesting cases handled correctly

- **Both outgoing edges of a conditional branch.** B1 and B2 each get a "taken" edge and a "fall-through" edge.
- **Fall-through without a jump.** B4 ends with a plain `addi`, yet it still flows into B5. B0 flows into B1 for the same reason.
- **A join point.** B5 has two predecessors (B3 and B4): the odd and even paths merge here.
- **A loop.** The edge B5 → B1 returns to the loop header. B1 to B5 form the loop body: from B1 the code goes through B2 and either B3 or B4 and back to B5.
- **The exit path.** B1 → B6 is the only way out of the loop, and B6 ends with `ret`, so it has no successors.
- **Unreachable code.** B7 follows a `ret`, so nothing falls into it and nothing jumps to it. The CFG builder correctly does not invent an edge into it. Removing it is a separate optimization pass.
- **Entry detection.** `main` was recognised as the entry even though the test never told the builder where the program starts.

---

## 9. What This Test Does and Does Not Prove

**What it proves:** for a program with branches, a join, a loop, a return and dead code, the CFG builder adds exactly the expected edges, records each edge on both ends, picks the correct entry block, and leaves the dead block disconnected.

**What the test does not check:**

1. **No automatic expected-result comparison.** The test prints "COMPLETED" when it finishes. Only the edge-symmetry check can make it fail. A missing or wrong edge that is still recorded on both ends would go unnoticed; the correctness shown in this report came from comparing against the source by hand and with a script.
2. **Calls and returns.** The input has no `call`/`jal ra`, so the code that adds call edges and then connects each `ret` to the block after the call is never run.
3. **`ecall` handling.** The builder treats an exit system call (exit codes 93 and 94) as the end of the program and any other `ecall` as an ordinary instruction that falls through. This test has no `ecall`.
4. **Indirect jumps.** Jumps through a register (`jr`, `jalr`) are resolved when the register is set by a `la` in the same block, and otherwise point to every label whose address is taken. The test has none.
5. **Multiple functions, a missing `main`, or an empty file.** None of these entry-selection cases are covered.
6. **Reachability lives in the test.** Because the reachability search is written in the test, the `ControlFlowGraph` class has no such function that other tests could reuse.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Add an automatic comparison.** Keep the expected list of edges in a file and make the test fail when the real edges differ.
2. **Add a call-and-return test.** Include a function that is called from two places, so the test confirms that its `ret` gets one edge back to each call site and that a call block has no fall-through edge.
3. **Add `ecall` and indirect-jump cases.** Cover an exit `ecall`, a non-exit `ecall` that falls through, and a `jr` after a `la`.
4. **Add entry-selection cases.** Include a file with `_start`, a file with functions before `main`, and a file with neither.
5. **Add edge cases.** Useful inputs are a single-instruction program, an empty file, a branch to a label at the very end, and a block that branches to itself.
6. **Move the reachability search into the CFG class.** Later passes such as unreachable-code elimination need the same answer, so sharing one tested implementation avoids duplicate logic.

---

## 11. Conclusion

The CFG builder behaves correctly on the test program. The eight edges are exactly those predicted by the rules, they are recorded consistently on both ends, `main` is chosen as the entry, and the single dead block B7 is the only one reported unreachable. As with the earlier stages, the main weakness is the test, not the builder: it prints "COMPLETED" without comparing against expected output, and it leaves the call, return, `ecall` and indirect-jump logic untested. Adding an expected-edge comparison and a few more inputs would make this a reliable regression test for the stages that depend on the CFG: dominance, loop detection, liveness, and the optimization passes.
