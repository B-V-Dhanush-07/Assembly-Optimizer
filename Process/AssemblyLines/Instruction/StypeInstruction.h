#ifndef STYPEINSTRUCTION_H
#define STYPEINSTRUCTION_H

#include "../Instruction.h"
#include <string>

class STypeInstruction : public Instruction {
protected:
    std::string rs1;
    std::string rs2;
    std::string immediate;

    void parseOperands();

public:
    STypeInstruction(const std::string& line,int line_number);

    ~STypeInstruction() override;

    std::string getRs1() const;
    std::string getRs2() const;
    std::string getImmediate() const;

    void printLineInfo() const override;

    std::string getDestination();
    std::vector<std::string> getSources();
};

#endif