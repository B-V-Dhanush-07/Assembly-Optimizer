#ifndef UTYPEINSTRUCTION_H
#define UTYPEINSTRUCTION_H

#include "../Instruction.h"
#include <string>

class UTypeInstruction : public Instruction {
protected:
    std::string rd;
    std::string immediate;

    void parseOperands();

public:
    UTypeInstruction(const std::string& line,int line_number);

    ~UTypeInstruction() override;

    const std::string& getRd() const;
    const std::string& getImmediate() const;

    void printLineInfo() const override;

    std::string getDestination() override;
    std::vector<std::string> getSources() override;
};

#endif