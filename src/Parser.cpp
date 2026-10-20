#include "Parser.h"

#include "AssemblyLines/Instruction/RtypeInstruction.h"
#include "AssemblyLines/Instruction/ItypeInstruction.h"
#include "AssemblyLines/Instruction/StypeInstruction.h"
#include "AssemblyLines/Instruction/BtypeInstruction.h"
#include "AssemblyLines/Instruction/UtypeInstruction.h"
#include "AssemblyLines/Instruction/JtypeInstruction.h"

#include "AssemblyLines/Instruction/AtomictypeInstruction.h"
#include "AssemblyLines/Instruction/MultiplytypeInstruction.h"
#include "AssemblyLines/Instruction/FloatingtypeInstruction.h"
#include "AssemblyLines/Instruction/CompressedtypeInstruction.h"
#include "AssemblyLines/Instruction/PseudotypeInstruction.h"

#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <stdexcept>

Parser::~Parser() {
    for (AssemblyLine* line : lines) {
        delete line;
    }
}

static std::string trimLeft(const std::string& str) {
    std::size_t pos = str.find_first_not_of(" \t");
    if (pos == std::string::npos) {
        return "";
    }
    return str.substr(pos);
}

bool Parser::isCommentOrBlank(const std::string& line) {
    std::string trimmed = trimLeft(line);
    if (trimmed.empty()) {
        return true;
    }
    if (trimmed[0] == '#') {
        return true;
    }
    return false;
}

int Parser::findLabelEnd(const std::string& line) {
    int comment = findInlineComment(line);
    std::string code;

    if (comment == -1){
        code = line;
    }
    else{
        code = line.substr(0, comment);
    }

    code = trimLeft(code);
    std::size_t colon = code.find(':');

    if (colon == std::string::npos){
        return -1;
    }

    std::size_t space = code.find_first_of(" \t");
    if (space != std::string::npos && colon > space){
        return -1;
    }
    return static_cast<int>(colon);
}

bool Parser::isDirective(const std::string& line) {
    std::string trimmed = trimLeft(line);
    if (trimmed.empty()) {
        return false;
    }
    if (trimmed[0] == '.') {
        return true;
    }

    // Directive keywords written without the leading dot are never real instructions.
    std::size_t end = trimmed.find_first_of(" \t");
    std::string word = (end == std::string::npos) ? trimmed : trimmed.substr(0, end);
    return word == "section" || word == "global" || word == "globl";
}

int Parser::findInlineComment(const std::string& line) {
    std::size_t pos = line.find('#');
    if (pos == std::string::npos){
            return -1;
    }

    return static_cast<int>(pos);
}

static std::string getMnemonic(const std::string& line) {
    std::string trimmed = trimLeft(line);
    std::size_t space = trimmed.find_first_of(" \t");

    if (space == std::string::npos) {
        return trimmed;
    }

    return trimmed.substr(0, space);
}

static bool startsWith(const std::string& s, const std::string& prefix) {
    return s.rfind(prefix, 0) == 0;
}

