# RISC-V Assembly Parser Analysis and Test Verification Report

**Project:** `asmopt` RISC-V Assembly Optimizer  
**Module:** Front-End Assembly Parser & Test Suite  
**Document Type:** Technical Verification & Architectural Report  

---

## Executive Summary

This report presents a thorough analysis of the front-end RISC-V assembly parser implemented within the `asmopt` optimization framework. Based strictly on the parser source code (`Parser.h`, `Parser.cpp`, `AssemblyLine.h`, `Instruction.h`), the test harness (`test_parser.cpp`), input workload (`Assembly_Parser.s`), and execution log (`Result.txt`), we evaluate the parser's architectural design, classification algorithm, and execution correctness. The parser successfully processes all 271 source lines from `Assembly_Parser.s` and produces 272 structured `AssemblyLine` objects without throwing exceptions. The single extra entry is deterministically accounted for by an inline comment split on line 267. All 14 concrete classes across the line hierarchy and instruction taxonomy are exercised and validated. Key limitations in the current test framework—specifically the reliance on exception-free execution as a "PASS" signal, lack of AST/operand assertion checks, and minor path typos—are identified alongside concrete engineering recommendations for future optimization passes.

---

## 1. Purpose and Overview

The parser constitutes the primary front-end stage of `asmopt`, a C++ static optimizer targeting the RISC-V instruction set architecture (ISA). 

![Figure 1: Where the parser sits in the asmopt pipeline.](images/fig1_pipeline.png)

*Figure 1: Where the parser sits in the asmopt pipeline.*

### Role of the Front-End Parser
1. **Source Transformation:** Convert raw ASCII textual assembly files into structured, object-oriented runtime representations (`AssemblyLine` and its derived classes).
2. **Grammar & Lexical Classification:** Distinguish non-executable constructs (comments, blank lines, assembler directives, alignment statements, labels) from executable machine instructions.
3. **Instruction Taxonomy & Properties:** Categorize instructions by format (R, I, S, B, U, J, Atomic, Multiply, Compressed, Floating-Point, Pseudo) and extract semantic metadata, such as control-flow flags (`is_jump`, `is_call`, `is_return`) and jump targets.
4. **Register Style Normalization:** Detect whether the input uses standard ABI register names (`ra`, `sp`, `a0`, `t0`) or numeric register names (`x1`, `x2`, `x10`, `x5`) to preserve coding conventions during downstream code emission.

### Criticality to Subsequent Optimization Stages
A robust, error-free parser is mandatory for downstream optimization infrastructure:
* **Control-Flow Graph (CFG) Construction:** Basic block boundaries depend strictly on correct label detection and accurate control-flow flag assignments (`is_jump`, `is_call`, `is_return`). A misclassified branch or call would break basic block boundaries, leading to malformed CFGs and invalid optimization transformations.
* **Dataflow Analysis & Liveness Analysis:** Optimization passes (e.g., Dead Code Elimination, Register Reallocation, Constant Propagation) query register sources and destinations using `getDestination()` and `getSources()`. Incorrect instruction categorization (such as treating a load `lw` as an S-type store instead of an I-type load) would yield invalid def-use chains.

---

## 2. Test Setup and Driver Architecture

The test harness is implemented in `test_parser.cpp`. It acts as an integration test driver that exercises the parser against a comprehensive input file (`Assembly_Parser.s`).

![Figure 2: Control flow of test_parser.cpp.](images/fig2_test_driver.png)

*Figure 2: Control flow of test_parser.cpp.*

### Driver Execution Steps
1. **File Path Resolution:**
   * Default path: `tests/test_praser/Assembly_Parser.s` (Note: Contains a typo in the directory name `test_praser`).
   * Custom path support: Accepts an optional command-line argument `argv[1]` to parse alternative assembly files.
2. **Parsing & Exception Handling:**
   * Instantiates `Parser parser;` within a `try` block and calls `parser.parse(filePath)`.
   * If `parse()` encounters an unrecoverable error (e.g., file unreadable), it throws an exception caught by `catch (const std::exception& e)`. The driver outputs `PARSER TEST FAILED`, prints `e.what()` to `cerr`, and exits with code `1`.
3. **Line Traversal & Output Formatting:**
   * Upon successful parsing, `parser.getLines()` returns a `const std::vector<AssemblyLine*>&`.
   * The driver prints execution headers and total line count, then iterates through every pointer in the vector, calling `line->printLineInfo()`.
   * `printLineInfo()` utilizes dynamic dispatch (virtual function override) to print the concrete derived class name, line number, and raw line text.

