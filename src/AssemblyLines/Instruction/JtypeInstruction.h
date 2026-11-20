#ifndef JTYPEINSTRUCTION_H
#define JTYPEINSTRUCTION_H

#include "../Instruction.h"
#include <string>

class JTypeInstruction : public Instruction {
protected:
    std::string rd;
    std::string target_label;

    void parseOperands();

public:
    JTypeInstruction(const std::string& line,int line_number);

    ~JTypeInstruction() override;

    const std::string& getRd() const;
    const std::string& getTargetLabel() const;

    void printLineInfo() const override;

    std::string getDestination() override;
    std::vector<std::string> getSources() override;
};

#endif