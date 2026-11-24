# RISC-V Assembly Optimizer

![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)


`asmopt` is a C++20 optimizer for RISC-V assembly. It reads a `.s` file, builds a control-flow representation, applies selected optimization passes, and writes the transformed assembly to another file.

The project provides:
- **CLI:** `asmopt-cli` for scripts and terminal workflows.
- **Desktop GUI:** `asmopt-gui`, built with Qt, for selecting passes and comparing input/output.
- **Correctness checking:** optional execution-based equivalence checks through the Kites simulator.
- **Performance estimates:** a pipeline-aware estimate of instruction count, stalls, cycles, CPI, and execution time.

## Download and run the desktop GUI

A prebuilt Linux AppImage is published on the project's **[GitHub Releases page](../../releases/latest)**. You do not need to install Qt or build the GUI yourself.

1. Open the [latest release](../../releases/latest).
2. Download the `RISC-V_Assembly_Optimizer-x86_64.AppImage` file from the release assets.
3. Open a terminal in the download directory and run:

   ```bash
   chmod +x RISC-V_Assembly_Optimizer-x86_64.AppImage
   ./RISC-V_Assembly_Optimizer-x86_64.AppImage [file.s]
   ```

The optional `file.s` argument opens an assembly file when the GUI starts. For building the CLI, GUI, or AppImage from source, see [Install.md](Install.md).

## Documentation

