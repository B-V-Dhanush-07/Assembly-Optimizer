# Assembly Optimizer
`asmopt` reads a RISC-V assembly file, optionally optimizes it, and writes the result to a new `.s` file.
## Build

Run from the project root (the folder that contains `main.cpp`, `Makefile`, `src/` and `tests/`):

```
make
```

This produces the executable `./asmopt`. Run `make clean` to remove build output.

## Run

```
./asmopt <input.s> <output.s> [passes]
```

| Argument | Meaning |
|----------|---------|
| `input.s` | The assembly file to read |
| `output.s` | Where to write the result |
| `passes` | Optional. Which optimizations to run (see below) |

With no `passes` argument, the file is rewritten unchanged. This is a quick round-trip check.

## Passes

Give one pass, or several separated by commas with no spaces. Use `all` to run everything.

| Name | Pass |
|------|------|
| `unreach` | Remove unreachable code |
| `cpf` | Constant propagation and folding |
| `cp` | Copy propagation |
| `ecs` | Common subexpression elimination |
| `po` | Peephole optimization |
| `dce` | Dead code elimination |
| `licm` | Loop-invariant code motion |
| `lu` | Loop unrolling |
| `sched` | Instruction scheduling inside each basic block (list scheduling, critical-path priority) |
| `schedx` | `sched` plus hoisting safe instructions above a branch inside an EBB (not part of `all`) |
| `all` | Everything above except `schedx`, in this order |

## Examples

```
./asmopt demo.s out.s                 # copy only
./asmopt demo.s out.s all             # every pass
./asmopt demo.s out.s po,dce          # peephole, then dead code
./asmopt demo.s out.s licm            # one pass
./asmopt demo.s out.s sched           # reorder instructions to hide load/mul/div latency
./asmopt demo.s out.s schedx          # also move safe instructions above branches
```

View the result:

```
cat out.s
head -40 out.s      # first 40 lines only
```

While running, each pass prints what it changed (line number, before and after) to the screen.

## Tests

The `tests/` folder has small programs that check individual parts of the optimizer. Build them with:

```
make tests
```

This compiles each `tests/test_*.cpp` into `bin/` (for example `bin/test_LU`). It only builds them; it does not run them.

Run one by giving it an input file:

```
./bin/test_LU ./tests/Assembly_LU.s
```

The expected output is saved in `tests/test_<name>_result.txt`. To compare, run:

```
./bin/test_LU ./tests/Assembly_LU.s | diff - tests/test_LU_result.txt
```

No output from `diff` means it matches. Keep the `./` before `tests/` in the path, because the saved results contain it.

| Test | Input file | What it checks |
|------|------------|----------------|
| `test_gS_gD` | `Assembly1.s` | Parser, destination and source registers |
| `test_BB_Dom` | none (reads `tests/Assembly2.s` itself) | Basic blocks, CFG, dominance |
| `test_LA` | `Assembly2.s` | Liveness analysis |
| `test_DCE` | `Assembly_DCE.s` | Dead code elimination |
| `test_CPF` | `Assembly_CPF.s` | Constant propagation and folding |
| `test_CP` | `Assembly_CP.s` | Copy propagation |
| `test_ECS` | `Assembly_ECS.s` | Common subexpression elimination |
| `test_PO` | `Assembly_PO.s` | Peephole optimization |
| `test_NLD` | `Assembly_NLD.s` | Natural loop detection |
| `test_LU` | `Assembly_LU.s` | Loop unrolling |
| `test_IS` | `Assembly_IS.s` | Instruction scheduling (run `./bin/test_IS ./tests/Assembly_IS.s x` to match the saved result) |

## Cleaning up

```
make clean
```

Removes `build/`, `bin/` and `asmopt`.

## Instruction scheduling

`sched` builds a dependence DAG for every basic block (RAW, WAR and WAW register dependences, plus
ordering between loads/stores that may touch the same memory) and list-schedules it, always picking the
ready instruction with the longest latency-weighted path to the end of the block. Latencies come from a
simple in-order pipeline model (load-use 2 cycles, mul 3, div 20, FP add/mul 4, ...); they live in
`Instruction_Scheduling::Latencies`. A new order is kept only when the modelled cycle count drops.
The branch/jump at the end of a block stays last; calls, atomics, fences, CSR access and unknown
instructions are barriers, and so is a directive in the middle of a block.

`schedx` lets an instruction at the top of a branch's single-predecessor successor move above the branch if
it cannot fault (plain integer ALU, no load/store/FP), its result is dead on the other path (liveness),
the branch does not read it, and it fits into an idle pipeline slot so the other path never gets slower.

## Output formatting

- Comments, directives and labels are re-attached to the right block when a pass moves instructions:
  a whole-line comment or directive between two instructions travels with the instruction after it; an
  inline `# note` stays on its own instruction.
- Instructions that a pass creates or rewrites use the register spelling of the input file: if the program
  uses `x5`/`f10` they are written that way, if it uses `t0`/`fa0` they are written with ABI names
  (integer and floating-point registers are decided separately, by majority).

## Notes

- Always check `out.s` against your input before relying on it.
- Output is a plain `.s` file. To run it you need a RISC-V toolchain (for example `riscv64-linux-gnu-as` and `qemu-riscv64`).