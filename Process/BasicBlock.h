#ifndef BASICBLOCK_H
#define BASICBLOCK_H

#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"

#include <vector>

class BasicBlock {
private:
    int id;

    Instruction* leader;

    std::vector<Label*> labels;
    std::vector<Instruction*> instructions;

    std::vector<BasicBlock*> successors;
    std::vector<BasicBlock*> predecessors;

public:
    BasicBlock(int id, Instruction* leader);

    int getId() const;

    Instruction* getLeader() const;

    const std::vector<Label*>& getLabels() const;
    std::vector<Instruction*> getInstructions() const;

    const std::vector<BasicBlock*>& getSuccessors() const;
    const std::vector<BasicBlock*>& getPredecessors() const;

    void addLabel(Label* label);
    void addInstruction(Instruction* instruction);

    void addSuccessor(BasicBlock* block);
    void addPredecessor(BasicBlock* block);

    void removeSuccessor(BasicBlock* block);
    void removePredecessor(BasicBlock* block);
};

#endif