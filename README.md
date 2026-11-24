# RISC-V Assembly Optimizer

![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)

`asmopt` reads a RISC-V assembly file, optionally optimizes it, and writes the result to a new `.s` file. It comes in two forms: a command-line tool (`asmopt-cli`) and a Qt desktop GUI (`asmopt-gui`) that lets you pick passes and view the changes side by side.

## Download and install

No compiler or Qt needed: download two files from the **[Releases page](../../releases/latest)** for your system,
the **GUI** (the optimizer) and **kites-cli** (the simulator the equivalence check runs on).

| System | GUI | kites-cli |
|--------|-----|-----------|
| macOS (Apple silicon, M1 or newer) | `Assembly_Optimizer-macos.zip` | `kites-cli-macos.zip` |
| Windows (64-bit) | `Assembly_Optimizer-windows.zip` | `kites-cli-windows.zip` |
| Linux (x86-64) | `*.AppImage` | `kites-cli-linux-x86_64.tar.gz` |


### Linux

1. Make the AppImage runnable and start it:
   ```
   chmod +x RISC-V_Assembly_Optimizer*.AppImage
   ./RISC-V_Assembly_Optimizer*.AppImage
   ```
2. Unpack kites-cli: `tar -xzf kites-cli-linux-x86_64.tar.gz` gives the folder `kites-cli` with `kites-cli/kites-cli` inside.
### Windows

1. Unzip both files (right-click, **Extract All**). You get the folders `Assembly_Optimizer-windows` and `kites-cli`.
2. Double-click `Assembly_Optimizer-windows\asmopt-gui.exe`. If Windows shows "Windows protected your PC", click
   **More info**, then **Run anyway**.

### macOS

1. Double-click both zips. You get the folder `Assembly_Optimizer-macos` (with `asmopt-gui.app` inside) and `kites-cli.app`.
2. The builds are not signed by Apple, so macOS blocks them the first time. Unblock both once in Terminal
   (adjust the paths if they are not in Downloads):
   ```
   xattr -dr com.apple.quarantine ~/Downloads/Assembly_Optimizer-macos/asmopt-gui.app
   xattr -dr com.apple.quarantine ~/Downloads/kites-cli.app
   ```
3. Double-click `asmopt-gui.app` to start the GUI. `kites-cli.app` is a command-line tool: double-clicking it does
   nothing; the GUI runs it for you (step "Connect Kites" below).

### After installing: connect Kites and run

1. **Connect Kites (once).** In the GUI open **Settings, Settings...** (Ctrl+, / Cmd+,), tab **Kites simulator**, and set the path to
   - Linux: `.../kites-cli/kites-cli`
   - Windows: `...\kites-cli\kites-cli.exe`
   - macOS: `.../kites-cli.app/Contents/MacOS/kites-cli`

   The tab shows whether it was found. (Or put kites-cli next to the optimizer: it is then found automatically.)
2. **Open a program:** **File, Open...** a `.s` file (each download includes `workflow.s` to try).
3. **Optimize:** tick the passes (or **All**), choose the target processor (with / without forwarding), press **Optimize**.
   Every changed line is coloured; the bottom tabs show the pass log, cycles and time, and analytics.
4. **Check it:** press **Evaluate** (left column, or **Run, Evaluate (Kites)**) to run the original and the optimized program on Kites and confirm they behave the same.
5. **Save** the optimized `.s` with **File, Save output as...**.

