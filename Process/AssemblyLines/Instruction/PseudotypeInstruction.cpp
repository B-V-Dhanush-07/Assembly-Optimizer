#include "PseudotypeInstruction.h"
#include <iostream>
#include <iomanip>

PseudoInstruction::PseudoInstruction(const std::string& line,int line_number): Instruction(line,line_number){}

PseudoInstruction::~PseudoInstruction() {}

void PseudoInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "PseudoInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}