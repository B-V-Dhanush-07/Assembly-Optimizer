# Codebase and Implementation

This document describes how `asmopt` represents a RISC-V assembly program, analyzes its control flow, applies optimizations, and writes the result. Paths and behavior below follow the repository's documented source layout.

## Web application

ASMOPT also has a remotely hosted browser application:

**[Open the web application](https://asmopt.onrender.com/)**

The website provides a browser-based way to use the optimizer without compiling or installing the local CLI or desktop GUI. A user supplies RISC-V assembly, selects the optimization options exposed by the web interface, and requests optimization remotely. The hosted application is therefore another user-facing entry point to the project, alongside `main.cpp` (CLI) and the Qt GUI.

The public site is available at the home URL above. The separate [online documentation](https://asmopt.onrender.com/#/docs) explains the project and its usage. This document describes the repository's local C++ implementation; it does not assume a particular web frontend framework or deployment architecture.

## 1. High-level architecture

The project separates the command-line and GUI front ends from the optimizer core:

```text
                 +-------------------+
                 | CLI: main.cpp     |
                 +---------+---------+
                           |
                           v
                 +-------------------+
                 |   PassManager     |<---- GUI Optimizer
                 +---------+---------+
                           |
                 selected optimization passes
                           |
                           v
+---------+       +-------------------+       +----------------+
| Parser  | ----> | Program structure | ----> | AssemblyWriter |
+---------+       | Basic blocks / CFG|       +----------------+
                  | EBBs and analyses |
                  +-------------------+
                           |
                +----------+-----------+
                |                      |
                v                      v
        Equivalence checker      Cycle estimator
             (Kites)             (pipeline model)
```

The CLI and GUI share the same core library and pass manager. The parser converts source lines into structured objects; the control-flow representation supports analyses and transformations; the writer emits the resulting assembly while preserving source-level formatting information.

## 2. Assembly representation and parsing

### Parser

`src/Parser.h/.cpp` reads the assembly file line by line and classifies each line as one of:

- **Comment / blank line**
- **Directive**, such as `.data` or `.word`
- **Label**, such as `main:`
- **Instruction**

It also records whether the source uses architectural register names (`x5`, `f10`) or ABI aliases (`t0`, `fa0`). Integer and floating-point naming styles are tracked separately.

### Line and instruction classes

`src/AssemblyLines/` contains the common line model:

- `AssemblyLine` is the base class and stores raw text and line-number information.
- `Comment`, `Directive`, and `Label` represent non-instruction source lines.
- `Instruction` stores instruction-level information such as mnemonic, operands, control-flow kind, and registers read/written.

Instruction subclasses are organized by encoding/operand format: R-type, I-type, S-type, B-type, U-type, J-type, multiply, atomic, floating-point, compressed, and pseudo-instructions.

This typed representation gives optimization passes a consistent way to inspect instruction operands and register effects rather than parsing raw assembly strings repeatedly.

## 3. Control-flow representation

### Basic blocks

A basic block is a straight-line sequence of instructions with one entry and control transfer at the end. `BasicBlockBuilder` identifies leaders and splits the instruction stream into blocks. A block records its labels, instructions, predecessor blocks, and successor blocks.

### Control-flow graph

`ControlFlowGraph` connects basic blocks using branch/jump target edges and fall-through edges. It chooses an entry block in this order: `_start`, otherwise `main`, otherwise the first block.

The CFG is the global structure used by reachability, dominance, loop detection, and liveness.

### Extended basic blocks

An extended basic block (EBB) is rooted at a block and includes blocks reachable through single-predecessor continuations. In this representation, merge points and blocks with multiple predecessors begin separate EBB roots. The EBB builder groups blocks so that propagation passes can carry facts along a path where the incoming predecessor is unambiguous, without carrying those facts across a control-flow merge.

The constant propagation, copy propagation, and common-subexpression passes operate over EBBs. Liveness remains a CFG-wide analysis because a register value can be used across EBB boundaries.

## 4. Analyses

### Depth-first search and traversal order

`DepthFirstSearch` provides preorder, postorder, and reverse-postorder traversals of the CFG. These orders are used by later analyses and transformations.

### Dominance

A block `d` dominates a block `b` when every path from the CFG entry to `b` passes through `d`. `Dominance` stores dominance information and immediate dominators; `DominanceBuilder` computes it for the CFG.

Dominance is useful for reasoning about loop structure and the relationship between blocks. The repository's implementation report and tests should be consulted for algorithm-specific details beyond the interface described here.

### Natural-loop detection

`Natural_Loopdetection` finds back edges and the natural loops they define. Loop-invariant code motion and loop unrolling use this loop information.

### Liveness analysis

`LivenessAnalysis` computes the registers live at the entry and exit of each basic block. For each block:

- `USE`: registers read before being defined in that block.
- `DEF`: registers defined in that block.

The analysis iterates backward over the CFG until the sets stabilize:

\[
OUT[B] = \bigcup_{S \in succ(B)} IN[S]
\]

\[
IN[B] = USE[B] \cup (OUT[B] - DEF[B])
\]

The result supports dead-code elimination, loop-invariant code motion, and the safety checks used by `schedx`.

## 5. Optimization passes

Each pass is implemented in its own header/source pair under `src/`.

| Pass | Main idea | Important constraints / use |
|---|---|---|
| Unreachable-code elimination (`unreach`) | Removes basic blocks not reachable from the CFG entry | CFG/EBB structure must remain consistent after removal |
| Constant propagation and folding (`cpf`) | Tracks known constant register values and substitutes/folds operations | Uses EBB structure to avoid carrying facts through ambiguous merges |
| Copy propagation (`cp`) | Replaces uses of a copied register with the original register where valid | Operates over EBB paths |
| Common-subexpression elimination (`ecs`) | Reuses an already computed expression instead of recomputing it | Uses value numbering and EBB structure |
| Peephole optimization (`po`) | Performs small local cleanups such as no-op, self-copy, redundant-copy, repeated-computation, and redundant-reload removal | Local instruction-window transformations |
| Dead-code elimination (`dce`) | Removes definitions whose values are not live and whose instructions have no required side effect | Uses liveness; stores and calls are not treated as ordinary dead register definitions |
| Loop-invariant code motion (`licm`) | Moves computations that do not change across loop iterations to a block before the loop | Uses natural-loop information and liveness/safety constraints |
| Loop unrolling (`lu`) | Fully unrolls small fixed-trip-count loops and partially unrolls other supported loops | Depends on recognized loop structure |
| Instruction scheduling (`sched`) | Reorders independent instructions to reduce pipeline stalls | Builds a dependence DAG per basic block and uses target latencies |
| Extended scheduling (`schedx`) | Also hoists selected safe instructions from a single-predecessor branch successor above the branch | Requires liveness and branch/dependence/safety checks; excluded from `all` |

### Fixed-point pass manager

`PassManager.h/.cpp` is the shared driver used by both CLI and GUI. It executes selected passes in a fixed internal order, then repeats the sequence because one pass can expose opportunities for another. For example, constant folding can make a value unused, allowing dead-code elimination to remove its producer on a later round.

The process stops when a complete round produces no code changes or after 10 rounds. The manager also provides an after-pass hook used by step-by-step equivalence verification.

## 6. Instruction scheduling

The `sched` pass constructs a dependence DAG for each basic block. It accounts for:

- Register read-after-write (RAW) dependencies.
- Register write-after-read (WAR) dependencies.
- Register write-after-write (WAW) dependencies.
- Ordering between loads and stores that may access the same memory.

The scheduler selects ready instructions using the longest latency-weighted path to the end of the block as its priority. Latencies are supplied by `Processor` / `Instruction_Scheduling::Latencies` for the selected target model. The new order is retained only if the modelled cycle count decreases.

The control-transfer instruction at the end of a block remains last. Calls, atomics, fences, CSR accesses, unknown instructions, and directives in the middle of a block act as scheduling barriers.

Two target models are available:

| Target | Pipeline | Latencies used |
|---|---|---|
| `fwd` | 5-stage with forwarding | ALU 1, load 2, multiply 3, divide 20 cycles |
| `nofwd` | 5-stage without forwarding | ALU/load 3, multiply 5, divide 22 cycles |

`schedx` adds a constrained form of branch-successor hoisting. It can move an instruction from the beginning of a branch's single-predecessor successor above the branch only when it is a non-faulting plain integer ALU operation, its result is dead on the other path, the branch does not read that result, and the move fits an otherwise idle pipeline slot without slowing the other path.

## 7. Output reconstruction

`AssemblyWriter.h/.cpp` writes the transformed instruction sequence back to assembly. Instructions are taken from the CFG, while comments, directives, and data labels are reattached using the original parsed lines.

When instructions move, whole-line comments and directives between instructions travel with the instruction that follows them; inline comments remain attached to their instruction. New or rewritten instructions use the register spelling style detected from the input (integer and floating-point styles are decided separately).

This separation is important: optimization passes work on structured instructions and blocks, while the writer is responsible for producing readable assembly and retaining source annotations.

## 8. Correctness checking and performance estimation

### Kites equivalence checker

`EquivalenceChecker.h/.cpp` runs the original and optimized programs on the Kites simulator and compares their observable results. The documented comparison includes program output (where supported), a configured data-memory region, and selected registers (`a0` and `a1` by default; configurable with `--regs`).

Kites expects a constrained assembly environment, so the checker prepares copies of the programs using a startup stub and simulator-compatible label/directive adjustments. The checker also handles known differences in the pipelined Kites VMs. `StepVerifier.h/.cpp` uses the pass manager's after-pass hook to compare the program after every changing pass and stop at the first failure.

Verification is an execution-based check for the selected inputs and simulator model; it should not be interpreted as a proof for every possible input.

### Cycle estimator

`CycleEstimator.h/.cpp` estimates executed instructions, data-hazard stalls, branch/jump penalties, pipeline fill, total cycles, CPI, and runtime for the chosen target pipeline. Loop execution counts use recognized counted-loop information where available and otherwise use the configured loop-iteration assumption. This is a static comparison model, not a full processor simulation.

## 9. Source-code map

### Top level

| Path | Responsibility |
|---|---|
| `main.cpp` | CLI argument parsing and optimizer entry point |
| `Makefile` | CLI, GUI, AppImage, test, and cleanup targets |
| `CMakeLists.txt` | Qt GUI build configuration |

### Core library: `src/`

| File / directory | Responsibility |
|---|---|
| `PassManager.*` | Runs passes in fixed order and repeats to a fixed point |
| `Parser.*` | Parses assembly source lines |
| `AssemblyWriter.*` | Reconstructs optimized assembly |
| `AssemblyLine.*` | Base class for source lines |
| `BasicBlock.*`, `BasicBlockBuilder.*` | Basic-block model and construction |
| `ControlFlowGraph.*` | CFG edges and entry block |
| `ExtendedBasicBlock.*`, `ExtendedBasicBlockBuilder.*` | EBB model and construction |
| `DepthFirstSearch.*` | CFG traversals |
| `Dominance.*`, `DominanceBuilder.*` | Dominance information |
| `Natural_Loopdetection.*` | Back-edge and natural-loop detection |
| `LivenessAnalysis.*` | Register liveness |
| `Elim_Unreach_Code.*` | Unreachable-code elimination |
| `Constant_Prop_Flod.*` | Constant propagation and folding |
| `Copy_Prop.*` | Copy propagation |
| `Elim_Common_SubExp.*` | Common-subexpression elimination |
| `Peephole_Optimization.*` | Local peephole cleanup |
| `Elim_Dead_Code.*` | Dead-code elimination |
| `Loop_Invariant_Motion.*` | Loop-invariant code motion |
| `Loop_Unrolling.*` | Loop unrolling |
| `Instruction_Scheduling.*` | Instruction scheduling |
| `Processor.*` | Pipeline models and scheduling latencies |
| `CycleEstimator.*` | Static cycle/time estimates |
| `EquivalenceChecker.*` | Final input/output equivalence check |
| `StepVerifier.*` | Per-changing-pass equivalence check |
| `AssemblyLines/` | Comment/directive/label/instruction hierarchy and instruction-format classes |
| `Assm2Execfile/` | Assembly/link/run helper script |
| `CpuSpecs/` | Separate CPU information utility |

### GUI: `gui/`

| File | Responsibility |
|---|---|
| `main.cpp` | Qt application entry point |
| `MainWindow.*` | Main window, menus, toolbar, and panels |
| `PassPanel.*` | Pass selection, target processor, and optimization controls |
| `EditorPane.*`, `CodeEditor.*` | Input/output editors and change markers |
| `Optimizer.*` | GUI interface to the shared pass manager |
| `AppSettings.*`, `SettingsDialog.*` | Persistent GUI settings and settings dialog |
| `HelpDialog.*` | In-app help |
| `Analytics.*`, `AnalyticsView.*` | Optimization analytics and charts |
| `CyclesView.*` | Cycle/time estimate presentation |
| `DiffUtil.*` | Input/output line comparison |

### Tests, examples, packaging, and automation

| Path | Responsibility |
|---|---|
| `tests/test_<PASS>/` | Pass-specific test driver and assembly input |
| `examples/input/`, `examples/output/` | Example source and optimized output |
| `docs/` | Project documentation, images, and Kites CLI guide |
| `external/` | Kites CLI used by the equivalence checker |
| `packaging/` | Linux AppImage packaging scripts and resources |
| `.github/workflows/build.yml` | Automated builds, checks, AppImage packaging, and release workflow |
| `dist/` | Locally built CLI, GUI, and AppImage outputs |

## 10. Where to start when changing the project

- **Adding or changing a pass:** inspect the relevant pass pair in `src/`, then register it in `src/PassManager.cpp` and `main.cpp` as appropriate. Add a focused case under `tests/test_<PASS>/`.
- **Changing instruction semantics or register effects:** inspect `Instruction.*` and the relevant class under `src/AssemblyLines/Instruction/`. Analyses and scheduling rely on correct read/write information.
- **Changing block construction or control flow:** inspect `BasicBlockBuilder.*` and `ControlFlowGraph.*`, then check EBB construction, dominance, and loop detection.
- **Changing liveness-dependent transformations:** inspect `LivenessAnalysis.*` and its consumers (`dce`, `licm`, and `schedx`).
- **Changing output formatting:** inspect `AssemblyWriter.*` and the source-line classes.
- **Changing CLI/GUI behavior:** the CLI starts in `main.cpp`; the GUI is under `gui/`. Both use the shared optimizer core.

For build commands, test commands, and usage examples, see [Install.md](Install.md).
