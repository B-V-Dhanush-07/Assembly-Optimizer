#ifndef COPY_PROP_H
#define COPY_PROP_H

#include "ExtendedBasicBlock.h"
#include "ControlFlowGraph.h"
#include "LivenessAnalysis.h"
#include "AssemblyLines/Instruction.h"
#include "DepthFirstSearch.h"

#include <string>
#include <unordered_map>
#include <vector>

class Copy_Prop {
private:
    using CopyMap = std::unordered_map<std::string, std::string>;

    // Identify register-copy instructions and return the source register.
    bool isRegisterCopy(Instruction* instruction,std::string& source) const;

    // Resolve chains of register copies.
    std::string resolve(const CopyMap& copies,const std::string& reg) const;

    // Invalidate mappings affected by a register overwrite.
    void killRegister(CopyMap& copies,const std::string& reg) const;

    // Invalidate everything a call may overwrite (ra, t0-t6, a0-a7).
    void killCallerSaved(CopyMap& copies) const;

    // ABI name -> xN name (t0 -> x5). Returns the input if it is not an integer register.
    static std::string toXName(const std::string& reg);

    // Replace source operands using available copies. A replacement keeps the
    // style of the operand it replaces (x6 -> x5, t1 -> t0).
    std::string replaceSources(Instruction* instruction,const CopyMap& copies) const;

    void printChange(Instruction* oldInstruction,Instruction* newInstruction) const;
    // Process instructions within a basic block.
    void processBlock(BasicBlock* block,CopyMap& copies) const;

public:
    // Perform copy propagation over the EBBs.
    void run(const std::vector<ExtendedBasicBlock>& ebbs);
};

#endif