#ifndef ELIM_COMMOM_SUBEXP_H
#define ELIM_COMMOM_SUBEXP_H

#include "ExtendedBasicBlock.h"
#include "AssemblyLines/Instruction.h"
#include "DepthFirstSearch.h"

#include <string>
#include <unordered_map>
#include <vector>

class Elim_Commom_SubExp {
private:
    // Expression key -> register currently holding its computed value.
    using ExpressionTable = std::unordered_map<std::string, std::string>;

    // Register -> value number.
    using ValueNumberMap = std::unordered_map<std::string, int>;

    // Each scope contains expressions introduced in one block.
    using ScopeStack = std::vector<ExpressionTable>;

    // Determine whether an instruction is eligible for value numbering.
    bool isEligible(Instruction* instruction) const;

    bool isCommutative(const std::string& opcode) const;

    bool isLoad(Instruction* instruction) const;

    bool isStore(Instruction* instruction) const;

    // Invalidate expressions involving a register that is overwritten.
    void killRegister(ScopeStack& scopes,ValueNumberMap& valueNumbers,const std::string& reg) const;

    void killLoadExpressions(ScopeStack& scopes) const;

    // Obtain or assign a value number to a register or constant operand.
    int getValueNumber(const std::string& operand,ValueNumberMap& valueNumbers,int& nextValueNumber) const;

    std::string buildExpressionKey(Instruction* instruction,ValueNumberMap& valueNumbers,int& nextValueNumber) const;

    std::string findExpression(const ScopeStack& scopes,const std::string& key) const;

    void removeRegisterEntries(ScopeStack& scopes,const std::string& reg) const;

    void replaceWithMove(BasicBlock* block,Instruction* instruction,const std::string& sourceRegister) const;

    // Process instructions in one basic block.
    void processBlock(BasicBlock* block,ScopeStack& scopes,ValueNumberMap& valueNumbers,int& nextValueNumber) const;

    void printChange(Instruction* oldInstruction,Instruction* newInstruction) const;

public:
    void run(const std::vector<ExtendedBasicBlock>& ebbs);
};

#endif