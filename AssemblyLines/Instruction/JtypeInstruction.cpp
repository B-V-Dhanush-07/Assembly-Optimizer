#include "JtypeInstruction.h"

JTypeInstruction::JTypeInstruction(const std::string& line,int line_number): Instruction(line,line_number){
    parseOperands();
}

JTypeInstruction::~JTypeInstruction() {}

void JTypeInstruction::parseOperands() {
    if (operands.size() >= 2){
        rd = operands[0];
        target_label = operands[1];
    }
}

std::string JTypeInstruction::getRd() const {
    return rd;
}

std::string JTypeInstruction::getTargetLabel() const {
    return target_label;
}