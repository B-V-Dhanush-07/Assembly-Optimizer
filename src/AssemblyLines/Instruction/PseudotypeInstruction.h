#ifndef PSEUDOTYPEINSTRUCTION_H
#define PSEUDOTYPEINSTRUCTION_H

#include "../Instruction.h"

class PseudoInstruction : public Instruction {
public:
    PseudoInstruction(const std::string& line,int line_number);

    ~PseudoInstruction() override;

    void printLineInfo() const override; 

    std::string getDestination() override;
    std::vector<std::string> getSources() override;
};

#endif