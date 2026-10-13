#ifndef LABEL_H
#define LABEL_H

#include "../AssemblyLine.h"

class Instruction;

class Label : public AssemblyLine {
private:
    std::string name;
    Instruction* next_instruction;

    std::string findName();

public:
    Label(const std::string& line,int line_number);

    ~Label() override;

    const std::string& getName() const;

    Instruction* getNextInstruction() const;
    void setNextInstruction(Instruction* instruction);

    void printLineInfo() const override;
};

#endif