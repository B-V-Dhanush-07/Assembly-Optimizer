# RISC-V Assembly Optimizer

`asmopt` reads a RISC-V assembly file, optionally optimizes it, and writes the result to a new `.s` file. It comes in two forms: a command-line tool (`asmopt-cli`) and a Qt desktop GUI (`asmopt-gui`) that lets you pick passes and view the changes side by side.

## Requirements

| For | You need |
|-----|----------|
| CLI | `make` and a C++17 compiler (`g++` or `clang++`) |
| GUI | `cmake` (3.16+) and Qt 5 or Qt 6 (Widgets) |
| Running the optimized output | A RISC-V toolchain and emulator (see [Assembling and running the output](#assembling-and-running-the-output)) |

## Build

Run from the project root:

```
make            # builds only the CLI      -> dist/asmopt-cli
make cli        # builds only the CLI      -> dist/asmopt-cli
make gui        # builds only the Qt GUI   -> dist/asmopt-gui
```


To remove build output:

```
make clean
```

## Run the CLI

```
./dist/asmopt-cli <input.s> <output.s> [passes]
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

## Repeating until stable

Passes are not run just once. After the last pass (`sched`) finishes, the whole sequence starts again from the first pass on the new code, because one round often exposes work for the next (for example, folding a constant can make a copy dead, which `dce` only removes on the following round). This repeats until a round produces exactly the same code as the one before, or until 10 rounds have run. The output shows `=== Round n ===` for each round. If you pick no passes, there is only one round.

This is handled by the pass manager (`src/PassManager.*`), which both the CLI and the GUI use.

## Examples

```
./dist/asmopt-cli demo.s out.s                 # copy only
./dist/asmopt-cli demo.s out.s all             # every pass
./dist/asmopt-cli demo.s out.s po,dce          # peephole, then dead code
./dist/asmopt-cli demo.s out.s licm            # one pass
./dist/asmopt-cli demo.s out.s sched           # reorder instructions to hide load/mul/div latency
./dist/asmopt-cli demo.s out.s schedx          # also move safe instructions above branches
```

A ready-made sample is in `examples/`:

```
./dist/asmopt-cli examples/input/input1.s out.s all
```

`examples/output/out1.s` shows a result for comparison.

View the result:

```
cat out.s
head -40 out.s      # first 40 lines only
```

While running, each pass prints what it changed (line number, before and after) to the screen.

## Run the GUI

```
./dist/asmopt-gui [file.s]
```

The optional `file.s` is opened on start. In the window you can tick the passes you want (the same ones as the CLI), run them, and compare the original with the optimized code.

## Assembling and running the output

The optimizer's output is a plain `.s` file. The helper script `src/Assm2Execfile/Assm2Exec.sh` turns it into an executable and can run it under QEMU:

```
./src/Assm2Execfile/Assm2Exec.sh [flags] file.s
```

| Flag | Meaning |
|------|---------|
| `-r` | Run the executable after building (uses `qemu-riscv64`) |
| `-b` | Also create raw binaries (`.bin` for code, `.data.bin` for data) |
| `-d` | Print the disassembly |
| `-o NAME` | Output executable name (default: input name without extension) |
| `-e LABEL` | Entry point label (default: `_start`, or the only global label) |
| `-D ADDR` | Data section address (default: `0x10000000`) |
| `-t ADDR` | Text section address (default: linker default) |
| `-h` | Help |

Example:

```
./src/Assm2Execfile/Assm2Exec.sh -r out.s
```

It needs the RISC-V toolchain and QEMU. On Ubuntu/Debian:

```
sudo apt install gcc-riscv64-linux-gnu qemu-user
```

## Tests

Build all the test programs with:

```
make tests
```

This compiles each test driver into `build/tests/`. It only builds them; it does not run them.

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

## Project layout

| Path | Contents |
|------|----------|
| `main.cpp` | Command-line entry point |
| `src/` | Core library: parser, basic blocks, CFG, dominance, liveness, optimization passes, assembly writer |
| `src/PassManager.*` | Runs the passes in order and repeats them until the code stops changing (used by CLI and GUI) |
| `src/AssemblyLines/` | Line and instruction classes (one per RISC-V instruction format) |
| `src/Assm2Execfile/` | Script to assemble, link and run the output |
| `gui/` | Qt GUI |
| `examples/` | Sample input and output |
| `docs/` | Project scope document |
| `dist/` | Built programs |

## Notes

- Always check `out.s` against your input before relying on it.
- Passes run in a fixed order regardless of how you list them on the command line, and the whole sequence repeats until nothing changes.