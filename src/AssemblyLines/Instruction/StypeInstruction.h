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

    const std::string& getRs1() const;
    const std::string& getRs2() const;
    const std::string& getImmediate() const;

    void printLineInfo() const override;

    std::string getDestination() override;
    std::vector<std::string> getSources() override;
};

#endif