Instruction* Parser::createInstruction(const std::string& line,int line_number) {

    std::string mnemonic = getMnemonic(line);

    // R-type instructions
    if (mnemonic == "add" || mnemonic == "sub" || mnemonic == "xor" || mnemonic == "or" || mnemonic == "and" || mnemonic == "sll" || mnemonic == "srl" || mnemonic == "sra" || mnemonic == "slt" || mnemonic == "sltu" ||
        mnemonic == "addw" || mnemonic == "subw" || mnemonic == "sllw" || mnemonic == "srlw" || mnemonic == "sraw") {
        return new RTypeInstruction(line,line_number);
    }

    // Loads/stores written with a symbol instead of "offset(reg)" are pseudo-instructions:
    //   lw rd, symbol          sw rd, symbol, rt
    {
        const bool isLoad  = (mnemonic == "lb" || mnemonic == "lh" || mnemonic == "lw" || mnemonic == "ld");
        const bool isStore = (mnemonic == "sb" || mnemonic == "sh" || mnemonic == "sw" || mnemonic == "sd");

        // Floating-point forms with a symbol: "flw rd, symbol, rt" / "fsw rd, symbol, rt"
        // (rt is the scratch register the address goes through). These are pseudo-instructions too.
        if (mnemonic == "flw" || mnemonic == "fld" || mnemonic == "fsw" || mnemonic == "fsd") {
            Instruction fpProbe(line, line_number);
            const std::vector<std::string>& fpOperands = fpProbe.getOperands();

            if (fpOperands.size() == 3 && fpOperands[1].find('(') == std::string::npos) {
                return new PseudoInstruction(line,line_number);
            }
        }

        if (isLoad || isStore) {
            Instruction probe(line, line_number);
            const std::vector<std::string>& operands = probe.getOperands();

            if (isLoad && operands.size() == 2 && operands[1].find('(') == std::string::npos) {
                return new PseudoInstruction(line,line_number);
            }
            if (isStore && operands.size() == 3) {
                return new PseudoInstruction(line,line_number);
            }
        }
    }

    // I-type instructions
    if (mnemonic == "addi" || mnemonic == "xori" || mnemonic == "ori" || mnemonic == "andi" || mnemonic == "slli" || mnemonic == "srli" || mnemonic == "srai" || mnemonic == "slti" || mnemonic == "sltiu" || mnemonic == "lb" || mnemonic == "lh" || mnemonic == "lw" || mnemonic == "lbu" || mnemonic == "lhu" ||
        mnemonic == "lwu" || mnemonic == "ld" || mnemonic == "addiw" || mnemonic == "slliw" || mnemonic == "srliw" || mnemonic == "sraiw" || mnemonic == "jalr" || mnemonic == "ecall" || mnemonic == "ebreak") {
        return new ITypeInstruction(line,line_number);
    }

    // S-type instructions
    if (mnemonic == "sb" || mnemonic == "sh" || mnemonic == "sw" || mnemonic == "sd") {
        return new STypeInstruction(line,line_number);
    }

    // B-type instructions
    if (mnemonic == "beq" || mnemonic == "bne" || mnemonic == "blt" || mnemonic == "bge" || mnemonic == "bltu" || mnemonic == "bgeu") {
        return new BTypeInstruction(line,line_number);
    }

    // U-type instructions
    if (mnemonic == "lui" || mnemonic == "auipc") {
        return new UTypeInstruction(line,line_number);
    }

    // J-type instructions
    if (mnemonic == "jal") {
        return new JTypeInstruction(line,line_number);
    }

    // Atomic instructions (lr/sc/amo*, word and doubleword, with optional .aq / .rl / .aqrl)
    if (startsWith(mnemonic, "lr.w") || startsWith(mnemonic, "sc.w") ||
        startsWith(mnemonic, "lr.d") || startsWith(mnemonic, "sc.d") ||
        (startsWith(mnemonic, "amo") &&
         (mnemonic.find(".w") != std::string::npos || mnemonic.find(".d") != std::string::npos))) {
        return new AtomicInstruction(line,line_number);
    }

    // Multiply / divide
    if (mnemonic == "mul" || mnemonic == "mulh" || mnemonic == "mulhsu" || mnemonic == "mulhu" ||
        mnemonic == "div" || mnemonic == "divu" || mnemonic == "rem" || mnemonic == "remu" ||
        mnemonic == "mulw" || mnemonic == "divw" || mnemonic == "divuw" ||
        mnemonic == "remw" || mnemonic == "remuw") {
        return new MultiplyInstruction(line,line_number);
    }

    // Compressed instructions
    if (mnemonic.substr(0, 2) == "c.") {
        return new CompressedInstruction(line,line_number);
    }

    // Floating point (flw, fsw, fadd.s, fcvt.*, fmv.*, fabs.s, ...). fence is not one.
    if (!mnemonic.empty() && mnemonic[0] == 'f' && !startsWith(mnemonic, "fence")) {
        return new FloatingPointInstruction(line,line_number);
    }

    // Pseudo instructions
    if (mnemonic == "nop" || mnemonic == "li" || mnemonic == "mv" || mnemonic == "not" || mnemonic == "neg" || mnemonic == "negw" || mnemonic == "sext.w" || mnemonic == "seqz" || mnemonic == "snez" || mnemonic == "sltz" || mnemonic == "sgtz" || mnemonic == "beqz" || mnemonic == "bnez" || mnemonic == "blez" || mnemonic == "bgez" || mnemonic == "bltz" || mnemonic == "bgtz" || mnemonic == "bgt" || mnemonic == "ble" || mnemonic == "bgtu" || mnemonic == "bleu" || mnemonic == "j" || mnemonic == "jr" || mnemonic == "ret" || mnemonic == "call" || mnemonic == "tail" || mnemonic == "la" || mnemonic == "lla") {
        return new PseudoInstruction(line,line_number);
    }

    // Unknown instruction
    return new Instruction(line,line_number);
}

