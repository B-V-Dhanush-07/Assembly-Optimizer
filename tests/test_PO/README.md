# RISC-V Peephole Optimization (PO): Test Verification and Analysis Report

**Project:** `asmopt` (RISC-V assembly optimizer)  
**Stage covered:** Peephole optimization (`Peephole_Optimization`)  
**Files analysed:** `Assembly_PO.s` (input), `test_PO.cpp` (test driver), `Result.txt` (output), `Peephole_Optimization.h/.cpp`, `AssemblyWriter.h/.cpp`

---

## Executive Summary

A peephole optimizer looks at a few neighbouring instructions at a time (a small "window") and deletes the ones that do nothing useful: a `nop`, a copy of a register onto itself, a value computed twice, a value stored and immediately loaded back, and so on. It never reorders code and never looks beyond one basic block.

The test program has **174 instructions in 29 basic blocks** (27 small cases, `C1` to `C27`, one per block, plus `main` and a final return block). With the default window of 5 the pass removed **23** instructions, leaving **151**. The 23 removals come from six rules: 13 no-ops, 3 repeated computations, 2 dead definitions, 2 redundant copies, 2 redundant reloads and 1 dead store.

The output was verified in three ways. First, every instruction line in `Assembly_PO.s` carries a tag (`[REMOVE:rule]`, `[KEEP]` or `[OPTIONAL]`) and the test compares the pass against those tags, including the *reason* the pass printed. Second, I derived the expected removal list by hand from the pass's source code (Sections 5 and 6) and it matches `Result.txt` line for line. Third, the test checks things the tags cannot: the log agrees with what was removed, block leaders stay first, survivors keep their order, a second run removes nothing, the written file has exactly 151 instructions, and a window of 1 removes only the single-instruction no-ops (13 of the 23). **The output is correct.**

Two lines in the input are tagged `[OPTIONAL]` because the pass misses them: `add t0, t0, zero` (case C1) and `ori t3, t4, 0` (case C13). Leaving them in does not change what the program computes, so the test accepts either outcome (Section 9).

---

## 1. Purpose and Overview

Compilers and earlier optimization passes leave small pieces of waste behind. Removing them makes the program shorter. The key rule is **safety**: an instruction may only be deleted when the program computes exactly the same thing without it. The pass therefore checks, for each rule, that nothing between the two instructions it compares can change a register, change memory, or leave the block (a branch, call or atomic operation).

![Figure 1: What the test does, from assembly file to the six groups of checks.](images/fig1_test_pipeline.png)

*Figure 1: What the test does, from assembly file to the six groups of checks. Purple boxes are the test's own work; the yellow box is the code under test.*

---

## 2. The Test Input

`Assembly_PO.s` is built from 27 independent cases. Each case is its own basic block (own label), starts with a block leader and ends with a jump, so a case can only affect itself. The program is only analysed, never executed, so the registers hold no real data. Every instruction line is tagged:

| Tag | Meaning |
| :--- | :--- |
| `[REMOVE:rule]` | The pass must delete this line, and print that rule's reason |
| `[KEEP]` | The pass must **not** delete this line |
| `[OPTIONAL]` | Deleting or keeping is fine (a missed optimization with the same meaning) |
| (no tag) | Support code (the `sw` that keeps a value alive, the `j` at the end); must not be deleted |

The six rules, with the cases that test them:

| Rule | What it removes | Cases |
| :--- | :--- | :--- |
| `noop` | An instruction that changes nothing | C1, C2, C11, C26, C27 |
| `deaddef` | A pure computation whose register is overwritten before anyone reads it | C3, C7 (C4, C5, C6, C8 are the "must keep" side) |
| `copy` | `mv a,b` followed by `mv b,a` (or the same copy twice) | C12, C13 (C14, C15 keep) |
| `dup` | The same pure computation repeated with unchanged inputs | C9, C11, C18 (C10, C16, C17 keep) |
| `reload` | `sw r,off(b)` followed by `lw r,off(b)` | C19, C20 (C21, C22 keep) |
| `deadstore` | A store overwritten by a later store to the same address | C23 (C24, C25 keep) |

Each rule also has "must keep" cases right next to it, which is what makes the test strong: the pass has to remove the wasteful instruction *and* leave the look-alike that is not wasteful.

---

## 3. The Test Driver

`test_PO.cpp` performs these steps:

