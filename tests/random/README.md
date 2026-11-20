# Random correctness tests

Generates random RISC-V programs, works out the **correct** result of each one independently, and
checks that the optimized program still gives exactly that result on Kites. It doesn't only check that
the output matches the original: a reference interpreter says what the right answer is.

| File | What it is |
|------|------------|
| `gen.cpp` | Random program generator: constants, copies, repeated expressions, dead code, unreachable code, counted loops (also nested), if/else, loads/stores, leaf function calls |
| `refsim.cpp` | Reference RISC-V interpreter for exactly that instruction subset: the correct answer |
| `lib.sh` | `kites_result prog.s`: runs a program on Kites and prints its result in the same format |
| `run_random_tests.sh` | The test run (see below) |
| `calibrate_kites.sh` | Checks that the reference interpreter and Kites agree, instruction by instruction, on edge cases |
| `check_gen.sh` | Checks that every generated program is accepted by the optimizer and terminates |
| `SPEC.md` | The program shape and instruction subset |

What is compared: `a0`, `a1` and the 128-byte data area. Every program stores its results there, so
every value it computes matters.

## 1. Build what is needed (once)

```bash
make cli
cmake -S ../Kites-main-2 -B build/kites -DDISABLE_GUI=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/kites --target kites_cli -j
```

The second and third lines build Kites' own headless CLI from your Kites folder. Change `../Kites-main-2` to
wherever Kites is.

**On Linux (e.g. Fedora)** you can skip the Kites build and pass your own `kites-cli`, for example `-k external/kites-cli`
(the x86-64 build in this repo) or any headless Kites CLI you already have. On Linux Kites writes its results to a
`vm_state` folder in the directory it runs from; the scripts run it from their own temporary folder
(`$KITES_WORK`, default `/tmp/asmopt-kites-<pid>`), so nothing is left in your project. If you build Kites on Fedora,
install `cmake gcc-c++ qt6-qtbase-devel` first. The scripts also need `perl` (used as a portable time-out), which
Fedora normally has.

## 2. Run

```bash
tests/random/run_random_tests.sh -k build/kites/kites-cli              # 100 random programs
tests/random/run_random_tests.sh -k build/kites/kites-cli -n 500 -p    # 500, and every pass on its own too
```

| Option | Meaning |
|--------|---------|
| `-n N` | Number of random programs (default 100) |
| `-s SEED` | First seed (default 1). The same seed always gives the same program, so any failure can be replayed |
| `-z SIZE` | `small`, `medium`, `large` or `mix` (default) |
| `-p` | Also run each pass on its own (`unreach`, `cpf`, `cp`, `ecs`, `po`, `dce`, `licm`, `lu`, `sched`, `schedx`) |
| `-k PATH` | `kites-cli` to use (or set `ASMOPT_KITES`) |
| `-o DIR` | Where results go (default `build/random/run`) |

For every program and both target processors (`fwd`, `nofwd`), the optimized code must give the
reference answer on Kites. The optimizer's own `--verify` check must also agree with that verdict.

## 3. Read the result

The run ends with a summary like this:

```
  all passes, correct (fwd + nofwd)                 200
  all passes, WRONG result                            0
  optimizer error                                     0
  optimizer's --verify agrees with reference        200
  optimizer's --verify disagrees                      0
  skipped: Kites != reference on the ORIGINAL         0
```

**Exit code:** `0` when everything is correct; `1` when any result is wrong, the optimizer fails, or its
`--verify` disagrees.

**A wrong result:** the case is re-run with `--verify-each`, and the summary names the **first pass that
broke it**. Everything needed to replay it is saved in `build/random/run/failures/seed<N>-<variant>/`:
`prog.s`, the optimized code, the expected and the actual result, `diff.txt`, and the logs.

**Kites and the reference disagree on the original program:** the case is skipped, because that isn't
the optimizer's fault. `calibrate_kites.sh` shows which instruction is involved.

## Notes

- Only Kites' **single-cycle** VM is used. The 5-stage VMs of an unmodified Kites build never finish a
  run from the CLI.
- On macOS every Kites run writes to the same folder (`~/Library/Application Support/Kites/vm_state`), so
  runs are one at a time. 100 programs take a few minutes.
