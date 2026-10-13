#include "ItypeInstruction.h"
#include <iostream>
#include <iomanip>

ITypeInstruction::ITypeInstruction(const std::string& line,int line_number): Instruction(line,line_number){
    parseOperands();
}

ITypeInstruction::~ITypeInstruction() {}

// Splits "imm(reg)" into imm and reg. The LAST parenthesis pair is the base register,
// so "%lo(sym)(a1)" gives imm = "%lo(sym)" and reg = "a1" (a plain find('(') would
// stop at the relocation's own parenthesis and return "sym").
static bool splitMemoryOperand(const std::string& operand, std::string& imm, std::string& reg) {
    std::size_t open_position = operand.rfind('(');
    std::size_t close_position = operand.rfind(')');

    if (open_position == std::string::npos || close_position == std::string::npos || close_position < open_position) {
        return false;
    }
    imm = operand.substr(0, open_position);
    reg = operand.substr(open_position + 1, close_position - open_position - 1);
    return true;
}

void ITypeInstruction::parseOperands() {
    const bool isJalr = (getMnemonic() == "jalr");

    if (operands.size() >= 3) {
        rd = operands[0];
        rs1 = operands[1];
        immediate = operands[2];
    }
    else if (operands.size() == 2) {
        rd = operands[0];

        if (!splitMemoryOperand(operands[1], immediate, rs1) && isJalr) {
            // "jalr rd, rs1" is shorthand for "jalr rd, rs1, 0"
            rs1 = operands[1];
            immediate = "0";
        }
    }
    else if (operands.size() == 1 && isJalr) {
        // "jalr rs1" is shorthand for "jalr ra, rs1, 0"
        rd = "ra";

        if (!splitMemoryOperand(operands[0], immediate, rs1)) {
            rs1 = operands[0];
            immediate = "0";
        }
    }
}

const std::string& ITypeInstruction::getRd() const {
    return rd;
}

const std::string& ITypeInstruction::getRs1() const {
    return rs1;
}

const std::string& ITypeInstruction::getImmediate() const {
    return immediate;
}

void ITypeInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "ITypeInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}

std::string ITypeInstruction::getDestination() {
    return rd;   // "" for ecall/ebreak/fence, which have no rd
}

// rd = rs1 op imm  /  rd = M[rs1 + imm]  -> reads rs1 only
std::vector<std::string> ITypeInstruction::getSources() {
    std::vector<std::string> sources;
    if (!rs1.empty()) sources.push_back(rs1);
    return sources;
}