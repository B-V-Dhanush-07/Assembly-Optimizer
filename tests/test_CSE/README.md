# RISC-V Common Subexpression Elimination (CSE): Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Common subexpression elimination over extended basic blocks (`Elim_Commom_SubExp`)  
**Files analysed:** `Assembly_CSE.s` (input), `test_CSE.cpp` (test driver), `Result.txt` (output)  

---

## Executive Summary

Common subexpression elimination finds an instruction that computes a value some register **already holds**, and replaces it with a plain `mv rd, holder`. Two computations match when they have the same operation and the same operand **values** (not names). Values are remembered down an **extended basic block (EBB)**, which is a leader block plus every block below it that has exactly one predecessor, and they are forgotten at every leader.

The test program has **51 instructions in 7 basic blocks**, which form **2 EBBs**. The pass rewrote **12** instructions into `mv`. The instruction count stays 51, because each rewrite replaces an instruction in place. Of the 43 instructions that compute a register value (`li`, `mv`, ALU operations and `lw`), 12 were replaced, 30 were correctly kept, and 1 was missed (`addi a5, t0, 0x5`, the same constant as `addi a3, t0, 5` but spelled differently). The test reports the miss as a warning, not an error. The other 8 instructions are stores, branches, jumps, a call, a return and two `ecall`s, which are never rewritten.

The output was verified four ways. First, the 12 rewrites are exactly the table in the footer of `Assembly_CSE.s`. Second, I wrote my own value numbering in Python without using any project code. It rebuilt the same 2 EBBs and made the same 12 rewrites with the same holders. Third, I ran the original and the rewritten code with real 64-bit arithmetic from random starting registers along every path through every EBB (7 paths, 200 random starts each) and along the two whole-program paths (through the call and through the else arm): the final registers, memory and everything seen by branches, calls and `ecall`s were identical every time. Fourth, I forced a wrong `mv` onto 11 of the instructions that the pass leaves alone; the executor caught every one (200 of 200 starts), which shows that those "must stay" cases are real traps. **The output is correct.**

The test is strong: it computes the expected result with its own reference, compares every instruction, checks that only computations were touched and only into a `mv` of the same register, executes the paths before and after, and checks a second run. Three things deserve attention. The pass is safe but leaves two more rewrites on the table beyond the warning (a load after an unrelated store, and a value whose first holder was overwritten but is still held by two other registers). The test fixes all three as "must not change", so improving the pass will fail the test. The test also never exercises a loop, most mnemonics, or a copy that keeps an old operand value (Sections 9 and 10).

---

## 1. Purpose and Overview

Programs often compute the same value twice, and reading a register that already holds it is cheaper than computing it again, and much cheaper than loading it again from memory. Replacing `add t3, t0, t1` by `mv t3, t2` removes the second addition. The key rule is **safety**: the holder must still contain the value when the later instruction runs. That is why the pass forgets an entry when its holder is overwritten, forgets every remembered load at a store, a call or an `ecall`, forgets the caller-saved registers at a call, and forgets everything at a point where two paths meet.

