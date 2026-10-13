#ifndef ATOMICTYPEINSTRUCTION_H
#define ATOMICTYPEINSTRUCTION_H

#include "RtypeInstruction.h"

class AtomicInstruction : public RTypeInstruction {
public:
    AtomicInstruction(const std::string& line,int line_number);

    ~AtomicInstruction() override;

    void printLineInfo() const override;
};

#endif