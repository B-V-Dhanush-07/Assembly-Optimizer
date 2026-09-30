#include "Instruction.h"

Instruction::Instruction(const std::string& line,int line_number): AssemblyLine(line,line_number){
    mnemonic = findMnemonic();
    operands = findOperands();
    is_jump = false;
    is_call = false;
    is_return = false;
    jump_target = "";
}

Instruction::~Instruction() {}

std::string Instruction::findMnemonic() {
    std::size_t space_position = raw_line.find_first_of(" \t");
    if (space_position == std::string::npos){
        return raw_line;
    }
    return raw_line.substr(0, space_position);
}

std::vector<std::string> Instruction::findOperands() {
    std::vector<std::string> args;
    std::size_t space_position = raw_line.find_first_of(" \t");
    if (space_position == std::string::npos){
        return args;
    }

    std::string operand_part = raw_line.substr(space_position + 1);
    std::size_t start = 0;
    while (start < operand_part.length()) {
        std::size_t comma_position = operand_part.find(',', start);
        if (comma_position == std::string::npos){
            std::string operand = operand_part.substr(start);
            if (!operand.empty()){
                args.push_back(operand);
            }
            break;
        }

        std::string operand = operand_part.substr(start, comma_position - start);
        if (!operand.empty()){
            args.push_back(operand);
        }
        start = comma_position + 1;
    }
    return args;
}

std::string Instruction::getMnemonic() const {
    return mnemonic;
}

std::vector<std::string> Instruction::getOperands() const {
    return operands;
}

bool Instruction::getIsJump() const {
    return is_jump;
}

bool Instruction::getIsCall() const {
    return is_call;
}

bool Instruction::getIsReturn() const {
    return is_return;
}

std::string Instruction::getJumpTarget() const {
    return jump_target;
}

void Instruction::setIsJump(bool value) {
    is_jump = value;
}

void Instruction::setIsCall(bool value) {
    is_call = value;
}

void Instruction::setIsReturn(bool value) {
    is_return = value;
}

void Instruction::setJumpTarget(const std::string& target) {
    jump_target = target;
}

std::vector<Instruction*> Instruction::getParents() const {
    return parents;
}

std::vector<Instruction*> Instruction::getChildren() const {
    return children;
}

void Instruction::addParent(Instruction* instruction) {
    parents.push_back(instruction);
}

void Instruction::addChild(Instruction* instruction) {
    children.push_back(instruction);
}