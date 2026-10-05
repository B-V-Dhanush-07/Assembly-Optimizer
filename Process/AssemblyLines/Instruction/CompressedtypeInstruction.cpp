#include "CompressedtypeInstruction.h"
#include <iostream>
#include <iomanip>

CompressedInstruction::CompressedInstruction(const std::string& line,int line_number): Instruction(line,line_number){}

CompressedInstruction::~CompressedInstruction() {}

void CompressedInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "CompressedtypeInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}