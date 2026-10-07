#ifndef INSTRUCTION_H
#define INSTRUCTION_H

#include "../AssemblyLine.h"
#include <string>
#include <vector>

class Instruction : public AssemblyLine {
protected:
    std::string mnemonic;
    std::vector<std::string> operands;

    bool is_jump;
    bool is_call;
    bool is_return;

    std::string jump_target;

    std::vector<Instruction*> parents;
    std::vector<Instruction*> children;

    std::string findMnemonic();
    std::vector<std::string> findOperands();

public:
    Instruction(const std::string& line,int line_number);

    virtual ~Instruction();

    const std::string& getMnemonic() const;
    const std::vector<std::string>& getOperands() const;

    bool getIsJump() const;
    bool getIsCall() const;
    bool getIsReturn() const;

    const std::string& getJumpTarget() const;

    void setIsJump(bool value);
    void setIsCall(bool value);
    void setIsReturn(bool value);
    void setJumpTarget(const std::string& target);

    const std::vector<Instruction*>& getParents() const;
    const std::vector<Instruction*>& getChildren() const;

    void addParent(Instruction* instruction);
    void addChild(Instruction* instruction);

    void printLineInfo() const override;

    virtual std::string getDestination();
    virtual std::vector<std::string> getSources();
};

#endif