![Figure 1: What the test does, from assembly file to the five groups of checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to the five groups of checks. Purple boxes are the test's own work; the yellow box is the code under test.*

---

## 2. The Test Input

`Assembly_CSE.s` is designed so that every comment says either which earlier computation an instruction repeats, or why it is deliberately **not** replaced. Its header explains the matching rules, and a table at the end lists the 12 expected rewrites.

**What it exercises (the replaced cases):**

| Instruction | Becomes | What it tests |
| :--- | :---: | :--- |
| `add t3, t0, t1` | `mv t3, t2` | The plain case: same operation, same operands |
| `add t4, t1, t0` | `mv t4, t2` | Operands swapped: `add` is commutative |
| `sub a2, t0, t1` | `mv a2, t5` | A match after a near miss (`sub t6, t1, t0` in between is not one) |
| `addi a4, t0, 5` | `mv a4, a3` | Same register and same immediate |
| `li s3, 100` | `mv s3, s2` | A constant load matches an earlier identical constant load |
| `add s5, s3, s3` | `mv s5, s4` | Matches `add s4, s2, s2` by **value**, although the register names differ |
| `lw s7, 0(a0)` | `mv s7, s6` | A repeated load from the same address |
| `add s10, t0, t1` | `mv s10, t3` | Matches an entry created **after** `t0` changed; the old entry is not used |
| `add a6, t0, t1` (then arm) | `mv a6, t3` | The then-arm inherits the table of `main` |
| `add a1, s2, s4` (return site) | `mv a1, s0` | The holder `s0` is a saved register, so it survives the call |
| `add a5, t0, t1` (else arm) | `mv a5, t3` | The else-arm also inherits the table of `main` |
| `lw a3, 0(sp)` (`.L_join`) | `mv a3, a2` | A fresh EBB builds its own table |

**What it must leave alone (the "NOT replaced" cases):**

| Instruction | Why it must not change |
| :--- | :--- |
| `sub t6, t1, t0` | `sub` is not commutative, so this is a different value from `t0 - t1` |
| `addi a5, t0, 0x5` | Same constant as `5`, spelled differently. Not recognised (a missed chance, reported as a warning) |
| `lw s8, 4(a0)` | Different offset |
| `lw s9, 0(a0)` | The `sw` before it forgets every earlier load |
| `add t3, t1, t0` | `t0` has just changed, so this is a new value |
| `add a7, t0, t1` | Its holder `t3` was overwritten by `li t3, 9` |
| `or a4, s2, s4` | Its holder `t6` was destroyed by the call |
| `lw a2, 16(s2)` | A call forgets every earlier load |
| `xor a3, s2, s4` | The matching `xor` is in the other arm |
| `add a0, t0, t1` (`.L_join`) | Two paths meet here, and the one through the call has lost `t0` and `t1` |
| `lw a4, 0(sp)` (`.L_after`) | The `ecall` forgets loads |
| `add t6, t0, t1`, `sub t4, t0, t1` (`.L_after`) | The `ecall` may have overwritten `a0` and `a1`, which held them |

---

## 3. The Test Driver

`test_CSE.cpp` performs these steps:

1. Parse the file, build the blocks, the CFG and the EBBs. **Take a snapshot** of every block's instruction text, labels, successors and predecessors.
2. **Compute two expected results with the test's own reference implementation** before the pass runs. Each register is mapped to a symbolic expression text such as `add(init:t0,init:t1)`, so two registers hold the same value exactly when the texts are equal. The *strict* reference compares immediates as text. The *broad* reference also treats `5` and `0x5` as the same number.
3. Run `Elim_Commom_SubExp().run(ebbs)` while capturing what it prints, and count the "[Common Subexpression Elimination] Instruction changed" lines.
4. Print the block and EBB summary and the list of replaced instructions.
5. **Check 1, exact rewrite:** every instruction must equal what the strict reference predicts. Where the broad reference would replace more, print a warning (not an error). Also, the number of printed changes must equal the number of changed instructions, and each block must keep its instruction count.
6. **Check 2, shape:** the block list, labels, successors and predecessors are unchanged. Only computations may change, and each change must be a `mv` into the same register that the instruction wrote.
7. **Check 3, meaning preserved:** for every block, take the chain from its EBB leader down to it, and run it before and after the pass from 3 pseudo-random register states, with a model of memory. A call or `ecall` replaces the registers it destroys with a repeatable pseudo-random value and clears memory. Registers, memory, and everything seen by branches, calls, `ret` and `ecall` must be equal.
8. **Check 4, second run:** run the pass again. A `mv` may turn into another `mv` (a copy of a copy), but nothing else may change.
9. **Check 5, default input only:** exactly the 12 expected rewrites, 14 named instructions that must not change, and exactly 1 warning.
10. Print "All common-subexpression checks passed" with the warning count. Failures go to the error stream, and the exit code is 0 only when there are none.

---

## 4. Input to the Pass: Blocks, Edges and EBBs

The CFG has 7 blocks. `call helper` has an edge to `helper` but no fall-through edge, and the `ret` in `helper` returns to the return site (B2). I rebuilt the blocks from the source; the block and EBB listing agrees with `Result.txt`. The edge B4 → B5 and the missing exit edge from B5 are my reading of that listing: the first `ecall` (`a7 = 64`, a write) continues to the next block, and the last one (`a7 = 93`, exit) ends the program.

| Block | Label | Lines | Instr. | Successors | Predecessors |
| :---: | :--- | :---: | :---: | :--- | :--- |
| B0 | `main` | 14-36 | 23 | B1, B3 | none (entry) |
| B1 | (then arm) | 38-45 | 8 | B6 (call) | B0 |
| B2 | (return site) | 47-50 | 4 | B4 | B6 (ret) |
| B3 | `.L_else` | 53-55 | 3 | B4 | B0 |
| B4 | `.L_join` | 58-63 | 6 | B5 | B2, B3 |
| B5 | `.L_after` | 65-69 | 5 | none (exit `ecall`) | B4 |
| B6 | `helper` | 72-73 | 2 | B2 (ret) | B1 |

A block with exactly one predecessor continues its predecessor's EBB. Every other block starts a new one:

| EBB | Leader | Blocks | Why |
| :---: | :--- | :--- | :--- |
| 0 | B0 `main` | B0, B1, B2, B3, B6 | B1 and B3 have one predecessor each. `helper` (B6) has a single caller, and the return site B2 has a single predecessor, `helper` |
| 1 | B4 `.L_join` | B4, B5 | B4 has two predecessors (B2 and B3). B5 has one (B4) |

![Figure 2: The control-flow graph grouped into EBBs. Green rows were replaced (old instruction struck through, new one in bold), orange rows look like a repeat but were kept, grey rows are first-time computations, stores and control instructions.](images/fig2_cfg_ebb_replaced.png)

*Figure 2: The control-flow graph grouped into EBBs. Green rows were replaced (old instruction struck through, new one in bold), orange rows look like a repeat but were kept, grey rows are first-time computations, stores and control instructions. Dashed blue is the call, dotted purple the return.*

---

## 5. How the Pass Works

![Figure 3: The steps for one EBB, as the test's reference implements them.](images/fig3_cse_algorithm.png)

*Figure 3: The steps for one EBB, as the test's reference implements them.*

**The table of known computations.** At the leader of an EBB the table is empty. Each entry says "this operation on these operand values is held by this register". Each instruction is then handled in this order:

- **call, `tail`:** forget the entries held by `ra`, `t0`-`t6` and `a0`-`a7`, and give those registers new unknown values. Forget every load. The saved registers (`s0`-`s11`) are kept.
- **`ecall`:** the same for `a0` and `a1` only, and forget every load.
- **Store, atomic, fence:** forget every load. Registers are unchanged.
- **Branch, jump, `ret`, `nop`, or a write to `x0`:** nothing changes.
- **A computation** (`li`, `lui`, `mv`, ALU operations, loads): build the key from the operation and the operand **values**. For a commutative operation (`add`, `mul`, `and`, `or`, `xor`, `addw`, `mulw`) the two operands are put in a fixed order. A load's key also holds the base value, the offset and a counter that changes at every store, call and `ecall`. If another register already holds the key, rewrite as `mv rd, holder`. Otherwise record `rd` as the holder. In both cases the old entries held by `rd` die.

**Between blocks.** When a block ends, its table is handed to each successor that is in the same EBB. A leader starts empty again, so nothing is carried over a join.

---

## 6. Expected Result (Hand Derivation)

**EBB 0** (B0, then B1, B6 and B2 along the call, and B3 from B0):

| Step | Table after it | Result |
| :--- | :--- | :--- |
| `add t2, t0, t1` | t2 holds t0+t1 | first, kept |
| `add t3, t0, t1` | t2 already holds it | `mv t3, t2` |
| `add t4, t1, t0` | same value, operands swapped | `mv t4, t2` |
| `sub t5, t0, t1` | t5 holds t0-t1 | first, kept |
| `sub t6, t1, t0` | t6 holds t1-t0 (a different value) | kept |
| `sub a2, t0, t1` | t5 holds it | `mv a2, t5` |
| `addi a3, t0, 5`, `addi a4, t0, 5` | a3 holds t0+5 | kept, then `mv a4, a3` |
| `addi a5, t0, 0x5` | `0x5` is not recognised as `5` | kept (missed) |
| `li s2, 100`, `li s3, 100` | s2 holds the constant 100 | kept, then `mv s3, s2` |
| `add s4, s2, s2`, `add s5, s3, s3` | s3 has the same value as s2 | kept, then `mv s5, s4` |
| `lw s6, 0(a0)`, `lw s7, 0(a0)` | s6 holds the load | kept, then `mv s7, s6` |
| `lw s8, 4(a0)` | different offset | kept |
| `sw s8, 8(a0)` | every load forgotten | kept |
| `lw s9, 0(a0)` | load counter has moved on | kept |
| `addi t0, t0, 1` | t0 has a new value | kept |
| `add t3, t1, t0` | t3 holds t1+t0 (new value) | kept |
| `add s10, t0, t1` | t3 holds it | `mv s10, t3` |
| `mul s11, t0, t1` | s11 holds t0*t1 | kept |
| `beq s11, zero, .L_else` | none | the table goes to B1 and B3 |
| **B1:** `add a6, t0, t1` | t3 holds it | `mv a6, t3` |
| `li t3, 9` | t3 is overwritten, its entry dies | kept |
| `add a7, t0, t1` | nobody holds it now | kept |
| `xor a2, s2, s4`, `add s0, s2, s4`, `or t6, s2, s4` | held by a2, s0, t6 | kept |
| `lw s1, 16(s2)`, `call helper` | t- and a-registers and loads forgotten; s0-s11 stay | the table goes to B6 |
| **B6:** `li t5, 1`, `ret` | none | kept; the table goes to B2 |
| **B2:** `add a1, s2, s4` | s0 holds it | `mv a1, s0` |
| `or a4, s2, s4` | its holder t6 was destroyed | kept |
| `lw a2, 16(s2)` | the call forgot loads | kept |
| **B3** (from B0): `add a5, t0, t1` | t3 holds it | `mv a5, t3` |
| `xor a3, s2, s4` | the xor is in the other arm | kept |

**EBB 1** (B4, empty table): `add a0, t0, t1` is the first computation. `sub a1, t0, t1` is recorded. `lw a2, 0(sp)` is recorded and the second `lw a3, 0(sp)` becomes `mv a3, a2`. The `ecall` at the end forgets `a0`, `a1` and every load. In **B5** (table inherited from B4): `lw a4, 0(sp)` stays (loads forgotten), `add t6, t0, t1` stays (its holder `a0` was overwritten), `sub t4, t0, t1` stays (its holder `a1` was overwritten).

**Total: 8 (B0) + 1 (B1) + 1 (B2) + 1 (B3) + 1 (B4) = 12 rewrites.**

![Figure 4: Which registers share a value after the pass, and what breaks a link.](images/fig4_value_sharing.png)

*Figure 4: Which registers share a value after the pass. Blue boxes are the first holder, green boxes are registers that now copy it. Orange boxes are the events that break sharing (a store, a change of `t0`, a call, an `ecall`), and red dashed boxes are registers that could have shared but do not.*

---

## 7. Reading the Output

`Result.txt` has these parts:

1. **Header:** the input path, "Basic blocks: 7   EBBs: 2", and the two EBBs with their leaders and members.
2. **Replaced instructions:** the 12 rewrites, listed block by block in program order, each as `old -> new`.
3. **Warning:** one "could become `mv a5, a3`" line, for the instruction the broad reference can replace but the pass does not.
4. **Counts and verdict:** "Execution paths compared before/after: 7", "Expected replacement table checked for the default input.", and "All common-subexpression checks passed (1 warning(s))."

The "[Common Subexpression Elimination] Instruction changed" lines that the pass prints are captured by the test and only counted, so they are not in the output. The "passed" line is printed only when no check failed, and failures go to the error stream, so a captured `Result.txt` containing that line is a reliable sign of success.

---

## 8. Result Analysis

### 8.1 Instruction-by-instruction comparison

"First" means the first time that value is computed in the EBB, so there is nothing to reuse.

| Line | Block | Instruction | Fate | Reason |
| :---: | :---: | :--- | :---: | :--- |
| 14 | B0 | `add t2, t0, t1` | first | t2 becomes the holder |
| 15 | B0 | `add t3, t0, t1` | **replaced** → `mv t3, t2` | Same expression |
| 16 | B0 | `add t4, t1, t0` | **replaced** → `mv t4, t2` | Operands swapped; `add` is commutative |
| 17 | B0 | `sub t5, t0, t1` | first | t5 becomes the holder |
| 18 | B0 | `sub t6, t1, t0` | kept | `sub` is not commutative |
| 19 | B0 | `sub a2, t0, t1` | **replaced** → `mv a2, t5` | Same as t5 |
| 20 | B0 | `addi a3, t0, 5` | first | a3 becomes the holder |
| 21 | B0 | `addi a4, t0, 5` | **replaced** → `mv a4, a3` | Same register and immediate |
| 22 | B0 | `addi a5, t0, 0x5` | **missed** | Same value as line 20, spelled `0x5` |
| 23 | B0 | `li s2, 100` | first | s2 holds the constant |
| 24 | B0 | `li s3, 100` | **replaced** → `mv s3, s2` | Same constant |
| 25 | B0 | `add s4, s2, s2` | first | s4 becomes the holder |
| 26 | B0 | `add s5, s3, s3` | **replaced** → `mv s5, s4` | s3 has the same value as s2 |
| 27 | B0 | `lw s6, 0(a0)` | first | s6 becomes the holder |
| 28 | B0 | `lw s7, 0(a0)` | **replaced** → `mv s7, s6` | Same address, no store between |
| 29 | B0 | `lw s8, 4(a0)` | kept | Different offset |
| 30 | B0 | `sw s8, 8(a0)` | kept | Store: forgets every load |
| 31 | B0 | `lw s9, 0(a0)` | kept | A store came between (see 8.3) |
| 32 | B0 | `addi t0, t0, 1` | first | t0 now holds a new value |
| 33 | B0 | `add t3, t1, t0` | kept | New value: t0 changed. t3 becomes the holder |
| 34 | B0 | `add s10, t0, t1` | **replaced** → `mv s10, t3` | Matches line 33 |
| 35 | B0 | `mul s11, t0, t1` | first | s11 becomes the holder |
| 36 | B0 | `beq s11, zero, .L_else` | kept | Branch |
| 38 | B1 | `add a6, t0, t1` | **replaced** → `mv a6, t3` | Then-arm inherits the table |
| 39 | B1 | `li t3, 9` | first | Overwrites t3: the entry it held dies |
| 40 | B1 | `add a7, t0, t1` | kept | The holder t3 is gone (see 8.3) |
| 41 | B1 | `xor a2, s2, s4` | first | a2 becomes the holder |
| 42 | B1 | `add s0, s2, s4` | first | s0 becomes the holder |
| 43 | B1 | `or t6, s2, s4` | first | t6 becomes the holder |
| 44 | B1 | `lw s1, 16(s2)` | first | s1 becomes the holder |
| 45 | B1 | `call helper` | kept | Call: forgets caller-saved registers and loads |
| 72 | B6 | `li t5, 1` | first | helper's only work |
| 73 | B6 | `ret` | kept | Return |
| 47 | B2 | `add a1, s2, s4` | **replaced** → `mv a1, s0` | s0 survives the call |
| 48 | B2 | `or a4, s2, s4` | kept | Holder t6 was destroyed by the call |
| 49 | B2 | `lw a2, 16(s2)` | kept | The call forgot loads |
| 50 | B2 | `j .L_join` | kept | Jump |
| 53 | B3 | `add a5, t0, t1` | **replaced** → `mv a5, t3` | Else-arm inherits main's table |
| 54 | B3 | `xor a3, s2, s4` | kept | The xor in B1 is in the other arm |
| 55 | B3 | `j .L_join` | kept | Jump |
| 58 | B4 | `add a0, t0, t1` | kept | New EBB: nothing from `main` may leak in |
| 59 | B4 | `sub a1, t0, t1` | first | a1 becomes the holder |
| 60 | B4 | `lw a2, 0(sp)` | first | a2 becomes the holder |
| 61 | B4 | `lw a3, 0(sp)` | **replaced** → `mv a3, a2` | Same load |
| 62 | B4 | `li a7, 64` | first | System call number |
| 63 | B4 | `ecall` | kept | Forgets a0, a1 and loads |
| 65 | B5 | `lw a4, 0(sp)` | kept | The `ecall` forgot loads |
| 66 | B5 | `add t6, t0, t1` | kept | Holder a0 may have been overwritten |
| 67 | B5 | `sub t4, t0, t1` | kept | Holder a1 may have been overwritten |
| 68 | B5 | `li a7, 93` | first | Exit number |
| 69 | B5 | `ecall` | kept | Exit |

All 51 fates match the expected table in the source file and my independent calculation.

### 8.2 What changed and what did not

![Figure 5: Instructions per block by fate, and what happened to the 43 register computations.](images/fig5_counts.png)

*Figure 5: Instructions per block by fate (left), and what happened to the 43 register computations (right).*

| Quantity | Before | After |
| :--- | :---: | :---: |
| Basic blocks | 7 | 7 |
| EBBs | 2 | 2 |
| Instructions | 51 | 51 |
| `mv` | 0 | 12 |
| `add` | 14 | 7 |
| `sub` | 5 | 4 |
| `addi` | 4 | 3 |
| `li` | 6 | 5 |
| `lw` | 9 | 7 |
| Stores, branches, jumps, call, `ret`, `ecall` | 8 | 8 |

Of the 12 replacements, 9 turn an ALU instruction into a copy, 2 turn a **load** into a copy (the most valuable kind, since a memory access disappears), and 1 turns an `li` into a copy. The `li s3, 100` → `mv s3, s2` change gains nothing by itself, because both are one instruction. Its value is that it lets `add s5, s3, s3` match `add s4, s2, s2`. The instruction count does not fall: this pass turns work into copies, and a later copy-propagation or dead-code pass is needed to remove them.

### 8.3 Interesting cases handled correctly

- **Matching by value, not by name.** `add s5, s3, s3` matches `add s4, s2, s2` because `s3` was copied from the same constant as `s2`.
- **Swapped operands.** `add t4, t1, t0` matches, while `sub t6, t1, t0` does not.
- **A change of operand.** After `addi t0, t0, 1`, `add t3, t1, t0` is a new value and is not replaced by the old holder `t2`. The next `add s10, t0, t1` then matches the new one.
- **A holder that is overwritten.** `li t3, 9` kills the entry held by `t3`, so `add a7, t0, t1` is left alone, even though a copy of the value is still in `a6` and `s10`.
- **A call.** `s0` survives it, so `add a1, s2, s4` becomes `mv a1, s0`. `t6` does not, so `or a4, s2, s4` stays. The call also forgets loads.
- **A join that must not leak.** `add a0, t0, t1` in B4 would be correct on the else path (`t3` still holds it) but wrong on the call path (the call destroyed `t0`, `t1` and `t3`). I ran the forced replacement `mv a0, t3` along both whole-program paths: it differs in 200 of 200 starts through the call and in 0 of 200 through the else arm, so a replacement would be unsafe on one of the two ways in. The pass starts B4 empty and leaves it.
- **Two arms, one table.** The then-arm and the else-arm each get a copy of the table of `main`, and a rewrite in one arm never uses an entry from the other (`xor a3, s2, s4` stays).
- **A system call.** After `ecall`, the loads and the registers `a0` and `a1` are forgotten, so three instructions in B5 stay.
- **Nothing added or lost.** Blocks, labels and edges are unchanged, the instruction counts per block are unchanged, and each change is a `mv` into the same register.

**Two cases that are safe but conservative.** Forcing a replacement on these two gave no difference in 200 of 200 runs, so they were left alone out of caution rather than necessity:

- `lw s9, 0(a0)` could be `mv s9, s6`. The store `sw s8, 8(a0)` writes bytes 8-11, which do not overlap bytes 0-3. The pass has no alias analysis, so every store forgets every load.
- `add a7, t0, t1` could be `mv a7, a6`. The pass remembers one holder per value, and when that holder (`t3`) is overwritten the entry dies, although `a6` and `s10` still hold the same value.

![Figure 6: Why the 13 register computations that look like repeats were left, and whether that was right.](images/fig6_not_replaced.png)

*Figure 6: Why the 13 register computations that look like repeats were left. Ten are correct. Two are safe but conservative (the load after an unrelated store, and the value whose first holder was overwritten). One is a missed rewrite, the `0x5` spelling, which the test reports as a warning.*

---

## 9. What This Test Does and Does Not Prove

**What it proves:** the pass rewrites exactly the instructions whose value some register already holds, with a correct holder; it never rewrites a store, branch, jump, call, return or `ecall`; every rewrite is a `mv` into the same register; blocks, labels and edges stay the same; the rewritten paths compute the same registers, memory and branch, call and `ecall` inputs as the originals; and a second run may only turn a `mv` into another `mv`. The expected list is checked against the test's own reference, the file footer, my independent Python recomputation, my own execution with real arithmetic of all 7 paths from 200 random starts each (zero differences), and a mutation test (11 forced wrong replacements, all caught).

**Limits:**

1. **The warning and two safe misses cannot be acted on.** The test requires exactly 12 rewrites and exactly 1 warning, and lists `addi a5, t0, 0x5`, `lw s9, 0(a0)` and `add a7, t0, t1` among the instructions that must not change. If the pass is improved to treat `0x5` as `5`, to see that a store cannot reach a load at a different address, or to remember more than one holder per value, these checks fail at once. The last two do not even raise a warning, because the reference has the same limit as the pass.
2. **The second run is not a no-op.** Unlike constant folding, this pass can change its own output. In my model of the test's reference, a second run changes three copies: `mv t4, t2` → `mv t4, t3`, `mv a6, t3` → `mv a6, s10`, and `mv a5, t3` → `mv a5, s10`. They are still correct, and the test allows any `mv` to `mv` change, but the result depends on how many times the pass is run.
3. **There is no loop.** The input has no back edge, so a computation inside a loop and a value computed before a loop and reused inside it are never tried.
4. **Most of the operations are never tried.** The test treats 41 mnemonics, plus 7 kinds of load, as computations. The input uses `add`, `sub`, `mul`, `addi`, `xor`, `or`, `li` and `lw`. These never appear: `lui`, `div`, `divu`, `rem`, `remu`, `and`, `sll`, `srl`, `sra`, `slt`, `sltu`, all `w` versions, `xori`, `ori`, `andi`, `slli`, `srli`, `srai`, `slti`, `sltiu`, `lb`, `lh`, `ld`, `lbu`, `lhu` and `lwu`. Swapped operands are tried only for `add`. `mul`, `and`, `or`, `xor`, `addw` and `mulw` are commutative in the test but never appear swapped, and `xor` and `or` appear only with the same operand order.
5. **Memory is narrow.** There is one store and no overlapping access, no `sb`, `sh` or `sd`, no atomic and no fence, although the reference handles them. Loads of different widths from the same address are not tried.
6. **A copy that keeps an old operand is never tried.** The file header says an entry dies when one of its operand registers is overwritten. The test's reference keys entries by operand value, so an entry stays reachable through a register that still holds the old value. On this input both readings give the same 12 rewrites (I checked), but they differ on a case like `mv t3, t0` then `addi t0, t0, 1` then `add t4, t3, t1` after `add t2, t0, t1`: by value, `mv t4, t2`; by operand-kill, no change. The test does not say which the pass does.
7. **The reference and the pass share a design.** The reference follows the same rules (the same caller-saved list, `ecall` forgets only `a0` and `a1`, a store forgets every load) and uses the project's register-name helper, call detection, and the CFG and EBB structure. A mistake in a shared piece would affect both sides. The execution check is the independent guard. Its interpreter treats every operation except `mv` and `li` as an opaque function of its operands, which is enough for this pass but cannot see an algebraic mistake. My own check used real arithmetic and found nothing, but it makes the same assumptions about calls.
8. **Control-flow variety is narrow.** Not covered: `jal` and `jalr`, `tail`, a call to an unknown external function, a helper with two callers (which would make `helper` a leader and break the chain through the call), and a join where both arms agree on a value.
9. **EBB scope is a design limit.** Everything is forgotten at a leader, so after the join nothing from `main` is reused. This is a missed optimisation by design, not an error.
10. **The pass's printed text is part of the test.** The test counts lines containing "[Common Subexpression Elimination] Instruction changed", so changing that message makes the test fail. The class name is spelled `Elim_Commom_SubExp` in the test while the header file is `Elim_Common_SubExp.h`, so fixing the spelling will also break the test.
11. **The banner is printed even on failure.** "COMMON SUBEXPRESSION ELIMINATION TEST COMPLETED" appears whatever the result. The reliable success signs are the "All common-subexpression checks passed" line and exit code 0.
12. **The written program is never produced.** The test compares text without comments, so it would not notice a lost comment or indentation. I could not inspect this, as I did not have the pass.
13. **A misleading comment.** The comment on line 59 (`sub a1, t0, t1`, "held by a1") reads as if the instruction is replaced. It is not: it is the first `sub` in the new EBB, and `a1` becomes the holder that the `ecall` later destroys.

---

## 10. Recommendations

All of these are plain-English suggestions; no code is proposed.

1. **Decide what the pass should do about the three safe misses,** and make the test say so. Treating `0x5` as `5` is cheap. A basic alias rule (same base register, offsets that do not overlap) would keep `lw s9` replaceable. Remembering more than one holder per value would keep `add a7` replaceable. If yes, update the test in the same change: take them off the must-never-change list, use the broad reference as the expected result, expect 15 rewrites, and expect no warnings. If no, state it in the test and the file header so the warning stops looking like an open problem and the two silent misses are written down.
2. **Add a loop.** One computation inside a loop body repeated twice, and one value computed before the loop and used inside it, with the expected result written down.
3. **Cover the unused operations,** at least one of each kind: a non-commutative one with swapped operands (`sll`, `slt`, `sltu`, `div`, `rem`), a commutative one that is swapped (`mul`, `and`, `or`, `xor`), a 32-bit `w` operation, `lui`, and an immediate form (`andi`, `slti`).
4. **Add memory cases:** `sb` or `sh` into a word that is then loaded, loads of different widths from the same address, a store through a different base register, and an atomic or fence.
5. **Test a copy that keeps an old operand,** and state which behaviour is wanted (Limit 6).
6. **Add control-flow cases:** a helper with two callers, a call to an unknown function, `jal` and `jalr`, and a join where both arms hold the same value.
7. **Let warnings be strict on request,** for example with a flag, so a team can fail the build when the number of missed rewrites changes.
8. **Fix the banner.** Print a failure banner instead of "COMPLETED" when any check fails.
9. **Stop depending on the pass's message text and on the class spelling.** Let the pass report the number of rewrites, and fix the class name together with the test.
10. **Write the program out and read it back,** as the dead-code test does, and compare the text including comments and indentation.
11. **Run it together with constant folding and dead-code elimination.** After this pass many registers hold copies; a combined test would show whether the passes in sequence remove the copies.

---

## 11. Conclusion

The common subexpression elimination pass behaves correctly on the test program. It rewrites exactly the 12 instructions whose value a register already holds, with a correct holder: matches by value rather than by name, swapped operands for a commutative operation, a repeated load, and entries inherited by both arms of a branch and through a call by a saved register. It leaves alone everything it must: the non-commutative `sub`, a changed operand, an overwritten holder, a register destroyed by a call or an `ecall`, an entry from the other arm, and the whole of a new EBB after a join. Blocks, labels and edges are untouched, every change is a `mv` into the same register, and the rewritten paths compute the same registers and memory as the originals. The output matches the expected table, an independent recomputation, an execution check on every path, and a mutation test that shows the "must stay" cases really are traps. What remains is to settle the three safe misses (one reported, two silent), because the test currently forbids fixing any of them, and to widen the coverage to loops, the unused operations and memory widths so that this becomes a dependable regression test.
