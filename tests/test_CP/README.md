# RISC-V Copy Propagation (CP): Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Copy propagation over extended basic blocks (`Copy_Prop`)  
**Files analysed:** `Assembly_CP.s` (input), `test_CP.cpp` (test driver), `Result.txt` (output)  
**Not available to me:** `Copy_Prop.h/.cpp` and the other project sources. I did not rebuild or run the project. What I say about how the pass works comes from the test driver's reference implementation, which is written to mirror it (see Section 9).

---

## Executive Summary

A copy is an instruction that only moves a value from one register to another, such as `mv t1, t0`. While both registers still hold that value, a later read of `t1` can read `t0` instead. This does not make the program shorter by itself, but it removes dependencies: the copy often becomes dead, and later passes see the original register. Copies are tracked down an **extended basic block (EBB)**, which is a leader block plus every block below it that has exactly one predecessor, and they are forgotten at every leader.

The test program has **47 instructions in 9 basic blocks**, which form **3 EBBs**. The pass rewrote **16** instructions, replacing **26** register reads by the original register. The instruction count stays 47, because only operands change. Another 7 instructions read a register whose copy was dead or not available on that path, and the pass correctly left them alone. Two chances were missed: `addi t1, t1, 1` (the pass never rewrites a register that the instruction also writes) and `add s11, s10, s10` (the copy `or s10, s8, zero` is a form the pass does not recognise). The test reports these as warnings, not errors.

The output was verified three ways. First, the 16 rewrites are exactly the table in the footer of `Assembly_CP.s`. Second, I wrote my own copy propagation in Python from the rules in the file header, without using project code. It rebuilt the same 3 EBBs, made the same 16 rewrites, and found the same 2 missed chances. Third, I executed the original and the rewritten code along all 9 paths, from 200 random starting states each, with an interpreter that checks registers, memory and everything a branch, call or `ecall` looks at: no differences. When I deliberately introduced a wrong rewrite, the same check caught it. **The output is correct.**

The test is strong: it uses an interpreter where only copies are exact and every other operation is an opaque function of its inputs, so reading the wrong register changes the result. Two things to act on. First, as with the constant-propagation test, the test locks in its own missed chances: it requires exactly 2 warnings and compares against the strict reference, so improving the pass will make it fail until the test is updated. Second, the file says the pass writes the rewritten line in "the file's usual spelling", but the result shows it respelled the whole line, including the destination (`x30` became `t5`), and the test cannot see this (Section 9).

---

## 1. Purpose and Overview

Compilers and earlier passes leave many `mv` instructions behind. Rewriting later reads to the original register shortens dependency chains, lets the copy die, and lets constant propagation and dead-code elimination see through it. The key rule is **safety**: a read may only be redirected while both registers are guaranteed to hold the same value. A copy therefore dies when either register is overwritten, when a call or system call may overwrite it, and when two paths meet.

