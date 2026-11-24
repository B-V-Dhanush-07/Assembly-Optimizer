# Install and Run

This guide covers building and running the RISC-V Assembly Optimizer (`asmopt`) from the repository root.

## Use the hosted web application (no local installation)

You can use ASMOPT directly in your browser through the hosted website:

**[https://asmopt.onrender.com/](https://asmopt.onrender.com/)**

This is the web version of the optimizer, not just the documentation site. It runs remotely, so you do not need to install a C++ compiler, Qt, or the command-line application to try it.

1. Open the [ASMOPT Web App](https://asmopt.onrender.com/).
2. Provide or load the RISC-V assembly program in the website's editor.
3. Choose the optimization options provided by the web interface.
4. Run the optimization and inspect the resulting assembly in the browser.

For project and feature documentation, visit the [online documentation](https://asmopt.onrender.com/#/docs).

Use the local installation instructions below when you want to build or run the CLI/desktop application on your own machine.

## 1. Requirements

| Task | Requirements |
|---|---|
| Build the CLI | `make` and a C++20 compiler (`g++` 10+ or `clang++` 10+) |
| Build the GUI | CMake 3.16+ and Qt 5 or Qt 6 (Widgets) |
| Build the Linux GUI AppImage | `podman` and an internet connection for the first build |
| Assemble and run optimized output | RISC-V toolchain and QEMU user-mode emulator |
| Equivalence checking | Kites simulator CLI (`kites-cli`) |

On Ubuntu/Debian, the packages for assembling and running output can be installed with:

```bash
sudo apt install gcc-riscv64-linux-gnu qemu-user
```

The repository includes a Linux x86-64 Kites CLI build under `external/` (if present in your checkout). More details: [KITES_CLI.md](docs/KITES_CLI.md).

## 2. Build

Run commands from the repository root.

```bash
make             # builds the CLI -> dist/asmopt-cli
make cli         # builds only the CLI
make gui         # builds the Qt GUI -> dist/asmopt-gui
make appimage    # builds the Linux GUI AppImage -> dist/*.AppImage
make cpus        # lists supported target processors and Kites VMs
make tests       # builds test drivers into build/tests/
make sched-test  # builds and runs the scheduling tests for both latency models
```

`make gui` requires Qt and CMake. `make appimage` uses Podman; it creates/reuses a builder container and downloads packaging tools on the first run.

To remove generated build output:

```bash
make clean
```

## 3. Run the CLI

Basic syntax:

```bash
./dist/asmopt-cli <input.s> <output.s> [passes] [options]
```

Examples:

```bash
# Parse and write the input without applying optimization passes
./dist/asmopt-cli input.s copied.s

# Run every pass included in "all"
./dist/asmopt-cli input.s optimized.s all

# Run selected passes
./dist/asmopt-cli input.s optimized.s po,dce

# Run only loop-invariant code motion
./dist/asmopt-cli input.s optimized.s licm

# Optimize for a pipeline without forwarding
./dist/asmopt-cli input.s optimized.s all --cpu nofwd

# Print a cycle/time estimate
./dist/asmopt-cli input.s optimized.s all --cycles

# Verify the final output with Kites
./dist/asmopt-cli input.s optimized.s all --verify --kites external/kites-cli

# Verify after every pass that changes the program
./dist/asmopt-cli input.s optimized.s all --verify-each --kites external/kites-cli
```

With no pass argument, the program is rewritten without optimization. Use `all` to run all standard passes; `schedx` is intentionally excluded from `all`.

### Pass names

| Name | Pass |
|---|---|
| `unreach` | Unreachable-code elimination |
| `cpf` | Constant propagation and folding |
| `cp` | Copy propagation |
| `ecs` | Common-subexpression elimination |
| `po` | Peephole optimization |
| `dce` | Dead-code elimination |
| `licm` | Loop-invariant code motion |
| `lu` | Loop unrolling |
| `sched` | Instruction scheduling |
| `schedx` | Scheduling plus safe branch-successor hoisting |
| `all` | All of the above except `schedx` |

The pass manager uses a fixed internal order and repeats the selected sequence until no code changes or 10 rounds have run.

### CLI options

```text
--cpu fwd|nofwd          Select the scheduling pipeline (default: fwd)
--cycles                 Print before/after cycle and time estimates
--clock MHZ              Clock frequency for time estimates (default: 100 MHz)
--loop-iters N           Assumed trip count for loops with unknown bounds (default: 10)
--verify                 Check final output against input using Kites
--verify-each            Check after every changing pass
--kites PATH             Path to kites-cli
--vm NAME                Kites VM: single-cycle, fwd, or nofwd
--regs ret|all|LIST      Registers to compare; ret means a0,a1
--timeout S              Timeout for a Kites run (default: 10 seconds)
```

List the available target CPU and VM names:

```bash
./dist/asmopt-cli --cpu list
make cpus
```

## 4. Run through the Makefile

The Makefile offers a shortcut for common workflows:

```bash
make run IN=prog.s
make run IN=prog.s OUT=optimized.s PASSES=all
make run IN=prog.s OUT=optimized.s PASSES=all CPU=nofwd
make run IN=prog.s OUT=optimized.s PASSES=all VERIFY=1
make run IN=prog.s OUT=optimized.s PASSES=all CYCLES=1
```

## 5. Run the GUI

After building it:

```bash
./dist/asmopt-gui
```

To open a file when the GUI starts:

```bash
./dist/asmopt-gui path/to/program.s
```

Select the desired passes and target processor, then choose **Optimize**. The GUI displays the input and output side by side and marks removed, changed, moved, and added lines. The **Analytics** and **Cycles & time** tabs provide summaries and estimates.

## 6. Build and run the Linux AppImage

You can build the AppImage with:

```bash
make appimage
# or
./packaging/build-appimage.sh
```

The resulting file is placed in `dist/`. Run it with:

```bash
chmod +x dist/*.AppImage
./dist/*.AppImage
```

To open a source file directly:

```bash
./dist/*.AppImage path/to/program.s
```

The build script uses Podman and an Ubuntu 22.04 container to build and package the Qt GUI. The first build downloads `linuxdeploy` and its Qt plugin; later builds can reuse the downloaded tools and builder image.

If you already downloaded an AppImage from the project's GitHub Releases, you do not need to build it:

```bash
chmod +x RISC-V_Assembly_Optimizer-x86_64.AppImage
./RISC-V_Assembly_Optimizer-x86_64.AppImage [file.s]
```

## 7. Equivalence checking with Kites

`--verify` runs the input and optimized output on Kites and compares their observable results. By default, the checker compares program output, the configured data-memory region, and registers `a0` and `a1`.

```bash
./dist/asmopt-cli input.s output.s all --verify --kites external/kites-cli
```

To compare all integer registers:

```bash
./dist/asmopt-cli input.s output.s all --verify --regs all
```

To check after each pass that changes the code:

```bash
./dist/asmopt-cli input.s output.s all --verify-each --kites external/kites-cli
```

The Kites VM can be selected independently of the scheduling target:

```bash
./dist/asmopt-cli input.s output.s all --cpu nofwd --verify --vm nofwd
```

See [docs/KITES_CLI.md](docs/KITES_CLI.md) for simulator setup and details about the checker's preparation of programs for Kites.

## 8. Assemble and run the optimized assembly

The helper script assembles and links a `.s` file, and can run it using QEMU:

```bash
./src/Assm2Execfile/Assm2Exec.sh -r output.s
```

Useful flags:

| Flag | Meaning |
|---|---|
| `-r` | Run the executable using `qemu-riscv64` |
| `-b` | Also create raw code/data binaries |
| `-d` | Print the disassembly |
| `-o NAME` | Set the output executable name |
| `-e LABEL` | Set the entry point label |
| `-D ADDR` | Set the data section address (default `0x10000000`) |
| `-t ADDR` | Set the text section address |
| `-h` | Show help |

The script requires a RISC-V toolchain and QEMU. On Ubuntu/Debian, install them using the command in the Requirements section.

## 9. Build and run tests

Build all test drivers:

```bash
make tests
```

This compiles the drivers into `build/tests/`; it does not run every driver automatically. Run a specific test driver from the repository root so its default input path resolves correctly.

The scheduling test has a dedicated target:

```bash
make sched-test
```

When modifying a pass, add or update a case in its corresponding `tests/test_<PASS>/` folder. For end-to-end semantic checking, use `--verify` or `--verify-each`.

## 10. Example

Try the included sample:

```bash
./dist/asmopt-cli examples/input/input1.s out.s all
cat out.s
```

Compare it with `examples/output/out1.s`.
