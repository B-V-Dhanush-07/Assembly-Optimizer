#include "MultiplytypeInstruction.h"
#include <iostream>
#include <iomanip>

MultiplyInstruction::MultiplyInstruction(const std::string& line,int line_number): RTypeInstruction(line,line_number){}

MultiplyInstruction::~MultiplyInstruction() {}

void MultiplyInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "MultiplyTypeInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}