void Parser::parse(const std::string& file_path) {
    // Allow reusing one Parser for several files
    for (AssemblyLine* existing : lines) {
        delete existing;
    }
    lines.clear();
    Instruction::setRegisterStyles(Instruction::RegisterStyles());   // "not detected" until the file is read
    std::ifstream file(file_path);

    if (!file.is_open()) {
        throw std::runtime_error(
            "Could not open assembly file: " + file_path
        );
    }

    std::string line;
    int lineNumber = 1;

    while (std::getline(file, line)) {

        // Store the current physical file line number
        int currentLineNumber = lineNumber++;

        line = trimLeft(line);

        // Full-line comment or blank
        if (isCommentOrBlank(line)) {
            lines.push_back(new Comment(line, currentLineNumber));
            continue;
        }

        int inlineComment = findInlineComment(line);

        // Label
        int labelEnd = findLabelEnd(line);

        if (labelEnd != -1) {
            // 1. Label
            std::string labelPart = line.substr(0, labelEnd + 1);

            lines.push_back(new Label(labelPart, currentLineNumber));

            // 2. Remaining part
            std::string remaining = line.substr(labelEnd + 1);

            remaining = trimLeft(remaining);

            // 3. Check for comment
            int inlineComment = findInlineComment(remaining);

            // Label only
            if (remaining.empty()) {
                continue;
            }

            // 4. Remaining is instruction/directive + comment
            if (inlineComment != -1) {

                std::string codePart = remaining.substr(0, inlineComment);
                std::string commentPart = remaining.substr(inlineComment);

                codePart = trimLeft(codePart);

                // Something exists before '#'
                if (!codePart.empty()) {

                    if (isDirective(codePart)) {
                        lines.push_back(new Directive(codePart,currentLineNumber));
                    }
                    else {
                        Instruction* instruction = createInstruction(codePart,currentLineNumber);

                        setControlFlowInfo(instruction);
                        lines.push_back(instruction);
                    }
                }
                // Add comment
                lines.push_back(new Comment(commentPart,currentLineNumber));
            }

            // 5. Remaining is only instruction/directive
            else {
                if (isDirective(remaining)) {
                    lines.push_back(new Directive(remaining,currentLineNumber));
                }
                else {
                    Instruction* instruction = createInstruction(remaining,currentLineNumber);
                    setControlFlowInfo(instruction);
                    lines.push_back(instruction);
                }
            }
            continue;
        }

        // Directive
        if (isDirective(line)) {
            if (inlineComment == -1) {
                lines.push_back(new Directive(line,currentLineNumber));
            }
            else {
                lines.push_back(new Directive(line.substr(0, inlineComment),currentLineNumber));
                lines.push_back(new Comment(line.substr(inlineComment),currentLineNumber));
            }
            continue;
        }

        // Instruction
        if (inlineComment == -1) {
            Instruction* instruction = createInstruction(line,currentLineNumber);
            setControlFlowInfo(instruction);

            lines.push_back(instruction);
        }
        else {
            // Instruction before '#'
            std::string instructionPart = line.substr(0, inlineComment);

            // Comment starting from '#'
            std::string commentPart = line.substr(inlineComment);

            Instruction* instruction = createInstruction(instructionPart,currentLineNumber);

            setControlFlowInfo(instruction);

            lines.push_back(instruction);
            lines.push_back(new Comment(commentPart,currentLineNumber));
        }
    }

    file.close();

    detectRegisterStyle();
}

