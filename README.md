# Assembly Optimizer
## Build

Run from the project root (the folder that contains `src/` and `tests/`):

```
mkdir -p bin
g++ -o bin/test_AW tests/test_AW.cpp src/*.cpp src/AssemblyLines/*.cpp src/AssemblyLines/Instruction/*.cpp
```

## Run

```
./bin/test_AW <input.s> <output.s> [passes]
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
./bin/test_AW Assembly_AW.s tests/test_AW_result.s                 # copy only
./bin/test_AW Assembly_AW.s tests/test_AW_result.s all             # every pass
./bin/test_AW Assembly_AW.s tests/test_AW_result.s po,dce          # peephole, then dead code
./bin/test_AW Assembly_AW.s tests/test_AW_result.s licm            # one pass
```

View the result:

```
cat tests/test_AW_result.s
head -40 tests/test_AW_result.s      # first 40 lines only
```

While running, each pass prints what it changed (line number, before and after) to the screen.

## Notes

- Always check `tests/test_AW_result.s` against your input before relying on it.
- Output is a plain `.s` file. To run it you need a RISC-V toolchain (for example `riscv64-linux-gnu-as` and `qemu-riscv64`).