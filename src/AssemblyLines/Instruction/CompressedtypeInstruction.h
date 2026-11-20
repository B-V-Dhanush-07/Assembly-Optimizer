#ifndef COMPRESSEDTYPEINSTRUCTION_H
#define COMPRESSEDTYPEINSTRUCTION_H

#include "../Instruction.h"

class CompressedInstruction : public Instruction {
public:
    CompressedInstruction(const std::string& line,int line_number);

    ~CompressedInstruction() override;

    void printLineInfo() const override;

    std::string getDestination() override;
    std::vector<std::string> getSources() override;
};

#endif