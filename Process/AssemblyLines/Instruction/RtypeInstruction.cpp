#include "RtypeInstruction.h"
#include <iostream>
#include <iomanip>

RTypeInstruction::RTypeInstruction(const std::string& line,int line_number): Instruction(line,line_number){
    parseOperands();
}

RTypeInstruction::~RTypeInstruction() {}

void RTypeInstruction::parseOperands() {
    if (operands.size() >= 3) {
        rd = operands[0];
        rs1 = operands[1];
        rs2 = operands[2];
    }
}

std::string RTypeInstruction::getRd() const {
    return rd;
}

std::string RTypeInstruction::getRs1() const {
    return rs1;
}

std::string RTypeInstruction::getRs2() const {
    return rs2;
}

void RTypeInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "RTypeInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}