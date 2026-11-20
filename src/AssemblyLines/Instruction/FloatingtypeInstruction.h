#ifndef FLOATINGTYPEINSTRUCTION_H
#define FLOATINGTYPEINSTRUCTION_H

#include "../Instruction.h"

class FloatingPointInstruction : public Instruction {
public:
    FloatingPointInstruction(const std::string& line,int line_number);

    ~FloatingPointInstruction() override;

    void printLineInfo() const override;

    std::string getDestination() override;
    std::vector<std::string> getSources() override;
};

#endif