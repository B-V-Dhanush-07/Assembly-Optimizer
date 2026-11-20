# Random correctness tests: shared spec (tests/random/)

Goal: random RISC-V programs whose CORRECT result is known independently, so we can check that
the optimizer's output is correct (not only "same as the original") when run on Kites (single-cycle, `rvss`).
C++20 (stdlib only) for the tools, bash for the scripts; no Python. Repo = state after patch 6 (`dist/asmopt-cli`).

## Files
- `gen.cpp`      : random program generator  -> build/random/gen --seed N [--size small|medium|large]
- `refsim.cpp`   : reference interpreter      -> build/random/refsim prog.s  (18 lines: a0, a1, m0..m15)
- `lib.sh`       : kites_result <prog.s>  (same 18-line format from a Kites rvss run)
- `calibrate_kites.sh` : refsim vs Kites on edge cases
- `run_random_tests.sh` : the campaign

## Program shape (what gen.py emits, what refsim.py must execute)
```
.data
arr: .word w0, w1, ..., w31        # 32 words = 128 bytes at 0x10000000; words 0-15 random, 16-31 zero
.text
    la   s0, arr                   # s0 = base, never written again
    ... random body ...
    j    done
fn0: ... leaf function ... ret      # zero or more functions, after the body
done:
    sd   r, 64(s0) ... sd r, 120(s0)   # 8 result registers stored to words 16..31
    <a0 = checksum ops>, <a1 = ...>     # last instructions; program ends by running off the end
```
- No `main` label, no `.globl`, no `ecall`, no `call`/`tail` (use `jal ra, fnN`), no labels starting with `.`.
  Labels are plain identifiers (`L12`, `fn0`, `done`; never register names such as f0, which Kites rejects).
- Only `.data` directive used: `.word` (decimal or hex). Comments `#` allowed.
- RV64 semantics, registers 64-bit, x0 always 0.

## Instruction subset (both files must support exactly this; nothing else is emitted)
R:  add sub and or xor sll srl sra slt sltu mul div rem
I:  addi andi ori xori slti sltiu slli srli srai       (imm 12-bit signed; shifts 0..63)
Pseudo: li rd, imm (imm fits signed 32-bit) · mv rd, rs · nop · la rd, arr · j L · ret ·
        beqz rs, L · bnez rs, L · neg rd, rs
Branches: beq bne blt bge bltu bgeu rs1, rs2, L
Jumps: jal ra, L
Memory: lw sw ld sd  rX, off(s0)   (off aligned: lw/sw multiple of 4, ld/sd multiple of 8, 0 <= off <= 120)
Semantics to match RISC-V spec: lw sign-extends; shifts use low 6 bits; div/rem by zero -> -1 / dividend;
div overflow (-2^63 / -1) -> -2^63, rem -> 0; division truncates toward zero.

## Register use
- Values: t0-t6, a0-a7, s1-s9.  Reserved: s0 (base), s10/s11 (loop counters), ra (only via jal/ret), sp/gp/tp untouched.
- Functions are leaf: they may read/write t* and a* only, end with `ret`, never call others.
- Loops: `li s10, N` (or computed `andi s10, rX, 7; addi s10, s10, 1`), body, `addi s10, s10, -1`, `bnez s10, L`.
  Body never writes s10 (s11 for a nested loop). Every other branch is forward. => every program terminates.

## Result format (refsim and kites_result)
18 lines: `a0 0x%016llx`, `a1 0x%016llx`, `m0 0x..` .. `m15 0x..` (128 bytes at 0x10000000 as little-endian 64-bit rows).
Correct = the optimized program gives exactly these 18 lines.
