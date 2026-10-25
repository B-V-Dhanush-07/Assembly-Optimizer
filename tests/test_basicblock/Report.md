# RISC-V Basic Block Builder: Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Basic block construction (`BasicBlockBuilder`)  
**Files analysed:** `Assembly_BasicBlock.s` (input), `test_basicblock_1.cpp` (test driver), `Result_6f281f.txt` (output), `BasicBlockBuilder.h/.cpp`, `BasicBlock.h/.cpp`, `Parser.h/.cpp`

---

## Executive Summary

The basic block builder takes the list of parsed assembly lines and cuts it into **basic blocks**: straight-line runs of instructions that are entered only at the top and left only at the bottom. For the test input (66 lines, 19 instructions) the builder produced **10 blocks, B0 to B9**.

The output was verified in three independent ways: by hand-deriving the leaders from the source file, by a separate script that recomputed the leaders (both gave lines 13, 24, 29, 33, 39, 45, 48, 52, 55 and 64), and by rebuilding the project and running the test, which reproduced `Result_6f281f.txt` exactly. **The output is correct.** Every instruction sits in the right block, in the right order, with the right line number, and no instruction is missing or duplicated.

The test checks block *contents* only. It does not check control-flow edges (those are created by a later stage), and it has no automatic pass/fail comparison. These points are discussed in Section 8.

---

## 1. Purpose and Overview

A basic block is the unit that almost every later optimization works on (constant propagation, dead-code elimination, scheduling, and so on). If blocks are cut in the wrong place, later passes can move or delete code that must stay in place. This test checks that the builder cuts the program exactly where the rules say it should.

