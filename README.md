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
| `all` | All of the above, in this order |

## Examples

```
./asmopt demo.s out.s                 # copy only
./asmopt demo.s out.s all             # every pass
./asmopt demo.s out.s po,dce          # peephole, then dead code
./asmopt demo.s out.s licm            # one pass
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

## Cleaning up

```
make clean
```

Removes `build/`, `bin/` and `asmopt`.

## Notes

- Always check `out.s` against your input before relying on it.
- Output is a plain `.s` file. To run it you need a RISC-V toolchain (for example `riscv64-linux-gnu-as` and `qemu-riscv64`).