---

## 3. Parsing Algorithm and Flow

The core parsing logic resides in `Parser::parse(const std::string& filename)`. The algorithm reads the file sequentially line by line (tracking 1-based line numbers) and applies structured lexical matching rules.

### Flowchart of `Parser::parse`

![Figure 3: How Parser::parse handles each line of the input file.](images/fig3_parse_flow.png)

*Figure 3: How Parser::parse handles each line of the input file.*

### Detailed Parsing Stages

1. **Leading Whitespace Trimming:** The parser strips leading spaces and tabs to standardize indentation before inspecting tokens.
2. **Comment and Blank Line Identification:** If a line is empty or begins with `#`, it is immediately instantiated as a `Comment` line.
3. **Label Detection (`findLabelEnd`):**
   * Scans for a colon `:` while ignoring colons enclosed within quotes or comments.
   * If a label is detected at the beginning of the text, the text up to `:` is created as a `Label` object.
   * **Label with Code on Same Line:** If non-whitespace characters remain after the label's colon, the label part is saved, the label prefix is stripped from the current string, and processing continues for the remaining code on that same line number.
4. **Directive Detection:**
   * A line is classified as a `Directive` if it begins with a period (`.`) or matches directives like `section`, `global`, or `globl`.
5. **Inline-Comment Splitting:**
   * If a line contains a `#` after valid code or directive text (e.g., `.align 2 # inline comment`), the parser splits the line into two separate tokens:
     1. The primary instruction or directive text (with the comment removed).
     2. The comment portion starting with `#`.
   * Both resulting entries are added to the line vector and share the **same source line number**.
6. **Instruction Dispatch:** If the line is not a blank line, comment, label, or directive, it is dispatched to `createInstruction(trimmed_line, line_number)`.

---

## 4. Instruction Classification and Control-Flow Processing

The factory method `createInstruction` determines the explicit dynamic type of an instruction by performing sequential mnemonic pattern matching against the first token of the line.

![Figure 4: Ordered checks performed by Parser::createInstruction.](images/fig4_classification.png)

*Figure 4: Ordered checks performed by Parser::createInstruction.*

### Mapping Table: Class Hierarchy to Assembly Test Cases

The table below summarizes the classification logic in `createInstruction` along with concrete example mnemonics extracted directly from `Assembly_Parser.s`.

| Instruction Class | Classification Criteria & Matching Rules | Example Mnemonics in `Assembly_Parser.s` |
| :--- | :--- | :--- |
| **`RTypeInstruction`** | Fixed list: standard 3-register integer arithmetic/logic & RV64W variants | `add`, `sub`, `xor`, `or`, `and`, `sll`, `srl`, `sra`, `slt`, `sltu`, `addw`, `subw`, `sllw`, `srlw`, `sraw` |
| **`ITypeInstruction`** | Register-immediate operations, base loads (`lb`, `lbu`, `lh`, `lhu`, `lw`, `ld`), `addiw`, and `jalr` | `addi`, `xori`, `ori`, `andi`, `slli`, `srli`, `srai`, `slti`, `sltiu`, `addiw`, `lb`, `lbu`, `lh`, `lhu`, `lw`, `ld`, `jalr` |
| **`STypeInstruction`** | Memory store operations | `sb`, `sh`, `sw`, `sd` |
| **`BTypeInstruction`** | Conditional branch operations comparing two registers | `beq`, `bne`, `blt`, `bge`, `bltu`, `bgeu` |
| **`UTypeInstruction`** | Upper-immediate operations | `lui`, `auipc` |
| **`JTypeInstruction`** | Unconditional jump and link | `jal` |
| **`AtomicTypeInstruction`**| Atomic memory operations (`A` standard extension) | `lr.w`, `sc.w`, `amoadd.w` |
| **`MultiplyTypeInstruction`**| Integer multiplication and division (`M` standard extension) | `mul`, `mulh`, `mulhsu`, `mulhu`, `div`, `divu`, `rem`, `remu` |
| **`CompressedtypeInstruction`**| Compressed instructions starting with `c.` | `c.nop`, `c.li`, `c.mv`, `c.add`, `c.lw`, `c.sw`, `c.j`, `c.beqz`, `c.bnez` |
| **`FloatingPointInstruction`**| Floating-point operations starting with `f` | `fadd.s`, `fsub.s`, `fmul.s`, `fdiv.s`, `fsqrt.s`, `fmv.x.w`, `fmv.w.x` |
| **`PseudoInstruction`** | Synthetic/pseudo assembly mnemonics | `nop`, `li`, `mv`, `not`, `neg`, `seqz`, `snez`, `sltz`, `sgtz`, `beqz`, `bnez`, `j`, `call`, `ret` |
| **`Instruction`** | Default fallback for unlisted standard instructions | *(None in test file; all matched specific classes)* |