![Figure 1: What the test does, from assembly file to printed blocks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to printed blocks. The dashed box is the next pipeline stage, which this test does not run.*

---

## 2. The Test Input

`Assembly_BasicBlock.s` is a small program designed to contain every situation that creates a block boundary:

| Situation in the source | Lines | Why it is in the test |
| :--- | :---: | :--- |
| Straight-line code at the start | 13-15 | The first instruction must start block 0 |
| Conditional branch `beq ... else_block` | 20 | Splits the code into "taken" and "fall-through" paths |
| Unconditional jump `j join_block` | 25 | Ends a block; the next instruction starts a new one |
| Branch target and join point (`else_block`, `join_block`) | 28-33 | Two paths meet; labels must start blocks |
| Backward branch `bne ... loop_header` | 38-40 | A loop: a block that branches to itself |
| Second `if/else` with `beq` and `j` | 45-56 | Another split and merge |
| `ret` followed by more code | 56, 63-66 | Code after `ret` that nothing can reach |

Comments, blank lines and directives (`.text`, `.globl main`) appear in the file but are not instructions, so they never belong to a block.

---

## 3. The Test Driver

`test_basicblock_1.cpp` performs these steps:

1. Choose the file path: the first command-line argument if given, otherwise `tests/test_basicblock/Assembly_BasicBlock.s`.
2. Parse the file with `Parser`.
3. Give the parsed lines to `BasicBlockBuilder` and call `build()`.
4. Print the total number of blocks.
5. For each block, print its ID (`B0`, `B1`, ...) and each instruction in it using `printLineInfo()`.
6. If any exception occurs, print "BASIC BLOCK BUILDER TEST FAILED" and return 1; otherwise print "COMPLETED".

This version of the test prints only IDs and instructions. The earlier version (`test_basicblock.cpp`) also printed "Successors" and "Predecessors" lines, which were always empty because this test never builds the control-flow graph. Removing them makes the output honest about what is being tested.

---

## 4. How the Builder Works

`BasicBlockBuilder::build()` runs three phases in order.

![Figure 2: The three phases of BasicBlockBuilder::build() and the four leader rules.](images/fig2_builder_phases.png)

*Figure 2: The three phases of `BasicBlockBuilder::build()` and the four leader rules.*

### 4.1 Phase 1: remember what follows each label

The builder walks the lines while tracking whether the current section is code (`.text`) or data (`.data`, `.bss`, `.rodata`, `.sdata`, `.sbss`). Labels inside data sections are ignored because they name data, not code. For every code label, the builder stores the next instruction, which is the instruction that label points at.

### 4.2 Phase 2: find the leaders

A **leader** is the first instruction of a basic block. An instruction is a leader if **any** of these is true:

| Rule | Meaning | Why |
| :---: | :--- | :--- |
| 1 | It is the first instruction in the program | Execution starts here |
| 2 | It comes right after a jump, branch or `ret` | Control may leave the previous block, so a new block starts |
| 3 | It follows a code label | Another instruction might jump to the label, so it must be a block start |
| 4 | It is the target of a jump or branch | Control can arrive here from elsewhere |

### 4.3 Phase 3: build the blocks

![Figure 3: Flow of buildBlocks(), which creates the blocks.](images/fig3_build_blocks.png)

*Figure 3: Flow of `buildBlocks()`, which creates the blocks.*

The builder walks the lines in file order. Comments and blank lines are skipped. Labels in code sections are held as "pending" and attached to the next instruction's block. Whenever the next instruction is a leader, the current block is closed and a new block is started with the next ID. At the end of the file the last block is closed. Because blocks are created while walking the file from top to bottom, IDs are in program order.

---

## 5. Expected Blocks (Hand Derivation)

Applying the four rules to the source file gives exactly ten leaders:

| Leader (line) | Instruction | Reason it is a leader |
| :---: | :--- | :--- |
| 13 | `li t0, 10` | Rule 1: first instruction (label `main`) |
| 24 | `addi t1, t1, 1` | Rules 2 and 3: follows `beq` on line 20; label `then_block` |
| 29 | `addi t1, t1, 2` | Rules 2, 3 and 4: follows `j` on line 25; label `else_block`; target of `beq` |
| 33 | `add t3, t1, t2` | Rules 3 and 4: label `join_block`; target of `j` |
| 39 | `addi t0, t0, -1` | Rules 3 and 4: label `loop_header`; target of `bne` |
| 45 | `beq t1, zero, path_a` | Rule 2: follows `bne` on line 40 |
| 48 | `addi t4, t4, 1` | Rules 2 and 3: follows `beq` on line 45; label `path_b` |
| 52 | `addi t4, t4, 2` | Rules 2, 3 and 4: follows `j` on line 49; label `path_a`; target of `beq` |
| 55 | `add a0, t3, t4` | Rules 3 and 4: label `final_block`; target of `j` |
| 64 | `li s0, 123` | Rules 2 and 3: follows `ret` on line 56; label `unreachable_block` |

Each block runs from one leader up to the instruction just before the next leader. The result is shown below.

![Figure 4: The ten blocks in source order, with the reason each one starts where it does.](images/fig4_blocks_in_source.png)

*Figure 4: The ten blocks in source order, with the reason each one starts where it does. The left column is B0 to B4 and the right column is B5 to B9.*

---

## 6. Reading the Output

Each block in `Result_6f281f.txt` looks like this:

```text
Basic Block ID: B1
Instructions:
ITypeInstruction          : LineNumber-24      Line - "addi    t1, t1, 1"
PseudoInstruction         : LineNumber-25      Line - "j       join_block"
```

- `B1` is the block ID, assigned in program order.
- The first column is the instruction class chosen by the parser (see the parser report).
- `LineNumber-24` is the physical line in `Assembly_BasicBlock.s`, so each instruction can be traced back to the source.
- The quoted text is the instruction with its leading spaces removed.

Instructions that were skipped, namely comments, blank lines, labels and directives, do not appear, as expected.

---

## 7. Result Analysis

### 7.1 Block-by-block comparison

| Block | Source lines | Instructions in output | Matches expected? |
| :---: | :---: | :--- | :---: |
| B0 | 13, 14, 15, 20 | `li`, `li`, `add`, `beq` | Yes |
| B1 | 24, 25 | `addi`, `j join_block` | Yes |
| B2 | 29 | `addi` | Yes |
| B3 | 33 | `add` | Yes |
| B4 | 39, 40 | `addi`, `bne loop_header` | Yes |
| B5 | 45 | `beq t1, zero, path_a` | Yes |
| B6 | 48, 49 | `addi`, `j final_block` | Yes |
| B7 | 52 | `addi` | Yes |
| B8 | 55, 56 | `add`, `ret` | Yes |
| B9 | 64, 65, 66 | `li`, `addi`, `ret` | Yes |

The blocks hold 4 + 2 + 1 + 1 + 2 + 1 + 2 + 1 + 2 + 3 = **19 instructions**, which equals the number of instructions in the source, so nothing was lost or duplicated.

![Figure 5: Number of instructions in each block.](images/fig6_block_sizes.png)

*Figure 5: Number of instructions in each block.*

### 7.2 Interesting cases handled correctly

- **A block that ends because of a branch.** B0 ends with `beq` and B4 ends with `bne`; the instruction after each starts a new block.
- **A block that contains only a branch.** B5 holds a single `beq`. It is a separate block because the `bne` before it ended B4, and the instruction after a branch always starts a new block.
- **Fall-through into a labelled block.** B2 (`else_block`) has no jump at its end, yet B3 (`join_block`) still starts a new block, because a label always starts one. This is needed since other code may jump to `join_block`.
- **A loop.** B4 starts at `loop_header` and ends with a branch back to itself, which is the typical shape of a single-block loop.
- **Unreachable code.** B9 follows a `ret`, so nothing can enter it. The builder still creates it. This is correct: building blocks and removing unreachable ones are separate jobs, as the comment in the source file states.
- **`j` and `ret` as block terminators.** Both are recognised as jumps, so the instruction after each starts a new block.

---

## 8. What This Test Does and Does Not Prove

**What it proves:** the builder places every instruction in the correct block, in the correct order, and cuts the program at every required leader. Comments, blank lines and directives are correctly excluded.

**What the test does not check:**

1. **Control-flow edges.** Successors and predecessors are not built at this stage. They are created by `ControlFlowGraph`, the next stage. For reference, that stage produces the graph in Figure 6 for this input (checked by running it separately; it is not part of this test's output).
2. **Labels.** Each block stores the labels that point at it, but the test does not print them.
3. **Automatic pass/fail.** The test prints "COMPLETED" whenever no exception is thrown. It never compares the blocks with expected values, so a wrong result would still print "COMPLETED". The correctness verified in this report came from comparing the output against the source by hand and with a script, not from the test itself.
4. **Data sections.** The input has no `.data` section, so the rule that ignores labels in data sections is not exercised here.

![Figure 6: Control-flow graph that the next stage builds from these blocks (for reference only; not printed by this test).](images/fig5_expected_cfg.png)

*Figure 6: Control-flow graph that the next stage (`ControlFlowGraph`) builds from these blocks. For reference only; this test does not print it. B9 has no incoming edge, so it is unreachable.*

---

## 9. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Add an automatic check.** Store the expected block list in a file and have the test compare against it, so a wrong split makes the test fail instead of silently printing "COMPLETED".
2. **Print the labels of each block.** This makes the output easier to read and lets the test confirm that labels such as `loop_header` landed on the right block.
3. **Add a data-section case.** Include a `.data` section with labels so that the "ignore data labels" behaviour is tested too.
4. **Add edge cases.** Useful extra inputs are an empty file, a file with a single instruction, a label at the very end of the file with no instruction after it, two labels in a row on the same instruction, and a `call` in the middle of a block.
5. **Test the graph separately.** Add a second test for `ControlFlowGraph` that checks the successor and predecessor lists against the expected graph in Figure 6.

---

## 10. Conclusion

The basic block builder behaves correctly on the test program. The ten leaders are exactly the ones the four rules predict, the ten blocks cover all 19 instructions without overlap, and the output matches an independent rebuild of the project exactly. The main weakness is in the test, not the builder: it has no built-in expected result to compare against, so its "COMPLETED" message is not by itself evidence of correctness. Adding an expected-output comparison and a few edge-case inputs would make this a reliable regression test for the next stages (control-flow graph, dominance, liveness and the optimization passes).
