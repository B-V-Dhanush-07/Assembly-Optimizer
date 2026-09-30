#include "Label.h"
#include "Instruction.h"

Label::Label(const std::string& line,int line_number): AssemblyLine(line,line_number){
    name = findName();
    next_instruction = nullptr;
}

Label::~Label() {}

std::string Label::findName() {
    std::size_t colon_position = raw_line.find(':');
    if (colon_position == std::string::npos){
        return "";
    }
    return raw_line.substr(0, colon_position);
}

std::string Label::getName() const {
    return name;
}

Instruction* Label::getNextInstruction() const {
    return next_instruction;
}

void Label::setNextInstruction(Instruction* instruction) {
    next_instruction = instruction;
}