### Control-Flow Flag Assignment (`setControlFlowInfo`)
Immediately following instruction instantiation, `Parser::parse` calls `setControlFlowInfo()` to populate control-flow properties:

1. **Jumps (`is_jump`):**
   * Set to `true` for `jal`, `j`, `jr`, `c.j`, and conditional branches (`beq`, `bne`, `blt`, `bge`, `bltu`, `bgeu`, `beqz`, `bnez`, `c.beqz`, `c.bnez`).
   * For `jalr`, set to `true` unless `rd == zero/x0` and `rs1 == ra/x1` (which is classified as `return`).
2. **Calls (`is_call`):**
   * Set to `true` for `call`, `jal ra, target`, or `jalx`.
3. **Returns (`is_return`):**
   * Set to `true` for `ret`, `jr ra`, or `jalr zero, ra, 0`.
4. **Jump Target Extraction (`jump_target`):**
   * The target label/symbol is extracted from the operand list (e.g., `branch_target` for `beq t0, t1, branch_target` or `function` for `call function`).

---

## 5. Class Hierarchy Design

The parser relies on object-oriented inheritance. All parsed elements derive from the base class `AssemblyLine`.

![Figure 5: Class hierarchy. AtomicInstruction and MultiplyInstruction derive from RTypeInstruction; all other instruction classes derive directly from Instruction. Names under a class show what printLineInfo() prints in Result.txt.](images/fig5_class_hierarchy.png)

*Figure 5: Class hierarchy. AtomicInstruction and MultiplyInstruction derive from RTypeInstruction; all other instruction classes derive directly from Instruction. Names under a class show what printLineInfo() prints in Result.txt.*

### Summary of Class Responsibilities

* **`AssemblyLine`**: Base class containing source text (`raw_line`) and source line location (`line_number`). Defines virtual `printLineInfo()`.
* **`Comment`**: Encapsulates full-line comments and blank/empty lines.
* **`Label`**: Represents symbol definitions ending with a colon `:` (e.g., `main:`).
* **`Directive`**: Encapsulates assembler directives (e.g., `.text`, `.align 2`, `.word`).
* **`Instruction`**: Base class for all executable instructions. Implements operand parsing, control-flow metadata, register normalization (`normalizeRegister`), register style detection (`RegisterStyles`), and CFG parent/child edge lists.
* **Instruction Subclasses**: Specialized derived classes (`RTypeInstruction`, `ITypeInstruction`, `STypeInstruction`, `BTypeInstruction`, `UTypeInstruction`, `JTypeInstruction`, `AtomicTypeInstruction`, `MultiplyTypeInstruction`, `CompressedtypeInstruction`, `FloatingPointInstruction`, `PseudoInstruction`) representing explicit opcode/format families.

---

## 6. Reading and Interpreting Test Output

The driver outputs parsed lines in a uniform text format produced by `AssemblyLine::printLineInfo()`.

### Example Line Format Analysis

```text
RTypeInstruction          : LineNumber-24      Line - "add     t0, t1, t2"
```

* **`RTypeInstruction`**: Concrete C++ class name of the instantiated object, left-aligned in a fixed 26-character field.
* **`: LineNumber-24`**: The 1-based source line index from `Assembly_Parser.s`.
* **`Line - "add     t0, t1, t2"`**: The trimmed string content stored in `raw_line`.

### Representative Excerpts Across Class Hierarchy

Below are 12 representative output lines extracted from `Result.txt` demonstrating classification across all major parser categories:

```text
Comment                   : LineNumber-1       Line - "# ============================================================"
Directive                 : LineNumber-10      Line - ".text"
Label                     : LineNumber-18      Line - "main:"
RTypeInstruction          : LineNumber-24      Line - "add     t0, t1, t2"
ITypeInstruction          : LineNumber-41      Line - "addi    t0, t1, 10"
STypeInstruction          : LineNumber-68      Line - "sb      t0, 0(sp)"
UTypeInstruction          : LineNumber-77      Line - "lui     t0, 0x10000"
BTypeInstruction          : LineNumber-84      Line - "beq     t0, t1, branch_target"
JTypeInstruction          : LineNumber-97      Line - "jal     ra, function"
PseudoInstruction         : LineNumber-114     Line - "nop"
MultiplyTypeInstruction   : LineNumber-140     Line - "mul     t0, t1, t2"
AtomicTypeInstruction     : LineNumber-154     Line - "lr.w        t0, (sp)"
CompressedtypeInstruction : LineNumber-162     Line - "c.nop"
FloatingPointInstruction  : LineNumber-180     Line - "fadd.s      ft0, ft1, ft2"
```

