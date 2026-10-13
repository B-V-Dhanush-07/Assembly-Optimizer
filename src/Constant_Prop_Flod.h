#ifndef CONSTANT_PROP_FLOD_H
#define CONSTANT_PROP_FLOD_H

#include "BasicBlock.h"
#include "ExtendedBasicBlock.h"
#include "DepthFirstSearch.h"
#include "AssemblyLines/Instruction.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

class Constant_Prop_Flod {
private:
    using ConstantMap = std::unordered_map<std::string, int64_t>;

    DepthFirstSearch dfs;

    void processBlock(BasicBlock* block, ConstantMap& constants);

    void printChange(Instruction* oldInstruction,Instruction* newInstruction) const;

    bool evaluateConstant(Instruction* instruction,const ConstantMap& constants,int64_t& result) const;
    
    bool change_check(Instruction* oldInstruction,Instruction* newInstruction) const;
    
    void foldInstruction(BasicBlock* block, Instruction* instruction, int64_t value);
    void invalidateDestination(Instruction* instruction, ConstantMap& constants);
    void invalidateCallerSavedRegisters(ConstantMap& constants);
    void preserveZeroRegister(ConstantMap& constants);

public:
    Constant_Prop_Flod() = default;
    void run(const std::vector<ExtendedBasicBlock>& ebbs);
};

#endif