1. Read the tags from the comments in `Assembly_PO.s` (by line number).
2. Parse the file, build the blocks and the CFG, and **take a snapshot** of every block's instructions and leader.
3. Run `Peephole_Optimization().run(blocks, 5)` while capturing what it prints, and read the "Line:" and "Reason:" lines from that log.
4. Work out which instructions disappeared (by comparing with the snapshot) and print them with their block.
5. **Check every tagged line:** a `[REMOVE]` line must be gone, and for the rule the pass printed the right reason text; a `[KEEP]` line must still be there; an `[OPTIONAL]` line may be either. Anything removed that is not tagged is an error, and the number of required removals must equal the number of `[REMOVE]` tags.
6. **Check the log:** the lines the pass printed are exactly the lines that were removed, and the pass wrote nothing to the error stream.
7. **Check the structure:** no block leader was removed, every block still starts with its leader, no block became empty, and the survivors are in the original order.
8. **Run the pass a second time** on the same blocks: nothing more may be removed.
9. **Write the program** with `AssemblyWriter`, parse the file again and require the same instruction count (151).
10. **Check the window size:** with a window of 1 only the single-instruction no-ops may be removed; a window of 0 must remove nothing and print "Window size must be greater than zero"; an empty block list or a null block must be ignored silently.

---

## 4. Input to the Pass: Blocks

The CFG has 29 blocks: `main` (B0), the 27 case blocks `po01_noop` to `po27_leader_noop` (B1 to B27) and `po28_end` (B28). The block numbers in `Result.txt` match the case numbers (`B7` is case C7), apart from `main`.

| Block | Case | Instructions | Block | Case | Instructions |
| :---: | :--- | :---: | :---: | :--- | :---: |
| B0 | `main` | 2 | B15 | C15 copy repeat broken | 6 |
| B1 | C1 no-ops | 11 | B16 | C16 duplicate, input changed | 6 |
| B2 | C2 write to zero | 6 | B17 | C17 self-dependent | 5 |
| B3 | C3 dead definition | 10 | B18 | C18 plain duplicate | 5 |
| B4 | C4 branch escape | 3 | B19 | C19 reload | 4 |
| B5 | C5 load kept | 6 | B20 | C20 float reload | 4 |
| B6 | C6 atomic barrier | 7 | B21 | C21 store between | 5 |
| B7 | C7 dead def inside window | 8 | B22 | C22 base changed | 5 |
| B8 | C8 dead def outside window | 9 | B23 | C23 dead store | 5 |
| B9 | C9 duplicate inside window | 7 | B24 | C24 store then load | 6 |
| B10 | C10 duplicate outside window | 8 | B25 | C25 store base changed | 6 |
| B11 | C11 cascade | 8 | B26 | C26 compressed | 7 |
| B12 | C12 reverse copy | 5 | B27 | C27 leader nop | 4 |
| B13 | C13 copy forms | 8 | B28 | `po28_end` | 2 |
| B14 | C14 copy broken | 6 | **Total** | | **174** |

---

## 5. How the Pass Works

![Figure 2: The steps of Peephole_Optimization::run().](images/fig2_peephole_algorithm.png)

*Figure 2: The steps of `Peephole_Optimization::run()`.*

**Sweeps.** For each block the pass slides over the instructions. At each position `i` it tries the rules below, and as soon as one removes an instruction it **starts the whole sweep again**. It stops when a full sweep removes nothing. Because it removes one instruction at a time and restarts, one removal can make another one possible (a cascade, Figure 3).

**The window.** For the instruction at position `i`, the pair rules look at the next `windowSize - 1` instructions. With the default of 5, an instruction is compared with the four after it, so "4 instructions later" is inside the window and "5 instructions later" is outside.

**The rules.**

| Rule | Fires when | Safety conditions |
| :--- | :--- | :--- |
| `noop` | `nop`, `mv x,x`, `addi x,x,0`, `ori/xori/slli/srli/srai x,x,0`, `andi x,x,-1`, compressed identities, or a pure instruction writing `zero` | Never for the block leader; loads and jumps are never treated as no-ops (they can fault or change control flow) |
| `deaddef` | A pure computation writes `rd`, and a later instruction in the window overwrites `rd` before anything reads it | A branch, call, atomic or other barrier in between stops the search (the value could escape); loads are never "pure" |
| `copy` | `mv a,b` ... `mv b,a`, or `mv a,b` ... `mv a,b` | Neither `a` nor `b` is written in between, and nothing in between is a barrier |
| `dup` | The same pure instruction with the same operands appears again | The destination is not also a source (`addi t3,t3,1` twice is *not* redundant); no input or the destination changes in between |
| `reload` | `sw r,off(b)` ... `lw r,off(b)` (also `sd/ld`, `fsw/flw`, `fsd/fld`) | Same register text and same address text; `r` and `b` untouched; **no store** in between (it might alias); no barrier |
| `deadstore` | Two stores to the same address text | No load in between might read the first; base and value registers untouched; no barrier |