| Document | What it covers |
|---|---|
| [Install and Run](Install.md) | Dependencies, building the CLI/GUI/AppImage, running the tools, verification, tests, and running generated assembly |
| [Codebase and Implementation](CODEBASE.md) | Internal architecture, assembly representation, CFG/EBB construction, analyses, optimization algorithms, and important source files |
| [Contributing](CONTRIBUTING.md) | Development workflow, tests, coding conventions, and pull requests |
| [Kites CLI](docs/KITES_CLI.md) | Using the simulator used by the equivalence checker |
| [Web app — Home](https://asmopt.onrender.com/) | Use the hosted, browser-based version of the optimizer to submit RISC-V assembly and optimize it remotely; no local build is needed |
| [Web app documentation](https://asmopt.onrender.com/#/docs) | Documentation for the project and its features |

## Web application

The project is also available as a hosted web application:

**[Open the ASMOPT Web App](https://asmopt.onrender.com/)**

The website is the browser-based version of the desktop optimizer. It lets you use the optimizer remotely: open the site, provide your RISC-V assembly code, choose the optimization options available in the interface, and run the optimization without building or installing the application on your own machine. You can use it as a convenient way to try the optimizer from a browser.

The web application complements the local CLI and desktop GUI; it is not merely a page containing documentation. For information about the project, see the [online documentation](https://asmopt.onrender.com/#/docs).

## Core implementation ideas

The optimizer is built around a structured representation of the assembly program rather than repeatedly editing raw text.

1. **Parse and preserve assembly structure.** The parser classifies each source line as a comment, directive, label, or instruction. Instructions are represented by classes corresponding to RISC-V instruction formats. The writer reconstructs the output while keeping comments, directives, labels, and the input's register naming style associated with the appropriate code.
2. **Build a control-flow graph.** Instructions are split into basic blocks. The CFG connects blocks using branch/jump targets and fall-through edges, and identifies the program entry block.
3. **Use extended basic blocks where appropriate.** EBBs group a root block with blocks that have a single predecessor. Constant propagation, copy propagation, and common-subexpression elimination use this structure so facts can flow down single-predecessor paths without being incorrectly carried across merge points.
4. **Run program analyses.** DFS provides traversal orders; dominance supports structural reasoning; natural-loop detection finds loops from back edges; and liveness computes which registers may still be used.
5. **Apply optimization passes.** The pass set includes unreachable-code elimination, constant and copy propagation, common-subexpression elimination, peephole optimization, dead-code elimination, loop-invariant code motion, loop unrolling, and instruction scheduling.
6. **Iterate to a fixed point.** The shared pass manager runs the selected passes in a fixed order and repeats the sequence until the generated code stops changing, subject to a maximum of 10 rounds.
7. **Check and measure the result.** Optional Kites-based verification compares observable program results. The cycle estimator models the selected pipeline to compare the input and output; it is an estimate, not a full simulation.

For the detailed algorithms, pass behavior, source-file map, and design constraints, see [CODEBASE.md](CODEBASE.md).

## Optimization passes

Passes can be selected individually, combined with commas, or run together using `all`.

| CLI name | Optimization |
|---|---|
| `unreach` | Remove unreachable basic blocks |
| `cpf` | Constant propagation and folding |
| `cp` | Copy propagation |
| `ecs` | Common-subexpression elimination |
| `po` | Peephole optimization |
| `dce` | Dead-code elimination |
| `licm` | Loop-invariant code motion |
| `lu` | Loop unrolling |
| `sched` | List-schedule instructions within each basic block |
| `schedx` | `sched` plus safe instruction hoisting above a branch inside an EBB |

`all` runs every pass except `schedx`. Passes run in the optimizer's fixed internal order, not necessarily the order in which names are typed.

## Target processor and scheduling

Scheduling uses one of two in-order pipeline models:

| `--cpu` | Pipeline | Latencies used by the scheduler |
|---|---|---|
| `fwd` (default) | 5-stage with forwarding | ALU 1, load 2, multiply 3, divide 20 cycles |
| `nofwd` | 5-stage without forwarding | ALU/load 3, multiply 5, divide 22 cycles |

The scheduler builds a dependence DAG for each basic block and prioritizes ready instructions with the longest latency-weighted path to the end of the block. It retains a new order only when the modelled cycle count improves. See [CODEBASE.md](CODEBASE.md#instruction-scheduling) for the dependence and safety rules.

## Equivalence checking

Use `--verify` to compare the original program with the final optimized output on Kites, or `--verify-each` to check after every pass that changes the program. By default, the checker compares program output, the configured data-memory region, and return registers `a0` and `a1`. Use `--regs` to choose a different register set.

The checker prepares a compatible copy of the assembly for Kites, including a startup stub and simulator-specific directive/instruction adjustments. See [Install.md](Install.md#equivalence-checking-with-kites) and [docs/KITES_CLI.md](docs/KITES_CLI.md).

## Cycle and time estimates

The CLI's `--cycles` option and the GUI's **Cycles & time** tab estimate executed instructions, stalls, branch/jump penalties, pipeline fill, total cycles, CPI, and time at a chosen clock frequency. Loop trip counts that cannot be determined from the code use the configurable `--loop-iters` assumption. This is intended for before/after comparison, not as a replacement for simulation.

## GUI

The Qt GUI lets you load assembly, select optimization passes and a target processor, optimize, and inspect the input/output differences. It marks removed, changed, moved, and added lines. It also provides analytics, cycle estimates, and an interface for Kites equivalence checking.

![Main window](docs/images/gui-main.png)

<p align="center">
  <img src="./docs/images/gui-analytics.png" alt="Analytics" width="48%">
  <img src="./docs/images/gui-cycles.png" alt="Cycles and time estimate" width="48%">
</p>
<p align="center"><em>Analytics tab (left) and Cycles &amp; time tab (right)</em></p>

## Examples

A sample input is provided in `examples/input/`:

```bash
./dist/asmopt-cli examples/input/input1.s out.s all
```

The corresponding example output is in `examples/output/`. More CLI examples and GUI instructions are in [Install.md](Install.md).

## Project structure

```text
.
├── main.cpp                 # CLI entry point
├── src/                     # Core optimizer library
│   ├── AssemblyLines/       # Assembly line and instruction classes
│   ├── PassManager.*        # Shared optimization pipeline
│   ├── Parser.*             # Assembly parser
│   ├── BasicBlock*           # Basic-block representation and builder
│   ├── ControlFlowGraph.*   # Control-flow graph
│   ├── ExtendedBasicBlock*  # EBB representation and builder
│   ├── Dominance*           # Dominance analysis
│   ├── LivenessAnalysis.*   # Register liveness
│   └── ...                  # Optimization passes, verification, estimation
├── gui/                     # Qt desktop application
├── tests/                   # Pass-specific test drivers and assembly inputs
├── examples/                # Sample assembly input/output
├── docs/                    # Project documentation and images
├── packaging/               # Linux AppImage build scripts
└── external/                # Kites simulator CLI used for verification
```

For a detailed map of the source files, see [CODEBASE.md](CODEBASE.md#source-code-map).

## Contributing

Contributions are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) before opening a pull request.

## License

This project is licensed under the MIT License; see [LICENSE](LICENSE). The bundled `external/kites-cli` simulator has its own terms.

## Authors

- [B.V. Dhanush](https://github.com/B-V-Dhanush-07)
- [V Madhu Srujan Sarvajith](https://github.com/vmss2727)

---

<p align="center">
  <a href="../../" title="View the ASMOPT GitHub repository">
    <img src="https://github.githubassets.com/images/modules/logos_page/GitHub-Mark.png" alt="GitHub Octocat — project repository" width="52">
  </a>
  &nbsp;&nbsp;
  <a href="https://asmopt.onrender.com/" title="Open the ASMOPT web application">
    <img src="https://img.shields.io/badge/Website-Open%20ASMOPT-2563EB?style=for-the-badge&logo=googlechrome&logoColor=white" alt="Open the ASMOPT web application">
  </a>
  &nbsp;&nbsp;
  <a href="https://asmopt.onrender.com/#/docs" title="Read the online documentation">
    <img src="https://img.shields.io/badge/Docs-Online%20Documentation-475569?style=for-the-badge&logo=readthedocs&logoColor=white" alt="ASMOPT online documentation">
  </a>
</p>
<p align="center"><sub>RISC-V Assembly Optimizer · C++20 · Qt · Web</sub></p>
