# RISC-V Assembly Optimizer

A C++-based RISC-V assembly analysis and optimization project. The project implements a sequence of compiler optimization techniques, starting from assembly parsing and control-flow analysis and progressing towards data-flow optimizations, loop optimizations, and instruction scheduling.

The objective is to analyze RISC-V assembly programs, identify optimization opportunities, and transform the code while preserving its intended behavior.

---

## Project Overview

The optimizer follows a multi-stage pipeline. Each stage performs a specific analysis or transformation that provides the foundation for subsequent optimization passes.

The implementation is organized into individual modules, with dedicated test programs for the different stages.

### Optimization Pipeline

| Stage | Module | Description |
|---|---|---|
| 1 | Parser | Reads RISC-V assembly and classifies lines into instructions, labels, directives, and comments. |
| 2 | Basic Block Construction | Divides the instruction sequence into basic blocks. |
| 3 | Control Flow Graph (CFG) | Constructs the graph representing possible control-flow transitions between basic blocks. |
| 4 | Extended Basic Blocks (EBB) | Groups basic blocks into extended basic blocks based on predecessor relationships. |
| 5 | DFS and RPO | Performs graph traversal and computes reverse postorder. |
| 6 | Dominance Analysis | Determines the dominator relationships between basic blocks. |
| 7 | Unreachable Code Removal (UCR) | Identifies and removes blocks that cannot be reached from the entry block. |
| 8 | Liveness Analysis (LA) | Determines which register values may be used in the future. |
| 9 | Dead Code Elimination (DCE) | Removes instructions whose results are never used and which have no observable side effects. |
| 10 | Constant Propagation and Folding (CPF) | Propagates known constants and evaluates constant expressions. |
| 11 | Copy Propagation (CP) | Replaces register copies with their original source registers where safe. |
| 12 | Common Subexpression Elimination (CSE) | Identifies repeated computations and reuses previously computed results. |
| 13 | Peephole Optimization (PO) | Applies local instruction-level simplifications using small instruction windows. |
| 14 | Natural Loop Detection (NLD) | Identifies natural loops using back edges and dominance information. |
| 15 | Loop-Invariant Code Motion (LICM) | Moves computations that do not change across loop iterations outside the loop when safe. |
| 16 | Instruction Scheduling (SCHED) | Reorders independent instructions while respecting data dependencies. |

The passes are implemented and tested as individual components so that their behavior can be examined independently.

---

## Repository Structure

```text
Assembly-Optimizer/
│
├── src/
│   ├── AssemblyLines/
│   │   └── Instruction/
│   │
│   └── ...
│
├── tests/
│   │
│   ├── test_praser/
│   ├── test_basicblock/
│   ├── test_CFG/
│   ├── test_EBB/
│   ├── test_DFS/
│   ├── test_DOM/
│   ├── test_UCR/
│   ├── test_LA/
│   ├── test_DCE/
│   ├── test_CPF/
│   ├── test_CP/
│   ├── test_CSE/
│   ├── test_PO/
│   ├── test_NLD/
│   ├── test_LICM/
│   └── test_SCHED/
│
├── docs/
│   ├── compiler-optimization-roadmap.txt
│   └── references/
│
└── README.md
```

---

## Understanding the Test Directories

Each test directory focuses on a particular component of the optimizer.

The files inside a test directory generally serve the following purposes.

| File | Purpose |
|---|---|
| `test_NAME.cpp` | Test driver containing the test logic for the corresponding module. |
| `Assembly_NAME.s` | RISC-V assembly input used to exercise the module. |
| `Result.txt` / `Output.txt` | Captured output from the test execution, where provided. |
| `README.md` | Detailed explanation of the module, its algorithm, implementation, and test cases, where provided. |
| `images/` | Diagrams and visual explanations of algorithms, control-flow structures, and test results, where provided. |
| `test_name` | Compiled executable generated from the test source. |
| `test_NAME.o` | Compiled object file generated during compilation. |

### Individual Test Modules

#### 1. `test_praser/` — Assembly Parser

Tests the assembly parser, which reads the input assembly file and classifies its contents.

It handles:
- Instructions and their operands.
- Labels and jump targets.
- Assembly directives.
- Comments and blank lines.
- Different instruction formats.

The parser provides the structured representation required by the remaining modules.

#### 2. `test_basicblock/` — Basic Block Construction

Tests the identification and construction of basic blocks.

A basic block is a maximal sequence of instructions with one entry point and no control-flow transfer into its middle.

The test examines how instructions are grouped and how leaders are identified.

#### 3. `test_CFG/` — Control Flow Graph

Tests the construction of the control-flow graph.

The CFG represents basic blocks as vertices and possible control-flow transitions as directed edges.

The test examines:
- Conditional branches.
- Unconditional jumps.
- Fall-through edges.
- Return instructions.
- Successor and predecessor relationships.

#### 4. `test_EBB/` — Extended Basic Blocks

Tests the grouping of basic blocks into extended basic blocks.

An extended basic block has a root block, and every other block in the group has exactly one predecessor within the CFG.

This structure is useful for performing certain optimizations across multiple basic blocks without crossing ambiguous control-flow merge points.

