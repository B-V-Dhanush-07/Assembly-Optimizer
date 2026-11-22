# kites-cli: the simulator behind the equivalence check

The optimizer checks its output by running the original and the optimized program on the
[Kites](https://github.com/hghit-harshit/Kites) RISC-V simulator and comparing the results
(`--verify`, `--verify-each`, the GUI's **Evaluate**, the website's **Equivalence** tab). It uses the headless command-line build of Kites,
`kites-cli`.

## Getting kites-cli

**Download it** from the [Releases page](../../../releases/latest). Every release has a ready build with the Qt
libraries it needs packed in, so nothing else has to be installed:

| Platform | File | Run it as |
|----------|------|-----------|
| Linux x86-64 | `kites-cli-linux-x86_64.tar.gz` | `kites-cli/kites-cli` |
| Windows | `kites-cli-windows.zip` | `kites-cli\kites-cli.exe` |
| macOS | `kites-cli-macos.zip` | `kites-cli.app/Contents/MacOS/kites-cli` (right-click, Open the first time) |

`external/kites-cli` in this repository is a Linux x86-64 build too, but it needs Qt 6.11 installed.

**Or build it yourself** from the Kites sources (needs `cmake` and Qt 6.9.2 or newer). Kites is a git submodule
of this repository in `external/Kites`, so the quickest way is:

```
git submodule update --init external/Kites   # once: fetch the Kites sources
make kites                                   # -> dist/kites-cli
```

To build from a Kites folder somewhere else: `make kites KITES_SRC=path/to/Kites`.

`make kites` copies Kites to `build/kites-src` (the submodule is not changed) and builds only `kites_cli`, without
the GUI. In that copy it also adds `manager.setBreakpoints({});` after the CLI loads the program: the Kites
version pinned here sets a breakpoint at the end of the program for its GUI, and without that line the 5-stage
VMs stop there and never finish. The release builds do the same. By hand, it is:

```
git clone https://github.com/hghit-harshit/Kites
cmake -S Kites -B Kites/build-cli -DDISABLE_GUI=ON -DCMAKE_BUILD_TYPE=Release
cmake --build Kites/build-cli --target kites_cli -j
```

`DISABLE_GUI=ON` builds it without the GUI, so it runs without a display. On Windows, use Qt for **MinGW**
(and its MinGW 13.1 compiler): Kites uses GCC built-ins that Microsoft's compiler does not have.

## Where the optimizer looks for it

1. `--kites PATH` (CLI) or the path set in the GUI settings
2. `$ASMOPT_KITES`
3. next to `asmopt-cli` and up to 3 folders above it (so `dist/kites-cli` is found)
4. `./kites-cli`, `./dist/kites-cli`
5. `$PATH`

## Using it directly

```
kites-cli prog.s --vm rv5-h-f --mem-dump 0x10000000 4
./dist/asmopt-cli --kites-run prog.s --vm fwd          # same, prepared like --verify does, readable output
```

| `--vm` (Kites name) | Name in the optimizer | Pipeline |
|---------------------|-----------------------|----------|
| `rvss` | `single-cycle` | Single-cycle (default) |
| `rv5-h-f` | `fwd` | 5-stage, hazard detection, forwarding |
| `rv5-h-nf` | `nofwd` | 5-stage, hazard detection, no forwarding |
| `rv5-nh-f`, `rv5-nh-nf` | (accepted, not listed) | 5-stage without hazard detection |

Kites writes its results to `vm_state/` (in the current folder on Linux / Windows,
`~/Library/Application Support/Kites/vm_state/` on macOS): `registers_dump.json`, `memory_dump.json`,
`disassembly.txt`, `errors_dump.json`. The equivalence checker reads them back; how it prepares the
programs for Kites and what has to match is in the README, section
[Checking equivalence with Kites](../README.md#checking-equivalence-with-kites).
