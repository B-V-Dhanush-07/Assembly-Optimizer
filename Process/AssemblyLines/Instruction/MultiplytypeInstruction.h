#ifndef MULTIPLYTYPEINSTRUCTION_H
#define MULTIPLYTYPEINSTRUCTION_H

#include "RtypeInstruction.h"

class MultiplyInstruction : public RTypeInstruction {
public:
    MultiplyInstruction(const std::string& line,int line_number);

    ~MultiplyInstruction() override;

    void printLineInfo() const override;
};

#endif