"Pure" means an instruction that only computes `rd` from its inputs: arithmetic, logic, shifts, `li`, `mv`, `mul`/`div`, and similar. Loads, stores, jumps, atomics and CSR instructions are never pure.

---

## 6. Expected Result (Hand Derivation)

Going through the cases with the rules of Section 5, window 5:

| Block | What happens | Removed |
| :---: | :--- | :--- |
| B1 | `nop`, `mv t0,t0`, `addi t0,t0,0`, `ori t0,t0,0`, `xori t0,t0,0`, `slli t0,t0,0`, `andi t0,t0,-1` all change nothing. `add t0,t0,zero` would too, but the pass does not recognise it (Section 9) | 7 no-ops |
| B2 | `add zero,...` and `addi zero,...` write the zero register. `lw zero,0(sp)` stays: a load can fault | 2 no-ops |
| B3 | `addi t1,t0,4` is overwritten by `li t1,9` before any read. The `addi t2` and `li t2` are read later, so they stay | 1 dead definition |
| B4 | A branch follows `addi t1,t0,7`, so the value may escape: kept | none |
| B5 | `lw t1,0(sp)` is dead but is a load: kept | none |
| B6 | An atomic operation sits between `addi t1` and `li t1`: the pass refuses to reason across it | none |
| B7 | `li t1,2` overwrites `addi t1,t0,1` 4 instructions later: inside the window | 1 dead definition |
| B8 | The same, but 5 instructions later: outside the window | none |
| B9 | The second `add t3,t1,t2` is at distance 4 | 1 duplicate |
| B10 | The second `add` is at distance 5: outside | none |
| B11 | The `nop` is removed first; the duplicate is then at distance 4 and is removed in the next sweep | 1 no-op + 1 duplicate |
| B12 | `mv t1,t2` then `mv t2,t1`: the second changes nothing | 1 copy |
| B13 | `addi t1,t2,0` then `mv t2,t1`: the second changes nothing. `ori t3,t4,0` after `add t3,t4,zero` is the same copy, but the pass does not see `add ...,zero` as a copy | 1 copy |
| B14 | `t2` changed between the copies: kept | none |
| B15 | `t1` changed between the copies: kept | none |
| B16 | `t1` changed between the two `add`s: kept | none |
| B17 | `addi t3,t3,1` twice is not redundant: kept | none |
| B18 | A plain duplicate `add t3,t1,t2` | 1 duplicate |
| B19 | `sw t1,0(sp)` then `lw t1,0(sp)`: `t1` already holds the value | 1 reload |
| B20 | The same with `fsw`/`flw` | 1 reload |
| B21 | A store to `4(sp)` sits between: it might alias, so the reload stays | none |
| B22 | `t2` changed between, so `0(t2)` is a different address: kept | none |
| B23 | `sw t0,0(sp)` is overwritten by `sw t1,0(sp)` with no load in between | 1 dead store |
| B24 | A load reads the first store before it is overwritten: kept | none |
| B25 | The base register `t2` changes between the stores: kept | none |
| B26 | `c.nop` and `c.addi t0,0` change nothing; `c.addi t0,4` is read implicitly by `c.add`: kept | 2 no-ops |
| B27 | The first `nop` is the block leader and is protected; the second is removed | 1 no-op |
| B0, B28 | Nothing to remove | none |

Total: 7 + 2 + 1 + 1 + 1 + 2 + 1 + 1 + 1 + 1 + 1 + 1 + 2 + 1 = **23 removed**, 174 − 23 = **151 remaining**.

![Figure 3: How the window of 5 decides, and how one removal can free another.](images/fig3_window_and_cascade.png)

*Figure 3: How the window of 5 decides, and how one removal can free another. In C7 the overwrite is 4 instructions after the `addi` (inside, removed); in C8 it is 5 after (outside, kept). In C11 removing the `nop` brings the duplicate from distance 5 to distance 4, so the next sweep removes it.*

---

## 7. Reading the Output

`Result.txt` is short:

1. **Header:** the input path, "Basic blocks: 29" and "window size: 5".
2. **Removed instructions:** the 23, listed in program order with their block and the reason the pass gave.
3. **Instruction counts:** "174 -> 151", and "Instructions in the written file: 151".
4. **Window line:** "Window 1 removes 13 of 23 (single-instruction rules only); window 0 is rejected."
5. **Verdict:** "Expected removal list checked for the default input (23 removals, 20 tagged keeps/optional)" and "All peephole-optimization checks passed."