// Looks at how the program spells its registers (x5 / f10 versus t0 / fa0) and remembers
// the majority per register class, so instructions created later by the passes use the
// same spelling. Ties and "no evidence" fall back to the ABI names.
void Parser::detectRegisterStyle() {
    int intAbi = 0, intNumeric = 0, fpAbi = 0, fpNumeric = 0;

    for (AssemblyLine* line : lines) {
        if (dynamic_cast<Instruction*>(line) != nullptr) {
            Instruction::countRegisterForms(line->getRawLine(), intAbi, intNumeric, fpAbi, fpNumeric);
        }
    }

    Instruction::RegisterStyles styles;
    styles.detected = true;
    styles.integer  = (intNumeric > intAbi) ? Instruction::RegisterStyle::Numeric : Instruction::RegisterStyle::Abi;
    styles.floating = (fpNumeric  > fpAbi)  ? Instruction::RegisterStyle::Numeric : Instruction::RegisterStyle::Abi;
    Instruction::setRegisterStyles(styles);
}

// Builds an instruction the passes create or rewrite after parsing. The text is first
// re-spelled in the register style of the input program.
Instruction* Parser::makeInstruction(const std::string& line, int line_number) {
    Instruction* instruction = createInstruction(Instruction::applyRegisterStyle(line), line_number);
    setControlFlowInfo(instruction);
    return instruction;
}

