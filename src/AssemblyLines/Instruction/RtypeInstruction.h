#ifndef RTYPEINSTRUCTION_H
#define RTYPEINSTRUCTION_H

#include "../Instruction.h"
#include <string>

class RTypeInstruction : public Instruction {
protected:
    std::string rd;
    std::string rs1;
    std::string rs2;

    void parseOperands();

public:
    RTypeInstruction(const std::string& line,int line_number);

    ~RTypeInstruction() override;

    const std::string& getRd() const;
    const std::string& getRs1() const;
    const std::string& getRs2() const;

    void printLineInfo() const override; 

    std::string getDestination() override;
    std::vector<std::string> getSources() override;
};

#endif