#include "RtypeInstruction.h"
#include <iostream>
#include <iomanip>

RTypeInstruction::RTypeInstruction(const std::string& line,int line_number): Instruction(line,line_number){
    parseOperands();
}

RTypeInstruction::~RTypeInstruction() {}

// Extracts the register from "(a0)", "0(a0)" or a plain "a0"
static std::string stripBase(const std::string& s) {
    std::size_t l = s.find('(');
    std::size_t r = s.find(')');
    if (l != std::string::npos && r != std::string::npos && r > l) {
        return s.substr(l + 1, r - l - 1);
    }
    return s;
}

void RTypeInstruction::parseOperands() {
    const std::string& op = getMnemonic();
    const bool isLr     = op.rfind("lr.", 0) == 0;
    const bool isScOrAmo = op.rfind("sc.", 0) == 0 || op.rfind("amo", 0) == 0;

    if (isLr && operands.size() >= 2) {
        // lr.w rd, (rs1)
        rd  = operands[0];
        rs1 = stripBase(operands[1]);
        rs2.clear();
    } 
    else if (isScOrAmo && operands.size() >= 3) {
        // sc.w / amo*.w rd, rs2, (rs1)
        rd  = operands[0];
        rs2 = operands[1];
        rs1 = stripBase(operands[2]);
    } 
    else if (operands.size() >= 3) {
        // normal R-type and M extension
        rd  = operands[0];
        rs1 = operands[1];
        rs2 = operands[2];
    }
}

const std::string& RTypeInstruction::getRd() const {
    return rd;
}

const std::string& RTypeInstruction::getRs1() const {
    return rs1;
}

const std::string& RTypeInstruction::getRs2() const {
    return rs2;
}

void RTypeInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "RTypeInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}

std::string RTypeInstruction::getDestination() {
    return rd;
}

// reads rs1 and rs2, in that order
std::vector<std::string> RTypeInstruction::getSources() {
    std::vector<std::string> sources;
    if (!rs1.empty()) sources.push_back(rs1);
    if (!rs2.empty()) sources.push_back(rs2);
    return sources;
}