#include "ItypeInstruction.h"
#include <iostream>
#include <iomanip>

ITypeInstruction::ITypeInstruction(const std::string& line,int line_number): Instruction(line,line_number){
    parseOperands();
}

ITypeInstruction::~ITypeInstruction() {}

void ITypeInstruction::parseOperands() {
    if (operands.size() >= 3) {
        rd = operands[0];
        rs1 = operands[1];
        immediate = operands[2];
    }
    else if (operands.size() >= 2) {
        rd = operands[0];
        std::string memory_operand = operands[1];
        std::size_t open_position = memory_operand.find('(');
        std::size_t close_position = memory_operand.find(')');

        if (open_position != std::string::npos && close_position != std::string::npos){
            immediate = memory_operand.substr(0, open_position);
            rs1 = memory_operand.substr(open_position + 1,close_position - open_position - 1);
        }
    }
}

std::string ITypeInstruction::getRd() const {
    return rd;
}

std::string ITypeInstruction::getRs1() const {
    return rs1;
}

std::string ITypeInstruction::getImmediate() const {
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