![Figure 1: What the test does, from assembly file to the five groups of checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to the five groups of checks. Purple boxes are the test's own work; the yellow box is the code under test.*

---

## 2. The Test Input

`Assembly_CP.s` explains its rules in the header (what a copy is, when it dies) and lists the 16 expected rewrites in a table at the end. Every comment says either what is rewritten or why a read is deliberately **not** rewritten.

**Copy forms recognised by the pass:** `mv rd, rs`, `addi rd, rs, 0`, `add rd, rs, zero` and `add rd, zero, rs`.

**What it exercises (the rewritten cases):**

| Instruction | Becomes | What it tests |
| :--- | :--- | :--- |
| `add t2, t1, t1` | `add t2, t0, t0` | Both reads of the same copy are replaced |
| `mv t3, t1` | `mv t3, t0` | A chain: `t3` is a copy of `t0`, not of `t1` |
| `add t4, t3, t2` | `add t4, t0, t2` | Only the register that is a copy changes; `t2` is not a copy |
| `addi t5, t1, 0` | `addi t5, t0, 0` | A copy written as `addi ..., 0`; its own source is rewritten too |
| `add t6, zero, t5` | `add t6, zero, t0` | A copy written as `add zero, rs`; `zero` is never replaced |
| `sw t3, 0(t6)` | `sw t0, 0(t0)` | A store: the value **and** the base register are both rewritten |
| `lw a6, 4(t5)` | `lw a6, 4(t0)` | A load: the base register is rewritten |
| `add a2, t1, t3` | `add a2, t1, t0` | After `t1` is overwritten, only `t3` is still a copy |
| `bne s1, a4, .L_else` | `bne s0, a0, .L_else` | Branch operands are rewritten |
| `add a7, a4, s1` (then arm) | `add a7, a0, s0` | The then arm inherits the copies of `main` |
| `sub a7, a4, s1` (else arm) | `sub a7, a0, s0` | The else arm inherits them too |
| `add s2, s1, s1` (return site) | `add s2, s0, s0` | A copy of a callee-saved register survives the call |
| `add s5, s3, s3` (return site) | `add s5, s4, s4` | A copy made before the call survives it |
| `add x30, x28, x28` | `add x30, x29, x29` | `x`-names are the same registers as the ABI names |
| `add t2, t0, t0` (`.L_loop`) | `add t2, t1, t1` | A new EBB builds its own copies |
| `add t5, a1, a1` (`.L_done`) | `add t5, s9, s9` | A copy made after the loop |

**What it must leave alone (the "NOT rewritten" cases):**

| Instruction | Why it must not change |
| :--- | :--- |
| `addi t1, t1, 1` | Reads and writes `t1`: the pass leaves its own destination alone (a missed chance) |
| `add a3, t3, t5` | `addi t0, t0, 1` overwrote `t0`, so `t3` and `t5` are no longer copies |
| `add a5, a4, a4` | The call clobbers `a4` and `a0` |
| `add s6, s3, s3` (else arm) | `s3 = s4` was made in the other arm |
| `add s7, s1, s1` (`.L_join`) | Two paths meet here: a new EBB starts with nothing known |
| `add s11, s10, s10` | `or s10, s8, zero` is a copy form the pass does not recognise (a missed chance) |
| `add t3, t0, t0` (`.L_loop`) | `addi t1, t1, 1` overwrote `t1`, so the copy `t0 = t1` is dead |
| `add t6, a0, a0` and `add t4, a1, a1` (`.L_after`) | The real `ecall` may have overwritten `a0` and `a1` |

---

## 3. The Test Driver

`test_CP.cpp` performs these steps:

1. Parse the file, build the blocks, the CFG and the EBBs. **Take a snapshot** of every block's instruction text, labels, successors and predecessors.
2. **Compute two expected results with the test's own reference implementation** before the pass runs. The *strict* reference follows the pass's rules. The *broad* reference also rewrites a register that the instruction itself writes, and knows more copy forms: `addi rd, rs, 0` with a zero written differently, `or`/`xor rd, rs, zero`, `sub rd, rs, zero`, and `ori`, `xori`, `slli`, `srli`, `srai` with 0.
3. Run `Copy_Prop().run(ebbs)` while capturing what it prints, and count the "[Copy Propagation] Instruction changed" lines.
4. Print the block and EBB summary and the list of rewritten instructions.
5. **Check 1, exact rewrite:** every instruction must equal what the strict reference predicts. Where the broad reference differs, print a warning (not an error). The number of printed changes must equal the number of changed instructions, and each block keeps its instruction count.
6. **Check 2, shape and operands:** the block list, labels, successors and predecessors are unchanged. For every changed instruction, the mnemonic and operand count are unchanged, and **only operands that are read may change**.
7. **Check 3, meaning preserved:** for every block, take the chain from its EBB leader down to it, and run it before and after the pass from 3 random states with an interpreter. Copies are exact; every other operation is an opaque function of its mnemonic and the **values** it reads; loads and stores use a memory; calls and `ecall` replace the registers they destroy with repeatable random values. The final registers, the memory, and everything a branch, call, `ecall` or `ret` looked at must be equal.
8. **Check 4, second run:** run the pass again; nothing may change.
9. **Check 5, default input only:** exactly the 16 expected rewrites, 9 named instructions that must not change, and exactly 2 warnings.
10. Print "All copy-propagation checks passed" with the warning count. Failures go to the error stream, and the exit code is 0 only when there are none.

---

## 4. Input to the Pass: Blocks, Edges and EBBs

The CFG has 9 blocks. `call helper` has an edge to `helper` but no fall-through edge, and the `ret` in `helper` returns to the return site (B2). The `ecall` at the end of `.L_done` is a real system call (`a7 = 64`), so it falls through to `.L_after`. I rebuilt the blocks and edges from the source; they agree with the EBB listing in `Result.txt`, which is how I know about the `ecall` edge.

| Block | Label | Lines | Instr. | Successors | Predecessors |
| :---: | :--- | :---: | :---: | :--- | :--- |
| B0 | `main` | 13-28 | 16 | B1, B3 | none (entry) |
| B1 | (then arm) | 30-32 | 3 | B8 (call) | B0 |
| B2 | (return site) | 34-37 | 4 | B4 | B8 (ret) |
| B3 | `.L_else` | 40-42 | 3 | B4 | B0 |
| B4 | `.L_join` | 45-49 | 5 | B5 | B2, B3 |
| B5 | `.L_loop` | 51-55 | 5 | B5, B6 | B4, B5 |
| B6 | `.L_done` | 57-61 | 5 | B7 | B5 |
| B7 | `.L_after` | 63-66 | 4 | none (exit `ecall`) | B6 |
| B8 | `helper` | 69-70 | 2 | B2 (ret) | B1 |

A block with exactly one predecessor continues its predecessor's EBB. Every other block starts a new one:

| EBB | Leader | Blocks | Why |
| :---: | :--- | :--- | :--- |
| 0 | B0 `main` | B0, B1, B2, B3, B8 | B1 and B3 have one predecessor each. `helper` (B8) has a single caller, and the return site B2 has a single predecessor, `helper` |
| 1 | B4 `.L_join` | B4 | Two predecessors (B2 and B3) |
| 2 | B5 `.L_loop` | B5, B6, B7 | B5 has two predecessors (B4 and itself). B6 and B7 have one each |

![Figure 2: The control-flow graph grouped into EBBs. Green rows were rewritten (old instruction struck through, new one in bold), blue rows define a copy, orange rows read a register whose copy is not usable, red rows are missed chances, grey rows have nothing to replace.](images/fig3_cfg_ebb_rewritten.png)

*Figure 2: The control-flow graph grouped into EBBs. Green rows were rewritten (old instruction struck through, new one in bold), blue rows define a copy, orange rows read a register whose copy is not usable, red rows are missed chances, grey rows have nothing to replace. Dashed blue is the call, dotted purple the return.*

---

## 5. How the Pass Works

![Figure 3: The steps for one instruction, as the test's reference implements them.](images/fig2_cp_algorithm.png)

*Figure 3: The steps for one instruction, as the test's reference implements them.*

**The copy table.** At the leader of an EBB the table is empty. For each instruction, in this order:

1. **Rewrite the reads.** For every register the instruction reads (including the base register of a load or store, and the value stored), skip `zero` and skip any register the instruction also writes. Otherwise replace the register by its original from the table, if it has one.
2. **Update the table.**
   - **call:** forget every copy that involves `ra`, `t0`-`t6` or `a0`-`a7`. Copies of the saved registers (`s0`-`s11`) survive.
   - **`ecall`:** forget every copy that involves `a0` or `a1`.
   - **An instruction that writes `rd`:** forget every copy where `rd` is the copy **or** the source. Then, if the (already rewritten) instruction is a copy form, record `rd` as a copy of the original of its source. This is why a chain collapses: `t3` is recorded as a copy of `t0`, not of `t1`.

**Between blocks.** When a block ends, its table is handed to each successor that is in the same EBB. A leader starts empty again, so nothing is carried over a join or a loop.

**Register names.** `x28` and `t3` are the same register. The pass and the test compare registers by ABI name.

---

## 6. Expected Result (Hand Derivation)

**EBB 0, block B0.** The copy table after each instruction (`t1=t0` means `t1` is a copy of `t0`):

| Line | Instruction | Table afterwards | Result |
| :---: | :--- | :--- | :--- |
| 13 | `li t0, 5` | empty | unchanged |
| 14 | `mv t1, t0` | t1=t0 | unchanged (defines the copy) |
| 15 | `add t2, t1, t1` | t1=t0 | `add t2, t0, t0` |
| 16 | `mv t3, t1` | t1=t0, t3=t0 | `mv t3, t0` (chain collapses) |
| 17 | `add t4, t3, t2` | same | `add t4, t0, t2` |
| 18 | `addi t5, t1, 0` | t1, t3, t5 = t0 | `addi t5, t0, 0` |
| 19 | `add t6, zero, t5` | t1, t3, t5, t6 = t0 | `add t6, zero, t0` |
| 20 | `sw t3, 0(t6)` | same | `sw t0, 0(t0)` |
| 21 | `lw a6, 4(t5)` | same | `lw a6, 4(t0)` |
| 22 | `addi t1, t1, 1` | t3, t5, t6 = t0 (t1 forgotten) | unchanged (reads and writes `t1`) |
| 23 | `add a2, t1, t3` | same | `add a2, t1, t0` |
| 24 | `addi t0, t0, 1` | **empty** (every copy of `t0` dies) | unchanged |
| 25 | `add a3, t3, t5` | empty | unchanged |
| 26-27 | `mv s1, s0`, `mv a4, a0` | s1=s0, a4=a0 | unchanged |
| 28 | `bne s1, a4, .L_else` | same | `bne s0, a0, .L_else` |

**The rest of EBB 0.** B1 and B3 both start from B0's table {s1=s0, a4=a0}. In B1, `add a7, a4, s1` becomes `add a7, a0, s0`. `mv s3, s4` adds s3=s4. `call helper` forgets a4=a0 (caller-saved) but keeps s1=s0 and s3=s4. In B8, `li t4, 9` writes `t4`, which no copy involves. In B2, `add s2, s1, s1` becomes `add s2, s0, s0`, `add a5, a4, a4` stays (the call destroyed a4 and a0), and `add s5, s3, s3` becomes `add s5, s4, s4`. In B3, `sub a7, a4, s1` becomes `sub a7, a0, s0`, and `add s6, s3, s3` stays, because s3=s4 exists only on the then-arm path.

**EBB 1 (B4, empty table).** `add s7, s1, s1` stays. `mv x28, x29` records x28=x29. `add x30, x28, x28` becomes a read of `x29` (that is, `t4`). `or s10, s8, zero` is not a recognised copy, so `s10` is simply forgotten, and `add s11, s10, s10` stays.

**EBB 2 (B5, B6, B7).** In B5, `mv t0, t1` records t0=t1, `add t2, t0, t0` becomes `add t2, t1, t1`, and `addi t1, t1, 1` writes `t1`, which kills t0=t1, so `add t3, t0, t0` and `bnez t3` stay. B6 starts with an empty table: `mv a1, s9` records a1=s9, `add t5, a1, a1` becomes `add t5, s9, s9`, `mv a0, s9` records a0=s9, and the `ecall` forgets both. In B7, `add t6, a0, a0` and `add t4, a1, a1` stay.

**Total: 9 (B0) + 1 (B1) + 2 (B2) + 1 (B3) + 1 (B4) + 1 (B5) + 1 (B6) = 16 rewrites, with 26 register reads replaced.**

![Figure 4: How long each copy lives in B0. A read of the register while its bar is open is rewritten; after the bar ends it is not.](images/fig4_copy_lifetimes.png)

*Figure 4: How long each copy lives in B0. A read of the register while its bar is open is rewritten. `addi t1, t1, 1` ends the life of `t1 = t0`, and `addi t0, t0, 1` ends the life of every copy of `t0`.*

---

## 7. Reading the Result

`Result.txt` has these parts:

1. **Header:** the input path, "Basic blocks: 9   EBBs: 3", and the three EBBs with their leaders and members.
2. **Rewritten instructions:** the 16 rewrites, listed block by block in program order, each as `old -> new`.
3. **Warnings:** two "could become" lines for rewrites that only the broad reference makes.
4. **Counts and verdict:** "Execution paths compared before/after: 9", "Expected rewrite table checked for the default input.", and "All copy-propagation checks passed (2 warning(s))."

The "[Copy Propagation] Instruction changed" lines that the pass prints are captured by the test and only counted, so they are not in the result. The "passed" line is printed only when no check failed, and failures go to the error stream, so a result containing that line is a reliable sign of success.

One line deserves a close look: `B4: add x30, x28, x28 -> add t5, t4, t4`. The pass wrote the whole instruction in ABI names, including the destination, which was `x30` and is now `t5`. The footer of the input file expects `add x30, x29, x29`. These are the same registers, so the program means the same thing (Section 9, limit 1).

---

## 8. Result Analysis

### 8.1 Instruction-by-instruction comparison

| Line | Block | Instruction | Fate | Reason |
| :---: | :---: | :--- | :---: | :--- |
| 13 | B0 | `li t0, 5` | kept | No register is read |
| 14 | B0 | `mv t1, t0` | kept | Defines the copy t1 = t0 (source t0 is already the original) |
| 15 | B0 | `add t2, t1, t1` | **rewritten** → `add t2, t0, t0` | both reads of t1 become t0 |
| 16 | B0 | `mv t3, t1` | **rewritten** → `mv t3, t0` | t1 is a copy of t0 |
| 17 | B0 | `add t4, t3, t2` | **rewritten** → `add t4, t0, t2` | t3 is a copy of t0 (resolved through the chain); t2 is not a copy |
| 18 | B0 | `addi t5, t1, 0` | **rewritten** → `addi t5, t0, 0` | t1 is a copy of t0 |
| 19 | B0 | `add t6, zero, t5` | **rewritten** → `add t6, zero, t0` | t5 is a copy of t0 (chain) |
| 20 | B0 | `sw t3, 0(t6)` | **rewritten** → `sw t0, 0(t0)` | Value t3 and base t6 are both copies of t0 |
| 21 | B0 | `lw a6, 4(t5)` | **rewritten** → `lw a6, 4(t0)` | Base t5 is a copy of t0 |
| 22 | B0 | `addi t1, t1, 1` | kept | Reads and writes t1: the pass leaves its own destination alone (missed chance; t1 is a copy of t0 here) |
| 23 | B0 | `add a2, t1, t3` | **rewritten** → `add a2, t1, t0` | t1 is no longer a copy, t3 still is |
| 24 | B0 | `addi t0, t0, 1` | kept | Reads and writes t0; t0 is not a copy. It overwrites t0, so every copy of t0 dies |
| 25 | B0 | `add a3, t3, t5` | kept | Table is empty: t3 and t5 were copies of the old t0 |
| 26 | B0 | `mv s1, s0` | kept | Defines the copy s1 = s0 |
| 27 | B0 | `mv a4, a0` | kept | Defines the copy a4 = a0 |
| 28 | B0 | `bne s1, a4, .L_else` | **rewritten** → `bne s0, a0, .L_else` | s1 = s0 and a4 = a0 |
| 30 | B1 | `add a7, a4, s1` | **rewritten** → `add a7, a0, s0` | Then-arm inherits main's copies |
| 31 | B1 | `mv s3, s4` | kept | Defines the copy s3 = s4 |
| 32 | B1 | `call helper` | kept | Call: forgets all caller-saved copies; s1 = s0 and s3 = s4 survive |
| 34 | B2 | `add s2, s1, s1` | **rewritten** → `add s2, s0, s0` | s1 = s0 survives the call |
| 35 | B2 | `add a5, a4, a4` | kept | The call clobbered a4 and a0 |
| 36 | B2 | `add s5, s3, s3` | **rewritten** → `add s5, s4, s4` | s3 = s4 survives the call |
| 37 | B2 | `j .L_join` | kept | Jump |
| 40 | B3 | `sub a7, a4, s1` | **rewritten** → `sub a7, a0, s0` | Else-arm inherits main's copies |
| 41 | B3 | `add s6, s3, s3` | kept | s3 = s4 belongs to the then-arm, not to this path |
| 42 | B3 | `j .L_join` | kept | Jump |
| 45 | B4 | `add s7, s1, s1` | kept | New EBB: the table starts empty, although s1 = s0 holds on both paths |
| 46 | B4 | `mv x28, x29` | kept | Defines the copy x28 = x29 |
| 47 | B4 | `add x30, x28, x28` | **rewritten** → `add t5, t4, t4` | x28 = x29 (spelled with ABI names by the pass) |
| 48 | B4 | `or s10, s8, zero` | kept | `or rd, rs, zero` is a copy form the pass does not recognise |
| 49 | B4 | `add s11, s10, s10` | kept | s10 is not known to be a copy of s8 (missed chance) |
| 51 | B5 | `mv t0, t1` | kept | Defines the copy t0 = t1 |
| 52 | B5 | `add t2, t0, t0` | **rewritten** → `add t2, t1, t1` | t0 = t1 |
| 53 | B5 | `addi t1, t1, 1` | kept | Reads and writes t1; t1 is not a copy. It overwrites t1, so the copy t0 = t1 dies |
| 54 | B5 | `add t3, t0, t0` | kept | The `addi t1, t1, 1` killed the copy t0 = t1 |
| 55 | B5 | `bnez t3, .L_loop` | kept | Reads t3, which is not a copy |
| 57 | B6 | `mv a1, s9` | kept | Defines the copy a1 = s9 |
| 58 | B6 | `add t5, a1, a1` | **rewritten** → `add t5, s9, s9` | a1 = s9 |
| 59 | B6 | `mv a0, s9` | kept | Defines the copy a0 = s9 |
| 60 | B6 | `li a7, 64` | kept | No register is read |
| 61 | B6 | `ecall` | kept | System call: forgets a0 and a1 |
| 63 | B7 | `add t6, a0, a0` | kept | The ecall may have overwritten a0 |
| 64 | B7 | `add t4, a1, a1` | kept | The ecall may have overwritten a1 |
| 65 | B7 | `li a7, 93` | kept | No register is read |
| 66 | B7 | `ecall` | kept | System call |
| 69 | B8 | `li t4, 9` | kept | No register is read |
| 70 | B8 | `ret` | kept | Return |

All 47 fates match the expected table in the source file and my independent calculation.

### 8.2 What changed and what did not

![Figure 5: Instructions per block by fate, and totals.](images/fig5_counts.png)

*Figure 5: Instructions per block by fate (left), and the totals (right). "Nothing to replace" covers `li`, jumps, calls, returns, `ecall`, and instructions that read a register that is not a copy.*

| Quantity | Before | After |
| :--- | :---: | :---: |
| Basic blocks | 9 | 9 |
| EBBs | 3 | 3 |
| CFG edges | 10 | 10 |
| Instructions | 47 | 47 |
| Copy instructions (`mv`, `addi ,0`, `add ,zero`) | 11 | 11 |
| Instructions with a rewritten read | 0 | 16 |
| Register reads replaced | 0 | 26 |

The three copy instructions that were rewritten (`mv t3`, `addi t5`, `add t6`) are still copies afterwards, now of `t0`, so the number of copy instructions does not change. They only become dead later, when a dead-code pass finds that nothing reads `t1`, `t3`, `t5` or `t6` any more.

### 8.3 Interesting cases handled correctly

- **A chain in one pass.** `t1`, `t3`, `t5` and `t6` all end up as copies of `t0`, because each new copy is recorded as a copy of the **original** of its source, not of the copy.
- **Operands that are not read stay put.** The destination is never rewritten, `zero` is never rewritten, and in `add t4, t3, t2` only `t3` changes.
- **Memory instructions.** In `sw t0, 0(t0)` both the value and the base register are rewritten. In `lw a6, 4(t0)` the base is rewritten and the destination is not.
- **One copy dies, another lives.** After `addi t1, t1, 1`, `add a2, t1, t3` becomes `add a2, t1, t0`: `t1` is no longer a copy, `t3` still is.
- **An overwritten original kills every copy.** `addi t0, t0, 1` makes `add a3, t3, t5` unsafe, and it is correctly left alone. Replacing it by `t0` would read the new value.
- **A call kills only what it can destroy.** `s1 = s0` and `s3 = s4` survive `call helper`, `a4 = a0` does not.
- **The two arms are independent.** `s3 = s4` is made in the then arm, so the else arm's `add s6, s3, s3` is correctly left alone.
- **A join starts empty.** `add s7, s1, s1` is left alone even though `s1 = s0` holds on both paths. That is cautious, not wrong (Section 9, limit 5).
- **A loop.** In `.L_loop`, `t0 = t1` holds for one instruction and is killed by `addi t1, t1, 1`.
- **A real system call.** `mv a0, s9` is recorded and then the `ecall` forgets it, so the later reads of `a0` and `a1` are not rewritten.
- **`x`-names.** `add x30, x28, x28` is understood to read `t3` and write `t5`, and the rewritten reads still name the correct register.

![Figure 6: Why 9 instructions that read a register were not rewritten, and whether that was right.](images/fig6_not_rewritten.png)

*Figure 6: Why 9 instructions that read a register were not rewritten, and whether that was right. Seven are correct. Two are missed chances.*

---

## 9. What This Test Does and Does Not Prove

**What it proves:** the pass rewrites exactly the reads that are copies, with the right original register; it only changes operands that are read; it forgets copies at every overwrite, call, `ecall` and leader; blocks, labels and edges stay the same; the rewritten paths compute the same registers, memory and observed values as the originals; and a second run is a no-op. The expected list is checked against the test's own reference, the file footer, my independent Python recomputation, and my own execution of all 9 paths from 200 random starts each (zero differences, and a deliberately wrong rewrite was detected).

**Limits:**

1. **The spelling of the rewritten line is not verified, and the result contradicts the file.** The input file says "the file's usual spelling is used", and its footer shows `add x30, x29, x29`. The result shows `add t5, t4, t4`: the pass respelled the destination as well as the sources. The meaning is the same, so there is no bug in the program's behaviour. But the test compares everything after converting registers to ABI names (the reference even builds an `x`-spelled line and then converts it back), so it can never notice the spelling. Also, because of this, the test's rule that "only operands that are read may change" is checked on converted names and would not notice a destination being respelled. The comments in the input file and the behaviour should be made to agree, or the spelling should be tested.
2. **The warnings lock in the missed chances.** The test requires exactly 2 warnings, compares each instruction with the strict reference, and requires `addi t1, t1, 1` and `add s11, s10, s10` to stay unchanged. If the pass is improved (rewriting a register it also writes, or recognising `or ..., zero`), these checks fail at once. Until the test is updated, the warnings cannot be acted on.
3. **Most copy forms are never tried.** The input contains four copy forms (`mv`, `addi ,0`, `add ,zero` both ways) and one unrecognised form (`or`). Never exercised: `xor`, `sub rd, rs, zero`, `ori`, `xori`, `slli`, `srli` and `srai` with 0, compressed forms such as `c.mv`, and floating-point copies (`fmv.s`, `fmv.d`). The test's register list has no floating-point registers at all, so a floating-point copy cannot even be expressed.
4. **The reference and the pass share a design.** The reference follows the same rules (the same caller-saved list, `ecall` forgets `a0` and `a1`, a register the instruction writes is not rewritten) and uses the project's register-name helper, call detection, and the CFG and EBB structure. A mistake in a shared piece would affect both sides. The execution check is the independent guard, but it uses the same model of calls and `ecall`. My rebuild of the EBBs and rewrites in separate code gave an identical result, but it makes the same assumptions.
5. **EBB scope is a design limit.** Everything is forgotten at a leader, so `add s7, s1, s1` is left alone even though `s1 = s0` holds on both paths into `.L_join`. The same applies to copies made before a loop and not changed inside it. This is a missed optimisation by design, and no warning mentions it, because the broad reference has the same limit.
6. **A system call is assumed to change only `a0` and `a1`.** This matches the comment in the input, but a different system call could change other registers. It is not tested.
7. **Narrow variety around calls and loops.** Not covered: a callee that writes a register that is a copy or a source in the caller's EBB (for example `helper` writing `s1`, which would violate the calling convention but must still kill the copy, since `helper` is in the same EBB), a helper with two callers (which would make `helper` a leader and break the chain through the call), a call to an external function, `jal` and `jalr`, a loop whose body does not change a copy, and a copy whose source is overwritten by a load.
8. **Memory is modelled but only lightly.** One store and one load are in the input. The check would catch a wrong base register, but a store followed by a load through different copies of the same address, byte and halfword accesses, and stores through `sp` are not covered.
9. **The written program is never produced.** Unlike the dead-code test, this test does not write the assembly and read it back. Because comparisons strip comments and normalise spelling, it would also not notice if a comment or the indentation were lost in a rewrite. I could not inspect this, as I did not have the pass.
10. **The pass's printed text is part of the test.** The test counts lines containing "[Copy Propagation] Instruction changed", so changing that message makes the test fail.
11. **The banner is printed even on failure.** "COPY PROPAGATION TEST COMPLETED" appears whatever the result. The reliable success signs are the "All copy-propagation checks passed" line and exit code 0.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Settle the spelling.** Decide whether the pass should keep the spelling of each operand, or always write ABI names. Then make the file's comment and footer match, and make the test compare the actual text of the rewritten line, at least for the `x`-name case.
2. **Decide on the two missed chances.** Rewriting a read of a register that the instruction also writes (`addi t1, t1, 1` into `addi t1, t0, 1`) is safe and cheap. Recognising `or`, `xor`, `sub` and the shifts with zero adds more copies. If yes, update the test at the same time: use the broad reference as the expected result, change the expected counts, and drop the "exactly 2 warnings" rule. If no, say so in the test and the file header so the warnings stop looking like open problems.
3. **Add the missing copy forms to the input,** one each, with a read after them: `xor rd, rs, zero`, `sub rd, rs, zero`, `ori rd, rs, 0`, `slli rd, rs, 0`, a compressed `c.mv` if the parser supports it, and a floating-point move if floating-point copies should be handled.
4. **Add call and loop cases:** a helper that overwrites a register that a copy depends on, a helper with two callers, a call to an external function, `jal` and `jalr`, and a loop in which a copy made before the loop is not changed inside it (and say whether it is expected to be rewritten).
5. **Add a join where both paths agree** on a copy, to record whether the pass is expected to rewrite it, since today no test shows the decision.
6. **Add a second kind of system call** (for example one that returns in `a0` only) and decide whether other argument registers should be forgotten.
7. **Fix the banner.** Print a failure banner instead of "COMPLETED" when any check fails.
8. **Write the program out and read it back,** as the dead-code test does, and compare the text including comments and indentation.
9. **Stop depending on the pass's message text.** Let the pass report the number of rewrites, so the test does not have to count printed lines.
10. **Run the passes as a pair or a trio.** Copy propagation followed by dead-code elimination should remove `mv t1, t0` and its copies once nothing reads them. Copy propagation before constant folding also lets the folding pass see through `mv`: after this pass, `add t2, t0, t0` reads `t0` directly, so it can be folded even though the folding pass does not evaluate `mv` itself.

---

## 11. Conclusion

The copy propagation pass behaves correctly on the test program. It rewrites exactly the 16 instructions whose reads are copies, replacing 26 register reads by the original register, including a chain of copies, the value and base register of a store, a load base, a branch, a copy made through `addi ,0` and `add ,zero`, a copy that survives a call, and a copy made with `x`-names. It leaves alone everything it must: copies killed by an overwrite, a call, an `ecall`, the other arm of a branch, a join or a loop, and every register that is not a copy. Blocks, labels and edges are untouched, a second run changes nothing, and the rewritten paths compute the same registers, memory and observed values as the originals. The output matches the expected table, an independent recomputation, and an execution check on every path. Two things to act on: the test and its two warnings are tied together, so improving the pass means updating the test first; and the pass respells whole lines in ABI names while the input file says otherwise, which the test cannot see. Widening the copy forms and the call and loop cases would make this a dependable regression test for the passes that follow.
