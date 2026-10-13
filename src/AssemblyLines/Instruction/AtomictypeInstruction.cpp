#include "AtomictypeInstruction.h"
#include <iostream>
#include <iomanip>

AtomicInstruction::AtomicInstruction(const std::string& line,int line_number): RTypeInstruction(line,line_number){}

AtomicInstruction::~AtomicInstruction() {}

void AtomicInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "AtomicTypeInstruction"
              << ": LineNumber-"
              << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}