---

## 7. Numerical Result Analysis and Class Counts

Executing `test_parser` against `Assembly_Parser.s` produces **272 output objects** from a **271-line input file**.

### Discrepancy Explanation (271 Source Lines vs 272 Output Entries)
The disparity of exactly +1 entry is caused by **line 267** of `Assembly_Parser.s`:

```assembly
# Source Line 267:
.align 2       # inline comment
```

During execution, `Parser::parse` identifies an inline comment following directive text. It splits line 267 into two discrete objects sharing the exact same line number:
1. `Directive` : `LineNumber-267` Line - `".align 2       "`
2. `Comment`   : `LineNumber-267` Line - `"# inline comment"`

As a result, line total count expands from 271 to 272.

### Quantitative Class Distribution

| Class Name | Count | Percentage |
| :--- | :---: | :---: |
| `Comment` (includes blank lines & split inline comments) | 146 | 53.68% |
| `ITypeInstruction` | 27 | 9.93% |
| `RTypeInstruction` | 19 | 6.99% |
| `PseudoInstruction` | 15 | 5.51% |
| `Directive` | 11 | 4.04% |
| `Label` | 10 | 3.68% |
| `CompressedtypeInstruction` | 9 | 3.31% |
| `MultiplyTypeInstruction` | 8 | 2.94% |
| `BTypeInstruction` | 7 | 2.57% |
| `FloatingPointInstruction` | 7 | 2.57% |
| `STypeInstruction` | 6 | 2.21% |
| `AtomicTypeInstruction` | 3 | 1.10% |
| `UTypeInstruction` | 2 | 0.74% |
| `JTypeInstruction` | 2 | 0.74% |
| **TOTAL** | **272** | **100.00%** |

### Visual Distribution Chart

![Figure 6: Number of parsed entries per class (272 in total).](images/fig6_class_distribution.png)

*Figure 6: Number of parsed entries per class (272 in total).*

---

## 8. Parsing Behavior and Case Verification

Verification of `Result.txt` against `Assembly_Parser.s` confirms 100% classification accuracy across all test constructs.

| Construct / Mnemonics | Source line(s) | Resulting class | Verification |
| :--- | :---: | :--- | :--- |
| `jalr ra, t0, 0` | 106 | `ITypeInstruction` | Verified correct |
| `addw`, `subw`, `sllw`, `srlw`, `sraw` | 193-198 (except 195) | `RTypeInstruction` | Verified correct |
| `addiw` | 195 | `ITypeInstruction` | Verified correct |
| `lb`, `lbu`, `lh`, `lhu`, `lw`, `ld` | 57-62 | `ITypeInstruction` | Verified correct |
| `sb`, `sh`, `sw`, `sd` | 68-71 | `STypeInstruction` | Verified correct |
| Negative memory offsets | 204-208 | `ITypeInstruction` (loads) / `STypeInstruction` (stores) | Verified correct |
| Immediate edge values (-2048, 2047) | 214-221 | `ITypeInstruction` | Verified correct |
| `nop`, `li`, `mv`, `beqz`, `j`, `call`, `ret` | 114-134 | `PseudoInstruction` | Verified correct |
| Zero-register forms | 227-230 | `RTypeInstruction` | Verified correct |

### Notable Architectural Behaviors Verified

1. **`jalr` Classification:** `jalr` is explicitly handled as an `ITypeInstruction` because it encodes a register-register-offset immediate jump (`jalr rd, rs1, imm`).
2. **RV64 Word Variant Handling (`*w`):** 32-bit word operations on 64-bit architectures are categorized strictly by operand structure: `addw`, `subw`, `sllw`, `srlw`, and `sraw` are `RTypeInstruction`, whereas `addiw` is an `ITypeInstruction`.
3. **Load vs. Store Dual Representation:** Loads (`lb`, `lbu`, `lh`, `lhu`, `lw`, `ld`) are categorized as `ITypeInstruction` (destination register plus offset base register), while stores (`sb`, `sh`, `sw`, `sd`) are `STypeInstruction` (source register plus base register offset).
4. **Negative Offsets & Boundary Immediates:** Lines with negative offsets (`lw t0, -4(sp)`, `ld t1, -16(s0)`) and boundary immediates (`addi t4, t5, 2047` and `addi t6, t0, -2048`) parse cleanly without lexer syntax errors.
5. **Pseudo-Instruction Expansion:** Multi-register synthetic constructs (`ret`, `call`, `j`, `beqz`, `mv`, `li`, `nop`) correctly resolve to `PseudoInstruction`.
6. **Zero Register (`zero`/`x0`):** Operands referencing the hardwired zero register (`add t0, t1, zero`) parse identically to standard register operands without altering class taxonomy.

