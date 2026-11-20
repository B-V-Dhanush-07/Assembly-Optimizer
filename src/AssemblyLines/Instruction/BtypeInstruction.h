#ifndef BTYPEINSTRUCTION_H
#define BTYPEINSTRUCTION_H

#include "../Instruction.h"
#include <string>

class BTypeInstruction : public Instruction {
protected:
    std::string rs1;
    std::string rs2;
    std::string target_label;

    void parseOperands();

public:
    BTypeInstruction(const std::string& line,int line_number);

    ~BTypeInstruction() override;

    const std::string& getRs1() const;
    const std::string& getRs2() const;
    const std::string& getTargetLabel() const;

    void printLineInfo() const override;

    std::string getDestination() override;
    std::vector<std::string> getSources() override;
};

#endif