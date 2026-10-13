#include "UtypeInstruction.h"
#include <iostream>
#include <iomanip>

UTypeInstruction::UTypeInstruction(const std::string& line,int line_number): Instruction(line,line_number){
    parseOperands();
}

UTypeInstruction::~UTypeInstruction() {}

void UTypeInstruction::parseOperands() {
    if (operands.size() >= 2){
        rd = operands[0];
        immediate = operands[1];
    }
}

const std::string& UTypeInstruction::getRd() const {
    return rd;
}

const std::string& UTypeInstruction::getImmediate() const {
    return immediate;
}

void UTypeInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "UTypeInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}

std::string UTypeInstruction::getDestination() {
    return rd;
}

// No register is read: lui uses only the immediate, auipc uses the PC
std::vector<std::string> UTypeInstruction::getSources() {
    return {};
}