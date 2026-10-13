#include "BtypeInstruction.h"
#include <iostream>
#include <iomanip>

BTypeInstruction::BTypeInstruction(const std::string& line,int line_number): Instruction(line,line_number){
    parseOperands();
}

BTypeInstruction::~BTypeInstruction() {}

void BTypeInstruction::parseOperands() {
    if (operands.size() >= 3) {
        rs1 = operands[0];
        rs2 = operands[1];
        target_label = operands[2];
    }
}

const std::string& BTypeInstruction::getRs1() const {
    return rs1;
}

const std::string& BTypeInstruction::getRs2() const {
    return rs2;
}

const std::string& BTypeInstruction::getTargetLabel() const {
    return target_label;
}

void BTypeInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "BTypeInstruction"
              << ": LineNumber-"
              << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}

std::string BTypeInstruction::getDestination() {
    return "";
}

// beq/bne/blt/bge/bltu/bgeu rs1, rs2, label -> reads rs1 and rs2
std::vector<std::string> BTypeInstruction::getSources() {
    std::vector<std::string> sources;
    if (!rs1.empty()) sources.push_back(rs1);
    if (!rs2.empty()) sources.push_back(rs2);
    return sources;
}