From the command line instead: `asmopt-cli in.s out.s all --verify --kites path/to/kites-cli`
(see [Run the CLI](#run-the-cli)). To build everything yourself, see [Build](#build).

## Website

Prefer a browser? `make web` starts a local website at <http://localhost:8080> where you can paste or upload a `.s`
file, optimize it, see every change coloured, compare cycles and check equivalence on Kites. See [Website](#website-1).

## Requirements

| For | You need |
|-----|----------|
| CLI | `make` and a C++20 compiler (`g++` 10+ or `clang++` 10+) |
| GUI | `cmake` (3.16+) and Qt 5 or Qt 6 (Widgets) |
| Linux AppImage of the GUI | `podman` (everything else is downloaded or installed inside the container) |
| Running the optimized output | A RISC-V toolchain and emulator (see [Assembling and running the output](#assembling-and-running-the-output)) |
| Equivalence check (`--verify`, `--verify-each`) | The Kites simulator CLI, `kites-cli`: build it for your machine with `make kites` (Kites is a git submodule in `external/Kites`) (needs `cmake` and Qt 6), or use the Linux x86-64 build in `external/`. See [KITES_CLI.md](docs/KITES_CLI.md) |
| Website (`make web`) | `python3` (standard library only) and a browser |

## Build

Clone with the Kites submodule (needed only for `make kites`):

```
git clone --recursive <this repository>
git submodule update --init external/Kites    # if you already cloned without --recursive
```

Run from the project root:

```
make            # builds only the CLI                -> dist/asmopt-cli
make all        # builds cli,gui,linux appimage
make cli        # builds only the CLI                -> dist/asmopt-cli
make gui        # builds only the Qt GUI             -> dist/asmopt-gui
make appimage   # builds the GUI as a Linux AppImage -> dist/*.AppImage (needs podman, see below)
make cpus       # lists the target processors (CPU=fwd / CPU=nofwd) and the Kites VMs
make run IN=prog.s [OUT=out.s] [PASSES=all] [CPU=fwd] [VERIFY=1] [CYCLES=1]
make sched-test # builds and runs the scheduling test (both latency models)
make kites      # builds kites-cli from external/Kites (submodule) -> dist/kites-cli
make web [PORT=8080]                 # starts the website on http://localhost:8080
```


To remove build output:

```
make clean
```

## Run the CLI

```
./dist/asmopt-cli <input.s> <output.s> [passes] [--cpu fwd|nofwd] [--cycles] [--verify | --verify-each]
                  [--kites PATH] [--vm NAME] [--regs ret|all|LIST] [--timeout S] [--json FILE]
./dist/asmopt-cli --kites-run <prog.s> [--vm NAME] [--kites PATH] [--timeout S] [--json FILE]
./dist/asmopt-cli --cpu list        # the target processors, explained
```

| Argument | Meaning |
|----------|---------|
| `input.s` | The assembly file to read |
| `output.s` | Where to write the result |
| `passes` | Optional. Which optimizations to run (see below) |
| `--cpu NAME` | Pipeline the code is optimized for: `fwd` (with forwarding, default) or `nofwd` (without). See [Target processor](#target-processor) |
| `--cycles` | After optimizing, print the [cycle and time estimate](#cycle-and-time-estimate) of input and output for the `--cpu` pipeline |
| `--clock MHZ`, `--loop-iters N` | Clock for the time estimate (default 100 MHz) and trips assumed for loops with an unknown count (default 10) |
| `--verify` | After optimizing, run the input and the output on Kites and check they behave the same (see [Checking equivalence with Kites](#checking-equivalence-with-kites)) |
| `--verify-each` | Check on Kites after **every pass** that changes the code, and stop at the first pass that breaks equivalence |
| `--kites PATH` | Where `kites-cli` is. Default: `$ASMOPT_KITES`, then next to `asmopt-cli` (and up to 3 folders above it), then `./kites-cli`, `./dist/kites-cli`, then `$PATH` |
| `--vm NAME` | Kites processor for `--verify`: `single-cycle` (default), `fwd` (5-stage with forwarding) or `nofwd` (5-stage without forwarding) |
| `--regs LIST` | Which registers must end with the same value: `ret` = `a0`,`a1` (default), `all` = `x1`..`x31`, or a comma list of ABI / x-names such as `a0,a1,s0,s1` or `x8,x9` |
| `--timeout S` | Seconds one Kites run may take before it counts as an infinite loop (default 10) |
| `--json FILE` | Also write every result as JSON: input, output, cycle estimates (with per-block numbers), the Kites report and the per-pass steps. The website uses it; the format is in [web/API.md](web/API.md) |
| `--kites-run FILE` | Do not optimize: run one program on Kites (prepared the same way as for `--verify`) and print its output and non-zero registers |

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

## Target processor

Instruction scheduling depends on the pipeline the code will run on, so you choose it with `--cpu`
(CLI), `CPU=` (Makefile) or the **Target processor** box (GUI). Only forwarding changes the schedule, so
there are two:

| `--cpu` | Pipeline | Latencies the scheduler uses |
|---------|----------|------------------------------|
| `fwd` (default) | 5-stage with forwarding | ALU 1, load 2 (1 stall), mul 3, div 20 cycles |
| `nofwd` | 5-stage without forwarding | ALU/load 3 (2 stalls), mul 5, div 22 cycles |

With forwarding a result is usable by the very next instruction (only a load-use pair stalls). Without it
every result goes through the register file first, so the scheduler puts more independent instructions
between a producer and its user. `fwd` is the table the scheduler always used, so output without `--cpu` is
unchanged.

The Kites VM used by `--verify` is a separate choice with three readable names: `single-cycle` (default),
`fwd`, `nofwd` (`--vm`, or the **VM** box in the GUI).

```
./dist/asmopt-cli in.s out.s all --cpu nofwd                  # schedule for a pipeline without forwarding
./dist/asmopt-cli in.s out.s all --cpu nofwd --verify --vm nofwd   # and check it on that pipeline in Kites
make run IN=in.s CPU=nofwd VERIFY=1                            # the same through the Makefile
```

## Cycle and time estimate

`--cycles` (CLI) or the **Cycles & time** tab (GUI) estimates how many cycles the input and the output take on
the target processor, without running anything:

```
./dist/asmopt-cli examples/workflow.s out.s all --cycles                    # with forwarding (default), 100 MHz
./dist/asmopt-cli in.s out.s all --cpu nofwd --cycles --clock 50 --loop-iters 100
```

```
=== Cycle estimate: 5-stage pipeline with forwarding (fwd) ===
                                   before        after   change
  Instructions (in file)               36           24   -12  (-33.3%)
  Executed instructions                46           24   -22  (-47.8%)
  Stall cycles                         13            0   -13  (-100.0%)
  Branch/jump penalty                   8            2   -6  (-75.0%)
  Pipeline fill                         4            4   -
  Total cycles                         71           30   -41  (-57.7%)
  CPI (cycles/instruction)           1.54         1.25
  Time @ 100 MHz                 710.0 ns     300.0 ns   2.37x faster
```

| Row | How it is computed |
|-----|--------------------|
| Executed instructions | every block's instructions × how often the block runs |
| Stall cycles | operand waits inside each block, with the same pipeline model and latencies as the scheduler (`fwd` or `nofwd`) |
| Branch/jump penalty | 2 flushed cycles per taken branch or jump |
| Pipeline fill | 4 cycles before the first instruction completes |
| CPI, time | total cycles / executed instructions; total cycles / `--clock` (default 100 MHz) |

How often a block runs: a loop (a branch back to an earlier block) multiplies by its trip count, exactly when
it is a counted loop the unroller understands (`li t0, 8 … addi t0, t0, -1; bnez t0, loop`), otherwise
`--loop-iters` (default 10); nested loops multiply; a function runs as often as its call sites together; a
loop's back branch is taken every iteration except the last, any other branch half the time. Values passed
from one block to the next are not charged. It is an estimate for comparing before and after, not a simulation.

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

## Checking equivalence with Kites

The optimizer can check its own result by running the program on the
[Kites](https://github.com/hghit-harshit/Kites) RISC-V simulator (`kites-cli`). How to get and use `kites-cli` on its own
is described in [docs/KITES_CLI.md](docs/KITES_CLI.md).

```
make kites                                                 # once: builds dist/kites-cli from external/Kites
./dist/asmopt-cli in.s out.s all --verify                  # final code only (finds dist/kites-cli itself)
./dist/asmopt-cli in.s out.s all --verify-each --vm fwd    # after every pass, on the 5-stage pipeline
```

**What "equivalent" means.** Both programs must assemble and finish on Kites (no runtime error, no
time-out after 10 s), and must end with:

- the same program output (the `ecall` print / exit lines; `rvss` only, see below),
- the same data memory (1 KB from `0x10000000`, where Kites puts `.data`),
- the same values in the **compared registers**: `a0` and `a1` by default.

Other registers may differ. They are listed as notes, because a pass like `dce` is allowed to change
registers that are dead when the program ends. To compare more, use `--regs` (or the **Registers**
choice in the GUI):

```
./dist/asmopt-cli in.s out.s all --verify --regs all             # strict: x1..x31 must all match
./dist/asmopt-cli in.s out.s all --verify --regs a0,a1,s0,s1     # results plus two saved registers
```

**`--verify` vs `--verify-each`.**

| | `--verify` | `--verify-each` |
|---|---|---|
| What is checked | The final output against the input | The code after **every pass that changed it**, in every round, against the input |
| Kites runs | 2 | 1 + one per changing pass |
| On failure | Prints the differences, exit code 2, `out.s` is still written | Stops at the first bad pass, prints which pass and round, saves that code as `out.s.broken-<pass>-r<round>.s`, does **not** write `out.s`, exit code 2 |

With `--verify-each` every pass is parsed, run and written on its own, so the checker can see the code
in between. Because each pass re-reads the previous pass's file, independent instructions can come out
in a slightly different order than in a normal run (the instructions themselves are the same).
In the GUI, press **Evaluate** (in the Equivalence check box) after Optimize and, for the per-pass check, tick **... after every pass**.

**Exit codes** with `--verify` / `--verify-each`: `0` equivalent, `1` optimizer error,
`2` not equivalent or the check could not run (for example `kites-cli` not found).

**How the program is prepared for Kites.** Kites starts at the first instruction with every register
at 0, and only knows a few directives. So the checker runs a copy of each program with:

- a start-up stub: `sp` is set to `0x7ffffff0`, then `main` (or `_start`) is called, and the
  program exits when it returns,
- `.L` labels renamed (Kites does not accept a leading dot) and unknown directives (`.globl`,
  `.align`, ...) dropped; `.half`, `.asciz`, `.space`, `.quad` become their Kites names.

Both programs get exactly the same changes, so this cannot hide a difference between them.

**The pipelined VMs (`rv5-*`).** These did not work in the first version of the checker: the run
hung until the time-out. The cause is in the current Kites pipeline code (`src/processor/rv5s/`):

| Problem in Kites | Effect | What the checker does now |
|---|---|---|
| `rv5-h-nf`, `rv5-nh-f`, `rv5-h-f` never call their syscall handler | `ecall` does nothing, so `li a7, 10; ecall` did not stop the program: it ran back into `main` and looped until the time-out | The program ends by running off the end of `.text` (Kites stops when the PC is past the last instruction and the pipeline is empty). After `main` returns, the stub jumps to a label on the last instruction |
| `rv5-nh-nf` stops on `ecall` through `RequestStop()`, which also calls `Reset()` | All registers and memory are cleared before they are dumped | Every `ecall` becomes "if `a7` is 10, jump to the end; otherwise do nothing" (`a7` is restored) |
| `rv5-nh-*` have no hazard detection | An instruction that reads a register written by one of the 2 instructions before it gets the old value. This includes Kites' own `li`/`la` expansions (`lui`→`addiw`, `auipc`→`addi`) | 2 `nop`s after every instruction, and `li`/`la` are expanded by the checker (`la` becomes the absolute address of the `.data` label, laid out the same way as the Kites assembler does) |
| No print syscalls in the pipelines | Nothing is printed | Program output is not compared on `rv5-*`, only data memory and `a0`/`a1` |

The report adds a note when any of this applies. This is a work-around on our side.

## Website

`make web` starts a local website (Python 3 standard library, no packages to install) at
<http://localhost:8080>. It runs the real `dist/asmopt-cli` and `kites-cli`, so its numbers are the same as the CLI's.

```
make cli                                # the optimizer
make kites                             # optional: the equivalence check and the Kites runner
make web                                # or: python3 web/server.py --port 8080 [--kites PATH]
```

| Page | What it does |
|------|--------------|
| **Home** | What the tool does and how to use it (CLI, Makefile, GUI, website) |
| **Playground** | Paste, upload or pick an example; choose passes, target processor, clock, loop trips and the Kites check; then Optimize. Results tabs: **Changes** (side-by-side, lines coloured removed / changed / moved / added; click a moved line to jump to where it went), **Cycles & time** (before / after and per block, with the method behind an ⓘ button), **Analytics** (tiles and charts: cycle breakdown, instruction mix, changes per pass), **Equivalence** (Kites verdict, register table, per-pass timeline) and **Log** |
| **Kites runner** | Runs any program on a Kites VM and shows its output and registers |
| **Docs** | Passes with examples, target processors, the cycle formula, the equivalence check, CLI and Makefile reference |
| **About** | Course and team |

The server listens on `127.0.0.1` only: it runs programs on your machine. Each request works in its
own temporary folder. The API is described in [web/API.md](web/API.md).

## Run the GUI

```
./dist/asmopt-gui [file.s]
```

The optional `file.s` is opened on start. In the window you can tick the passes you want (the same ones as the CLI), run them, and compare the original with the optimized code.

After **Optimize** every line that differs is coloured, in both boxes, and gets a tag in the line-number column:

| Colour | Tag | Meaning |
|--------|-----|---------|
| red | `−` | **Removed**: the input line is gone |
| amber | `~12` | **Changed**: rewritten in place; the new (or old) text is line 12 of the other box |
| blue | `→12` / `←5` | **Moved**: the same instruction, reordered (scheduling, LICM); input line 5 is output line 12 |
| green | `+` | **Added**: new in the output (unrolling, rewrites) |

Hover a tag for a one-line explanation, click `→N` / `~N` to jump to the matching line in the other box.

**How much did it improve?** After Optimize a row of tiles above the code boxes shows the result at a glance:
instructions (before → after, %), estimated cycles and speed-up, stall cycles, estimated run
time, changed lines, and how many of the ticked passes changed something (and in how many rounds). The
**Analytics** tab has the details as small charts (hover any bar for its numbers): *before vs after* for every
metric, *changes per pass* (counted from the pass log), and the *instruction mix* (ALU, load, store, mul/div,
branch/jump, NOP) before and after.
The summary under **Optimize** counts each kind (for example `3 removed · 2 changed · 5 moved`).

The window has:

- a **menu bar** (File, Run, Settings, Help) and a **toolbar** (Open, Optimize, Save, Copy ... Settings, Help),
- **Load file** / **Clear** buttons right above the input box and **Copy output** / **Save as...** above the
  output box, each with a line count,
- the pass list and the **Optimize** button on the left, the **Target processor** box under the passes
  (what `sched` optimizes for; see [Target processor](#target-processor)), and the
  **Equivalence check** box:
  press **Evaluate** after Optimize, optionally tick **... after every pass**, and choose which
  **Registers** must match (*Return regs (a0, a1)*, *All registers (x1-x31)* or *Custom...*) and the **VM**
  (*Single-cycle*, *5-stage with forwarding*, *5-stage without forwarding*).
  The check runs in the background and the result is shown in the **Equivalence check** tab.
- **Settings** (Ctrl+,): the target processor (with a table of what each one means), the `kites-cli` path (leave empty to find it automatically and see which one is
  used), the full register list with quick picks (a0-a7, s0-s11, t0-t6, sp/ra), the VM, the time-out and how
  much data memory is compared. The window is not modal and changes apply at once, so you can change
  settings while the optimizer or a check is running; a run that already started keeps its settings, the
  next one uses the new values. Settings are remembered between runs.
- the **bottom panel** (Pass log, Equivalence check, Cycles & time) has **Collapse / Normal / Expand** buttons at
  the right of its tabs (also *View* menu, Ctrl+J and Ctrl+Shift+J); clicking a tab opens a collapsed panel,
  double-clicking a tab toggles full height. In *Cycles & time*, **How is this estimated?** explains the model.
- **Help** (F1): quick start, a table of the passes, how the equivalence check works, and the shortcuts.

## Build the GUI as a Linux AppImage

An AppImage is a single file that runs the GUI on most Linux distributions without installing Qt.

**Just want to use it?** You don't need to build it. Download the latest `.AppImage` from the
Releases page then:

```
chmod +x RISC-V_Assembly_Optimizer-x86_64.AppImage
./RISC-V_Assembly_Optimizer-x86_64.AppImage [file.s]
```

**Building it yourself:**

```
./packaging/build-appimage.sh        # or: make appimage
```

The finished file is written to `dist/` (look for `dist/*.AppImage`). Make it executable if needed and run it:

```
chmod +x dist/*.AppImage
./dist/*.AppImage [file.s]
```

What the script does:

1. Downloads the packaging tools (`linuxdeploy` and its Qt plugin) into `packaging/tools/`, only if they are not there yet.
2. Builds a container image called `asmopt-builder` (Ubuntu 22.04 with a compiler, CMake and Qt 6). This is slow the first time and reused afterwards.
3. Compiles the GUI inside the container and packs it, together with the Qt libraries it needs, into the AppImage.

Notes:

- It builds inside an Ubuntu 22.04 container because an AppImage built directly on a very new distro (for example Fedora 44) can crash at start-up on other systems.
- You need `podman` (`sudo apt install podman` on Ubuntu/Debian, `sudo dnf install podman` on Fedora) and an internet connection for the first run.
- Intermediate files go to `build/appimage/`. Only the finished AppImage goes to `dist/`.
- `packaging/tools/` and `*.AppImage` are large, so they are kept out of git (listed in `.gitignore`).

## Automatic builds (GitHub Actions)

The workflow in `.github/workflows/build.yml` runs on GitHub's servers, so you don't have to build everything by hand.

| When | What happens |
|------|--------------|
| Every push to `master`, and every pull request | Builds the CLI and the GUI on Ubuntu 22.04 and runs a quick check: it optimizes `examples/workflow.s` with every pass and makes sure the output file is not empty. |
| You push a tag that starts with `v` (for example `v1.0`) | Does the above, then builds the Linux AppImage, starts it for 5 seconds on a virtual screen to check it does not crash, and attaches it to a new GitHub Release. |
| You press **Run workflow** in the Actions tab | Builds the AppImage on demand. It is saved as a downloadable file on the run page, and no Release is created. |

The jobs, in order:

1. **build**: compiles the CLI and the GUI and runs the quick check.
2. **appimage**: runs only for a `v*` tag or the manual button. It downloads `linuxdeploy` and its Qt plugin, builds the AppImage and smoke-tests it. It runs on Ubuntu 22.04 on purpose, so the AppImage also works on older distributions.
3. **release**: runs only for a `v*` tag. It collects the AppImage and publishes it on the Releases page.

**To publish a new version:**

```
git tag v1.0
git push origin v1.0
```

After a few minutes the AppImage appears under the repository's Releases. Pushing a tag creates a public release, so test with the **Run workflow** button first.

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
| `src/EquivalenceChecker.*`, `src/StepVerifier.*` | Check the result on the Kites simulator: at the end, or after every pass |
| `src/JsonReport.*` | Writes the results as JSON (`--json`, used by the website) |
| `external/kites-cli` | The Kites simulator CLI used by the equivalence check (Linux x86-64) |
| `external/Kites` | The Kites sources as a git submodule (pinned to one commit), used by `make kites` and the release build |
| `web/` | The website: `server.py` (API + static files), `static/` (pages), `API.md` |
| `src/AssemblyLines/` | Line and instruction classes (one per RISC-V instruction format) |
| `src/Assm2Execfile/` | Script to assemble, link and run the output |
| `gui/` | Qt GUI |
| `packaging/` | Scripts and files to build the GUI as a Linux AppImage |
| `.github/workflows/` | GitHub Actions workflow that builds, tests and publishes releases |
| `examples/` | Sample input and output |
| `docs/` | Project Documents and Kites_cli readme |
| `dist/` | Built programs |

## What each file does

### Top level

| File | What it does |
|------|--------------|
| `main.cpp` | Command-line entry point. Reads the arguments, turns the pass list into a set (`all` expands to every pass except `schedx`) and hands over to the pass manager. |
| `Makefile` | Builds the CLI (`make cli`), the GUI (`make gui`), the Linux AppImage (`make appimage`), `kites-cli` (`make kites`) and the test programs (`make tests`), starts the website (`make web`), and cleans up (`make clean`). |
| `CMakeLists.txt` | Builds the Qt GUI. It compiles everything in `src/` into a library and links the GUI to it. |
| `.gitignore` | Files git should skip (zips, `private/`, `build/`, `.vscode/`, `*.AppImage`, `packaging/tools/`). |

### Core: `src/`

**Driver**

| File | What it does |
|------|--------------|
| `PassManager.h/.cpp` | Runs the chosen passes in a fixed order and repeats the whole sequence until the code stops changing (max 10 rounds). Used by both the CLI and the GUI. With an `afterPass` hook set, it runs every pass as its own step and calls the hook with the code after each pass that changed something. |
| `EquivalenceChecker.h/.cpp` | Runs a `.s` file on `kites-cli` and compares two runs (program output, data memory, the chosen registers - `a0`/`a1` by default, see `--regs`). Prepares the copy given to Kites: start-up stub, label and directive fixes, and for the `rv5-*` VMs the `ecall`, `li`/`la` and hazard-padding rewrites (`--verify`). |
| `StepVerifier.h/.cpp` | Runs the original on Kites once, then the passes one at a time through the pass manager hook, and compares the code after every changing pass with the original. Stops at the first pass that breaks equivalence (`--verify-each`). |
| `Parser.h/.cpp` | Reads the `.s` file line by line and sorts each line into a comment, directive, label or instruction. It also notes whether the file uses `x5`-style or `t0`-style register names. |
| `AssemblyWriter.h/.cpp` | Writes the optimized program back to a `.s` file. Instructions come from the CFG; comments, directives and data labels come from the original lines and are put back in the right places. |

**Program structure**

| File | What it does |
|------|--------------|
| `AssemblyLine.h/.cpp` | Base class for every line of the file (raw text and line number). |
| `BasicBlock.h/.cpp` | One basic block: its labels, instructions, and the blocks that come before and after it. |
| `BasicBlockBuilder.h/.cpp` | Finds the leader instructions and splits the program into basic blocks. |
| `ControlFlowGraph.h/.cpp` | Connects the basic blocks with jump and fall-through edges and picks the entry block (`_start`, else `main`, else the first block). |
| `ExtendedBasicBlock.h/.cpp` | An extended basic block (EBB): a block plus the blocks that can only be reached through it. |
| `ExtendedBasicBlockBuilder.h/.cpp` | Builds the EBBs from the CFG. The constant propagation, copy propagation and common subexpression passes work on these. |

**Analysis**

| File | What it does |
|------|--------------|
| `DepthFirstSearch.h/.cpp` | Depth-first walk over the CFG, giving preorder, postorder and reverse postorder. |
| `Dominance.h/.cpp` | Holds the dominators and the immediate dominator of one block. |
| `DominanceBuilder.h/.cpp` | Computes dominance for every block in the CFG. |
| `Natural_Loopdetection.h/.cpp` | Finds back edges and the natural loops they form. Used by loop-invariant motion and loop unrolling. |
| `LivenessAnalysis.h/.cpp` | Works out which registers are live at the start and end of each block. Used by dead code elimination, loop-invariant motion and `schedx`. |

**Optimization passes** (the names you give on the command line are in brackets)

| File | Pass |
|------|------|
| `Elim_Unreach_Code.h/.cpp` | Removes blocks that can never be reached (`unreach`). |
| `Constant_Prop_Flod.h/.cpp` | Replaces registers with known constant values and folds the arithmetic (`cpf`). |
| `Copy_Prop.h/.cpp` | Uses the original register instead of a copy of it (`cp`). |
| `Elim_Common_SubExp.h/.cpp` | Reuses a result instead of computing the same expression again, using value numbering (`ecs`). |
| `Peephole_Optimization.h/.cpp` | Small local clean-ups: no-ops, self copies, redundant copy pairs, repeated computations, redundant reloads (`po`). |
| `Elim_Dead_Code.h/.cpp` | Removes instructions whose result is never used (`dce`). |
| `Loop_Invariant_Motion.h/.cpp` | Moves computations that do not change inside a loop to a block before the loop (`licm`). |
| `Loop_Unrolling.h/.cpp` | Fully unrolls loops with a small fixed trip count, and partially unrolls others (`lu`). |
| `Instruction_Scheduling.h/.cpp` | Reorders instructions inside each block to hide latency; with `schedx` it can also move safe instructions above a branch (`sched`, `schedx`). The latency table comes from the target processor. |
| `Processor.h/.cpp` | The two target processors (with / without forwarding) and the latencies each gives the scheduler, the three Kites VM choices with readable names, and the `--cpu list` text. |
| `CycleEstimator.h/.cpp` | Static estimate of executed instructions, stalls, branch penalty, cycles, CPI and run time for the target pipeline (`--cycles`, GUI *Cycles & time* tab). |

### Line types: `src/AssemblyLines/`

| File | What it does |
|------|--------------|
| `Comment.h/.cpp` | A comment or blank line. |
| `Directive.h/.cpp` | An assembler directive such as `.data` or `.word`, with its name and arguments. |
| `Label.h/.cpp` | A label such as `main:`, linked to the instruction that follows it. |
| `Instruction.h/.cpp` | Base class for instructions: mnemonic, operands, whether it is a jump, call or return, and the registers it reads and writes. |

### Instruction types: `src/AssemblyLines/Instruction/`

One class per RISC-V instruction format, each with a `.h` and a `.cpp`.

| File prefix | Covers |
|-------------|--------|
| `Rtype` | Register-register instructions such as `add`, `sub`, `and` |
| `Itype` | Immediate, load and `jalr` instructions such as `addi`, `lw` |
| `Stype` | Stores such as `sw` |
| `Btype` | Conditional branches such as `beq`, `bne` |
| `Utype` | `lui` and `auipc` |
| `Jtype` | `jal` |
| `Multiplytype` | The M extension: `mul`, `div`, `rem` |
| `Atomictype` | The A extension: atomic operations |
| `Floatingtype` | Floating-point instructions |
| `Compressedtype` | Compressed (16-bit) instructions |
| `Pseudotype` | Pseudo-instructions such as `li`, `mv`, `la`, `nop`, `ret` |

### Other tools in `src/`

| File | What it does |
|------|--------------|
| `Assm2Execfile/Assm2Exec.sh` | Assembles and links a `.s` file with the RISC-V toolchain and can run it under QEMU. See [Assembling and running the output](#assembling-and-running-the-output). |
| `CpuSpecs/` | A separate small program that prints details of the computer's CPU. It is not part of the optimizer and the Makefile does not build it. |

### GUI: `gui/`

| File | What it does |
|------|--------------|
| `main.cpp` | GUI entry point. Starts the Qt application and opens the file given on the command line, if any. |
| `MainWindow.h/.cpp` | The main window. Holds the menu bar and toolbar, puts the panels together, opens Settings / Help, and runs the optimizer and the Kites check. |
| `PassPanel.h/.cpp` | The list of tick boxes for the passes, the Target processor box, the Optimize button and summary, and the compact Equivalence check box (every pass, registers, VM). |
| `EditorPane.h/.cpp` | A text box with a header row (title, line count, buttons such as Load file / Copy output) that shows the input or output code and can highlight lines. |
| `AppSettings.h/.cpp` | All equivalence-check settings in one struct, saved with QSettings, turned into `EquivalenceChecker::Options`. |
| `SettingsDialog.h/.cpp` | The Settings window: target processor, check VM, time-out, data size, the register list, the `kites-cli` path. |
| `HelpDialog.h/.cpp` | The Help window: quick start, passes, equivalence check, shortcuts. |
| `Optimizer.h/.cpp` | Connects the GUI to the pass manager. It lists the passes, parses a pass list, runs the optimizer and captures its log. |
| `Analytics.h/.cpp` | Works out the analytics numbers: changes per pass (from the pass log), rounds, instruction mix. |
| `AnalyticsView.h/.cpp` | The improvement tiles above the code boxes and the *Analytics* tab charts. |
| `CyclesView.h/.cpp` | The *Cycles & time* tab: before/after table of the cycle estimate, the busiest blocks, clock and loop assumption. |
| `DiffUtil.h/.cpp` | Compares the input and output line by line and sorts every differing line into removed / changed / moved / added (with the matching line in the other box), and counts instructions. |
| `CodeEditor.h/.cpp` | The code box: line-number column with the change markers (coloured strip, `~12` / `→12` tag, tool tip, click to jump). |

### Packaging: `packaging/`

| File | What it does |
|------|--------------|
| `build-appimage.sh` | Builds the AppImage: fetches the tools, builds the container image, then compiles and packs the GUI inside it. |
| `get-tools.sh` | Downloads `linuxdeploy` and its Qt plugin into `packaging/tools/` if they are missing. Called by `build-appimage.sh`. |
| `Containerfile` | Describes the build container: Ubuntu 22.04 with a compiler, CMake and Qt 6. |
| `asmopt-gui.desktop` | The desktop entry (name, icon, category) that goes inside the AppImage. |
| `asmopt-gui.png` | The application icon. |
| `tools/` | Created by `get-tools.sh`. Holds the downloaded tools and is not stored in git. |

### GitHub Actions: `.github/workflows/`

| File | What it does |
|------|--------------|
| `build.yml` | The automatic build. It has three jobs: `build` (compile and quick check), `appimage` (build and smoke-test the AppImage) and `release` (publish the AppImage on GitHub Releases for `v*` tags). |

### Other folders

| Folder | What it holds |
|--------|---------------|
| `examples/input/`, `examples/output/` | A sample program and an example of its optimized result. |
| `docs/` | The project scope document, the implementation report, project report, and [KITES_CLI.md](docs/KITES_CLI.md) (how to use `kites-cli`). |
| `external/` | `kites-cli`, the simulator used by the equivalence check. |
| `dist/` | The built programs (`asmopt-cli`, `asmopt-gui`) and the AppImage. |

## Notes

- Always check `out.s` against your input before relying on it. `--verify` / `--verify-each` do this on Kites for you.
- Passes run in a fixed order regardless of how you list them on the command line, and the whole sequence repeats until nothing changes.

## Contributing

Contributions are welcome! Please read [CONTRIBUTING.md](CONTRIBUTING.md) first.

## License

This project is licensed under the MIT License. See [LICENSE](LICENSE) for details.
`external/kites-cli` is the [Kites simulator](https://github.com/hghit-harshit/Kites)  and has its own terms.

## Authors

- B.V. Dhanush
- V Madhu Srujan Sarvajith

## GUI

![Main window](docs/images/gui-main.png)
*Editor, pass panel and diff view*

<p align="center">
  <img src="docs/images/gui-analytics.png" alt="Analytics" width="48%">
  <img src="docs/images/gui-cycles.png" alt="Cycles and time estimate" width="48%">
</p>
<p align="center"><em>Analytics tab (left) and Cycles &amp; time tab (right)</em></p>