#### 5. `test_DFS/` — Depth-First Search

Tests graph traversal using DFS.

The traversal is used to explore the CFG and obtain information such as discovery order, finishing order, and reverse postorder.

#### 6. `test_DOM/` — Dominance Analysis

Tests the computation of dominators.

A block A dominates block B if every path from the entry block to B passes through A.

Dominance information is important for identifying loop back edges and understanding control-flow relationships.

#### 7. `test_UCR/` — Unreachable Code Removal

Tests the identification of unreachable basic blocks.

Starting from the entry block, the algorithm traverses the CFG. Blocks that are not visited are unreachable and can be removed.

#### 8. `test_LA/` — Liveness Analysis

Tests register liveness analysis using the USE, DEF, IN, and OUT sets.

The analysis determines whether a register value may be required in the future.

It provides information needed by dead code elimination and other optimizations.

#### 9. `test_DCE/` — Dead Code Elimination

Tests the removal of instructions that compute values that are never subsequently used.

The implementation must preserve instructions with observable side effects, such as stores and calls.

Liveness information is used to determine whether a computed result is still required.

#### 10. `test_CPF/` — Constant Propagation and Folding

Tests the identification and propagation of known constant values.

For example, when an expression uses operands whose values are known at compile time, the expression can be evaluated during optimization rather than at runtime.

The pass also replaces uses of registers with known constants where safe.

#### 11. `test_CP/` — Copy Propagation

Tests the elimination of unnecessary register copies.

For example, if one register contains a copy of another register, subsequent uses may be redirected to the original register as long as the copy relationship remains valid.

#### 12. `test_CSE/` — Common Subexpression Elimination

Tests the identification of repeated expressions.

If the same expression has already been computed and its operands have not changed, the previously computed result can be reused instead of evaluating the expression again.

The implementation must account for register overwrites and memory side effects.

#### 13. `test_PO/` — Peephole Optimization

Tests local instruction-level optimizations.

The algorithm examines small windows of consecutive instructions and applies simplification rules to eliminate redundant operations or replace instruction sequences with simpler equivalents.

#### 14. `test_NLD/` — Natural Loop Detection

Tests the identification of natural loops in the CFG.

A back edge is an edge from a block N to a block H where H dominates N.

The target H acts as the loop header, and the algorithm identifies the corresponding natural loop.

#### 15. `test_LICM/` — Loop-Invariant Code Motion

Tests the movement of loop-invariant instructions outside loops.

An instruction is loop-invariant when its computed value does not change between iterations.

The optimization attempts to move such instructions into a suitable preheader, reducing repeated computation inside the loop.

#### 16. `test_SCHED/` — Instruction Scheduling

Tests instruction reordering within a basic block.

The scheduler considers dependencies between instructions and attempts to arrange independent instructions in a more efficient order.

The goal is to reduce unnecessary pipeline stalls while preserving program behavior.

---

## Testing Methodology and LLM Assistance

Testing and debugging were performed throughout the development of the project, rather than being postponed until the end.

**LLM assistance was used during the development and testing of every project stage.**

The assistance included:

- Understanding the algorithms and their theoretical foundations.
- Reviewing implementation logic and identifying potential edge cases.
- Designing and discussing test scenarios.
- Understanding expected behavior and analyzing test outputs.
- Debugging implementation issues.
- Reviewing whether optimization transformations preserve program semantics.
- Improving explanations and documentation for individual modules.

Each major component has a corresponding test program and test assembly input where applicable. Test outputs were examined during development to understand the behavior of the implementation.

LLM assistance was used as a development and debugging aid; it does not replace the implementation, execution, or validation of the tests.

---

## References

The algorithms and architectural concepts used in this project were studied with the help of the following references.

### Books

1. **Advanced Compiler Design and Implementation** — Steven S. Muchnick.

   Used as a primary reference for control-flow analysis, data-flow analysis, dominators, loop detection, code optimization, and instruction scheduling.

2. **Computer Architecture: A Quantitative Approach, Sixth Edition** — John L. Hennessy and David A. Patterson.

   Used for understanding processor architecture, pipeline behavior, dependencies, and the architectural motivation behind instruction scheduling.

### Online Resources

3. **Instruction Scheduling — Cornell University**

   https://www.cs.cornell.edu/courses/cs6120/2019fa/blog/instruction-scheduling/

4. **Optimizing Compilers — Lecture 14, University of Cambridge**

   https://www.cl.cam.ac.uk/teaching/1718/OptComp/slides/lecture14.pdf

### Additional Reference

5. **RISC-V Reference Card**

   Used as a quick reference for RISC-V instructions, registers, and instruction formats during implementation and testing.

The repository contains the project's own roadmap and the RISC-V reference card. The full copies of the referenced textbooks and online lecture materials are not included.

---

## Development Philosophy

The project was developed incrementally, with each analysis or optimization component implemented and tested separately.

This modular approach makes it easier to:
- Understand individual compiler optimizations.
- Debug individual stages.
- Verify intermediate representations.
- Identify incorrect transformations.
- Extend the optimizer with additional passes.

The overall goal is to build a clear, modular, and testable RISC-V assembly optimization framework.