void Parser::setControlFlowInfo(Instruction* instruction) {

    const std::string& mnemonic = instruction->getMnemonic();
    const std::vector<std::string>& operands = instruction->getOperands();

    // B-TYPE (target is 3rd operand)
    if (mnemonic == "beq" || mnemonic == "bne" || mnemonic == "blt" || mnemonic == "bge" || mnemonic == "bltu" || mnemonic == "bgeu" || mnemonic == "bgt" || mnemonic == "ble" || mnemonic == "bgtu" || mnemonic == "bleu") {
        instruction->setIsJump(true);

        if (operands.size() >= 3) {
            instruction->setJumpTarget(operands[2]);
        }
        return;
    }

    // Pseudo branches with zero (target is 2nd operand)
    if (mnemonic == "beqz" || mnemonic == "bnez" || mnemonic == "blez" || mnemonic == "bgez" || mnemonic == "bltz" || mnemonic == "bgtz") {
        instruction->setIsJump(true);

        if (operands.size() >= 2) {
            instruction->setJumpTarget(operands[1]);
        }
        return;
    }

    // JAL
    if (mnemonic == "jal") {
        instruction->setIsJump(true);

        // jal rd, label
        if (operands.size() >= 2) {
            instruction->setJumpTarget(operands[1]);

            if (operands[0] == "x1" || operands[0] == "ra") {
                instruction->setIsCall(true);
            }
        }
        // jal label (rd defaults to ra)
        else if (operands.size() == 1) {
            instruction->setJumpTarget(operands[0]);
            instruction->setIsCall(true);
        }
        return;
    }

    // JALR
    if (mnemonic == "jalr") {
        instruction->setIsJump(true);

        // "jalr rs1" writes ra implicitly, "jalr ra, ..." writes it explicitly: both are calls
        if (operands.size() == 1 || (operands.size() >= 1 && (operands[0] == "x1" || operands[0] == "ra"))) {
            instruction->setIsCall(true);
        }

        // Return: "jalr x0, ra, 0" or "jalr zero, 0(ra)"
        if (operands.size() >= 2 && (operands[0] == "x0" || operands[0] == "zero")) {
            const std::string& base = operands[1];
            if (base == "x1" || base == "ra" ||
                base.find("(ra)") != std::string::npos ||
                base.find("(x1)") != std::string::npos) {
                instruction->setIsReturn(true);
            }
        }
        return;
    }

    // j
    if (mnemonic == "j") {
        instruction->setIsJump(true);

        if (operands.size() >= 1) {
            instruction->setJumpTarget(operands[0]);
        }
        return;
    }

    // jr 
    if (mnemonic == "jr") {
        instruction->setIsJump(true);

        if (operands.size() >= 1 && (operands[0] == "x1" || operands[0] == "ra")) {
            instruction->setIsReturn(true);
        }
        return;
    }

    // ret
    if (mnemonic == "ret") {
        instruction->setIsJump(true);
        instruction->setIsReturn(true);
        return;
    }

    // call
    if (mnemonic == "call") {
        instruction->setIsJump(true);
        instruction->setIsCall(true);

        if (operands.size() >= 1) {
            instruction->setJumpTarget(operands[0]);
        }
        return;
    }

    // tail label
    if (mnemonic == "tail") {
        instruction->setIsJump(true);

        if (operands.size() >= 1) {
            instruction->setJumpTarget(operands[0]);
        }
        return;
    }

    // ecall / ebreak / c.ebreak: end the basic block with no successors
    if (mnemonic == "ecall" || mnemonic == "ebreak" || mnemonic == "c.ebreak") {
        instruction->setIsJump(true);
        instruction->setIsReturn(true);
        return;
    }

    // COMPRESSED JUMPS / BRANCHES
    if (mnemonic == "c.j") {
        instruction->setIsJump(true);

        if (operands.size() >= 1) {
            instruction->setJumpTarget(operands[0]);
        }
        return;
    }

    if (mnemonic == "c.jal") {
        instruction->setIsJump(true);
        instruction->setIsCall(true);

        if (operands.size() >= 1) {
            instruction->setJumpTarget(operands[0]);
        }
        return;
    }

    if (mnemonic == "c.jr") {
        instruction->setIsJump(true);

        if (operands.size() >= 1 && (operands[0] == "x1" || operands[0] == "ra")) {
            instruction->setIsReturn(true);
        }
        return;
    }

    if (mnemonic == "c.jalr") {
        instruction->setIsJump(true);
        instruction->setIsCall(true);
        return;
    }

    if (mnemonic == "c.beqz" || mnemonic == "c.bnez") {
        instruction->setIsJump(true);

        if (operands.size() >= 2) {
            instruction->setJumpTarget(operands[1]);
        }
        return;
    }
}

const std::vector<AssemblyLine*>& Parser::getLines() const {
    return lines;
}

std::vector<Instruction*> Parser::getInstructions() const {
    std::vector<Instruction*> result;

    for (AssemblyLine* line : lines) {
        Instruction* instruction = dynamic_cast<Instruction*>(line);
        if (instruction != nullptr) {
            result.push_back(instruction);
        }
    }
    return result;
}

std::vector<Label*> Parser::getLabels() const {
    std::vector<Label*> result;

    for (AssemblyLine* line : lines) {
        Label* label = dynamic_cast<Label*>(line);
        if (label != nullptr) {
            result.push_back(label);
        }
    }
    return result;
}

std::vector<Directive*> Parser::getDirectives() const {
    std::vector<Directive*> result;

    for (AssemblyLine* line : lines) {
        Directive* directive = dynamic_cast<Directive*>(line);
        if (directive != nullptr) {
            result.push_back(directive);
        }
    }
    return result;
}

std::vector<Comment*> Parser::getComments() const {
    std::vector<Comment*> result;

    for (AssemblyLine* line : lines) {
        Comment* comment = dynamic_cast<Comment*>(line);
        if (comment != nullptr) {
            result.push_back(comment);
        }
    }
    return result;
}