#include "UtypeInstruction.h"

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

std::string UTypeInstruction::getRd() const {
    return rd;
}

std::string UTypeInstruction::getImmediate() const {
    return immediate;
}