The 20 "tagged keeps/optional" are the 18 `[KEEP]` lines plus the 2 `[OPTIONAL]` lines. The pass's own log (the "[Peephole Optimization] Instruction removed" blocks) is captured by the test and only used for the reasons, so it is not in the result.

---

## 8. Result Analysis

### 8.1 Instruction-by-instruction comparison of the removals

| Line | Block | Instruction | Rule | Reason |
| :---: | :---: | :--- | :---: | :--- |
| 33 | B1 | `nop` | noop | Does nothing |
| 34 | B1 | `mv t0, t0` | noop | Copy onto itself |
| 35 | B1 | `addi t0, t0, 0` | noop | Adds zero |
| 37 | B1 | `ori t0, t0, 0` | noop | Or with zero |
| 38 | B1 | `xori t0, t0, 0` | noop | Xor with zero |
| 39 | B1 | `slli t0, t0, 0` | noop | Shift by zero |
| 40 | B1 | `andi t0, t0, -1` | noop | And with all ones |
| 47 | B2 | `add zero, t1, t1` | noop | Result goes to `zero` |
| 48 | B2 | `addi zero, t1, 8` | noop | Result goes to `zero` |
| 56 | B3 | `addi t1, t0, 4` | deaddef | `t1` overwritten by `li t1,9` |
| 94 | B7 | `addi t1, t0, 1` | deaddef | `t1` overwritten by `li t1,2`, 4 later |
| 120 | B9 | `add t3, t1, t2` | dup | Repeated, 4 later |
| 141 | B11 | `nop` | noop | Does nothing |
| 142 | B11 | `add t3, t1, t2` | dup | Repeated; inside the window once the `nop` is gone |
| 149 | B12 | `mv t2, t1` | copy | Registers already equal |
| 157 | B13 | `mv t2, t1` | copy | Reverse of `addi t1,t2,0` |
| 204 | B18 | `add t3, t1, t2` | dup | Same inputs, same result |
| 211 | B19 | `lw t1, 0(sp)` | reload | `t1` already holds the value |
| 218 | B20 | `flw ft0, 0(sp)` | reload | `ft0` already holds the value |
| 241 | B23 | `sw t0, 0(sp)` | deadstore | Overwritten by the next store |
| 267 | B26 | `c.nop` | noop | Does nothing |
| 268 | B26 | `c.addi t0, 0` | noop | Adds zero |
| 277 | B27 | `nop` | noop | Not a leader, so removed |

All 23 match the `[REMOVE]` tags in `Assembly_PO.s`, including the rule, and the hand derivation in Section 6.

![Figure 4: Why the 23 instructions were removed.](images/fig4_removal_reasons.png)

*Figure 4: Why the 23 instructions were removed, by rule and by block.*

### 8.2 What changed and what did not

![Figure 5: Instructions per block, and removals by rule with window 1 and window 5.](images/fig5_counts.png)

*Figure 5: Left, instructions per block, before and after (14 blocks changed, 15 did not). Right, removals by rule: with a window of 1 only the 13 no-ops go; the other 10 need the larger window.*

| Quantity | Before | After |
| :--- | :---: | :---: |
| Basic blocks | 29 | 29 |
| Instructions | 174 | 151 (−13.2%) |
| Of which removed: register computations and no-ops | | 20 |
| Of which removed: loads (reloads) | | 2 |
| Of which removed: stores (dead store) | | 1 |

No block was emptied and no block leader moved. The only stores and loads removed are the three whose value is provably available or overwritten.

### 8.3 Interesting cases handled correctly

- **A no-op that is a block leader.** In B27 the first `nop` is kept because it is the leader (the label points at it); the second one is removed.
- **A cascade.** In B11 the duplicate is outside the window until the `nop` in front of it is removed; the restart-after-every-removal design finds it.
- **The window boundary.** Distance 4 is removed (B7, B9) and distance 5 is kept (B8, B10), exactly as the window size says.
- **Look-alikes that are not redundant.** `addi t3,t3,1` twice (B17), a changed register in between (B14, B15, B16), a changed base register (B22, B25).
- **Memory is treated carefully.** A store in between blocks a reload (B21), a load in between blocks a dead-store removal (B24), and a dead `lw` is never removed (B5).
- **A barrier stops the search.** The branch (B4) and the atomic operation (B6) stop `deaddef` from removing a value that could escape.
- **Compressed instructions.** `c.nop` and `c.addi t0,0` are removed, but `c.addi t0,4` is kept because `c.add t0,t1` reads its destination implicitly.

