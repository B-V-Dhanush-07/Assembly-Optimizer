#include "FloatingtypeInstruction.h"
#include <iostream>
#include <iomanip>

FloatingPointInstruction::FloatingPointInstruction(const std::string& line,int line_number): Instruction(line,line_number){}

FloatingPointInstruction::~FloatingPointInstruction() {}

void FloatingPointInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "FloatingPointInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}