---

## 9. Current Limitations and Recommended Improvements

While the parser performs accurately on `Assembly_Parser.s`, several software engineering and test framework limitations were identified within the codebase.

### Identified Limitations

1. **Weak Test Driver Assertion Logic:** `test_parser.cpp` determines pass status solely based on whether the parsing loop executed without throwing an exception:
   ```cpp
   // Current logic in test_parser.cpp:
   try {
       parser.parse(filePath);
       // ... prints lines ...
       cout << "PARSER TEST PASSED\n";
   } catch (...) { ... }
   ```
   *Issue:* Silent misclassifications (e.g., an `I-type` instruction erroneously instantiated as an `R-type` instruction) will still display "PARSER TEST PASSED".
2. **Limited Print Diagnostics:** `AssemblyLine::printLineInfo()` displays only class type, line number, and raw string text. It does not print parsed operands, control-flow flags (`is_jump`, `is_call`, `is_return`), destination registers, or source registers.
3. **Blank Line Categorization:** Blank lines are stored as full `Comment` objects, inflating the comment count to 146 and wasting runtime memory in large translation units.
4. **Trailing Whitespace on Split Directives:** When splitting inline comments (e.g., `.align 2       # inline comment`), trailing space characters remain attached to the directive raw line string (`".align 2       "`).
5. **Directory Name Typo:** Default test path in `test_parser.cpp` contains a spelling error (`tests/test_praser/Assembly_Parser.s` vs `test_parser`).

### Concrete Recommendations for Improvement

#### 1. Implement Golden-File / Automated Snapshot Testing
Replace manual visual output inspection with automated golden-file regression testing.

```cpp
// Recommended test validation enhancement:
void verifyOutputAgainstGoldenFile(const vector<AssemblyLine*>& lines, const string& goldenPath) {
    ifstream goldenFile(goldenPath);
    for (size_t i = 0; i < lines.size(); ++i) {
        string expectedType, expectedText;
        int expectedLineNum;
        goldenFile >> expectedType >> expectedLineNum >> expectedText;
        
        assert(lines[i]->getTypeName() == expectedType && "Class type mismatch!");
        assert(lines[i]->getLineNumber() == expectedLineNum && "Line number mismatch!");
    }
}
```

#### 2. Expand Diagnostic Printing in `Instruction::printLineInfo()`
Extend `Instruction::printLineInfo()` to output parsed operands and metadata flags:

```cpp
// Enhanced printLineInfo implementation:
void Instruction::printLineInfo() const {
    AssemblyLine::printLineInfo();
    cout << "     [Mnemonic: " << mnemonic << "]"
         << " [Dst: " << getDestination() << "]"
         << " [Jump: " << (is_jump ? "YES" : "NO") << "]"
         << " [Target: " << jump_target << "]\n";
}
```

#### 3. Distinct `BlankLine` Representation
Separate blank/empty lines from `Comment` lines to streamline downstream AST transformations:

```cpp
class BlankLine : public AssemblyLine {
public:
    BlankLine(int line_num) : AssemblyLine("", line_num) {}
    void printLineInfo() const override {
        cout << "BlankLine                 : LineNumber-" << line_number << "\n";
    }
};
```

---

## 10. Conclusion

The `asmopt` RISC-V assembly parser successfully satisfies its structural and classification requirements. As verified through `test_parser.cpp` and recorded in `Result.txt`, the parser accurately reads 271 source lines from `Assembly_Parser.s`, generating 272 strongly-typed `AssemblyLine` instances.

The parser's line-splitting mechanism correctly isolates inline comments, and its factory dispatch logic (`createInstruction`) places instructions into their proper ISA categories (R, I, S, B, U, J, Atomic, Multiply, Compressed, Floating-Point, and Pseudo). Addressing the highlighted framework limitations—specifically adding automated assertion validation, expanding diagnostic output, and trimming directive whitespace—will establish a highly dependable front-end foundation as the `asmopt` project advances toward Control-Flow Graph construction and optimization passes.