![Figure 6: Why the 18 tagged [KEEP] instructions stay.](images/fig6_kept_reasons.png)

*Figure 6: Why the 18 tagged `[KEEP]` instructions stay.*

---

## 9. What This Test Does and Does Not Prove

**What it proves:** the pass removes the instructions that the six rules describe, never removes a look-alike that is not redundant, never removes a block leader, a load with a live-looking result, or anything across a branch, call or atomic operation; it keeps the survivors in order; it prints a reason for every removal and it is the right reason; a second run is a no-op; a window of 1 removes only single-instruction no-ops; a window of 0 is rejected; and the written program has the expected 151 instructions.

**Limits:**

1. **Two missed optimizations, accepted on purpose.** `add t0, t0, zero` (C1) and `ori t3, t4, 0` after `add t3, t4, zero` (C13) are no-ops or copies that the pass does not recognise. The cause is that the helper `getNormalizedSources()` drops the `zero` register, so `add rd, rs, zero` looks like it has only one source and does not match the "copy" shapes. Leaving them in does not change what the program computes, so they are tagged `[OPTIONAL]` rather than counted as failures. If the pass is later improved to remove them, the test still passes.
2. **The program is never executed.** Unlike the loop tests, the registers here hold no real data, so the test cannot show that the shortened program computes the same values. It relies on the safety conditions of each rule being checked case by case (Section 6). A small interpreter that runs the program before and after would close this gap.
3. **The test depends on the pass's message text.** It reads the "Line:" and "Reason:" lines the pass prints, and the six reason strings are copied into the test. Rewording a message would fail the test even though the optimization is unchanged.
4. **Address matching is by text.** `reload` and `deadstore` treat two addresses as equal only when the text is identical (`0(sp)` and `0(sp)`). Different spellings of the same address (`0(sp)` and `0(x2)`) are never matched. That is safe, but it misses optimizations, and the test has no case for it.
5. **Narrow instruction variety.** There is one floating-point case (`fsw`/`flw`, B20) and one compressed case (B26). There is no test of `sd`/`ld`, `fsd`/`fld`, `sub`/`sll` with `zero`, `lui`/`auipc`, or the multiply and divide instructions as repeated computations.
6. **One removal per restart.** The pass restarts after every removal, which is simple and correct but slow on very long blocks (quadratic in the worst case). The test blocks are far too short to show this.
7. **Dead definitions are only found inside the window.** A value overwritten 10 instructions later is kept (B8 shows the boundary). That is a design limit of a peephole pass; a liveness-based pass (DCE) finds those.
8. **The banner is printed even on failure.** If a check fails, `FAILED:` lines appear and the program exits with code 1, but the "TEST COMPLETED" line is still printed. The reliable success signs are "All peephole-optimization checks passed." and exit code 0.

---

## 10. Recommendations

1. **Teach `getCopy` about `zero`.** Recognise `add rd,rs,zero`, `or rd,rs,zero` and `ori rd,rs,0` as copies (the pass already handles `addi rd,rs,0` and `mv`). Then `[OPTIONAL]` can be changed to `[REMOVE:noop]` or `[REMOVE:copy]` for the two lines in C1 and C13.
2. **Add an execution check.** Run the program before and after the pass with a small interpreter (as the loop-invariant-motion test does) and compare memory and result registers. That turns "each rule looks safe" into "the program really computes the same thing".
3. **Add more look-alike cases:** a `sub`/`sll` identity with `zero`, a repeated `mul`, a `sd`/`ld` reload, and an address written two ways.
4. **Let the pass report its removals.** If the pass returned the number removed and the reason as data, the test would not need to parse printed text.
5. **Print a failure banner** instead of "TEST COMPLETED" when any check fails.

---

## 11. Conclusion

The peephole pass behaves correctly on the test program. With a window of 5 it removes exactly the 23 redundant instructions (13 no-ops, 3 repeated computations, 2 dead definitions, 2 redundant copies, 2 redundant reloads and 1 dead store), each for the right reason, and it keeps every look-alike that is not redundant: the changed registers, the aliasing stores, the observing loads, the atomic operation, the branch, the block leader and the instruction outside the window. Block count, leaders and order are untouched, a second run changes nothing, a window of 1 removes only the single-instruction no-ops, and the written program has the expected 151 instructions. The two missed `... zero` forms are harmless and are treated as such. The next useful step is an execution check, to show directly that the shorter program computes the same values.
