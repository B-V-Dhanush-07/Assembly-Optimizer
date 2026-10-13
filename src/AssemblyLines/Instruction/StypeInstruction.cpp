#include "StypeInstruction.h"
#include <iostream>
#include <iomanip>

STypeInstruction::STypeInstruction(const std::string& line,int line_number): Instruction(line,line_number){
    parseOperands();
}

STypeInstruction::~STypeInstruction() {}

void STypeInstruction::parseOperands() {
    if (operands.size() >= 2) {
        rs2 = operands[0];
        std::string memory_operand = operands[1];
        // The LAST parenthesis pair is the base register: "%lo(sym)(a1)" -> a1, not sym
        std::size_t open_position = memory_operand.rfind('(');
        std::size_t close_position = memory_operand.rfind(')');
        if (open_position != std::string::npos && close_position != std::string::npos && close_position > open_position) {
            immediate = memory_operand.substr(0, open_position);
            rs1 = memory_operand.substr(open_position + 1,close_position - open_position - 1);
        }
    }
}

const std::string& STypeInstruction::getRs1() const {
    return rs1;
}

const std::string& STypeInstruction::getRs2() const {
    return rs2;
}

const std::string& STypeInstruction::getImmediate() const {
    return immediate;
}

void STypeInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "STypeInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}

std::string STypeInstruction::getDestination() {
    return "";
}

// sw rs2, imm(rs1) -> reads the base register rs1 and the stored value rs2
std::vector<std::string> STypeInstruction::getSources() {
    std::vector<std::string> sources;
    if (!rs1.empty()) sources.push_back(rs1);
    if (!rs2.empty()) sources.push_back(rs2);
    return sources;
}