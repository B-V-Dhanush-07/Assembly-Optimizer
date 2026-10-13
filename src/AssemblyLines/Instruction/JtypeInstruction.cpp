#include "JtypeInstruction.h"
#include <iostream>
#include <iomanip>

JTypeInstruction::JTypeInstruction(const std::string& line,int line_number): Instruction(line,line_number){
    parseOperands();
}

JTypeInstruction::~JTypeInstruction() {}

void JTypeInstruction::parseOperands() {
    if (operands.size() >= 2){
        // jal rd, label
        rd = operands[0];
        target_label = operands[1];
    }
    else if (operands.size() == 1){
        // "jal label" is shorthand for "jal ra, label"
        rd = "ra";
        target_label = operands[0];
    }
}

const std::string& JTypeInstruction::getRd() const {
    return rd;
}

const std::string& JTypeInstruction::getTargetLabel() const {
    return target_label;
}

void JTypeInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "JTypeInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}

std::string JTypeInstruction::getDestination() {
    return rd;
}

// jal only reads the PC and the label/offset, never a register
std::vector<std::string> JTypeInstruction::getSources() {
    return {};
}