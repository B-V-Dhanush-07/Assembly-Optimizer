#ifndef ITYPEINSTRUCTION_H
#define ITYPEINSTRUCTION_H

#include "../Instruction.h"
#include <string>

class ITypeInstruction : public Instruction {
protected:
    std::string rd;
    std::string rs1;
    std::string immediate;

    void parseOperands();

public:
    ITypeInstruction(const std::string& line,int line_number);

    ~ITypeInstruction() override;

    const std::string& getRd() const;
    const std::string& getRs1() const;
    const std::string& getImmediate() const;

    void printLineInfo() const override;

    std::string getDestination() override;
    std::vector<std::string> getSources() override;
};

#endif