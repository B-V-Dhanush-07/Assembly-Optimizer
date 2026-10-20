#ifndef BASICBLOCK_H
#define BASICBLOCK_H

#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"

#include <vector>
#include <set>

class BasicBlock;

// Orders blocks by id (not by pointer value) so sets of blocks iterate and print in the same order on every run.
struct BlockIdLess {
    bool operator()(const BasicBlock* a, const BasicBlock* b) const;
};

class BasicBlock {
private:
    int id;

    Instruction* leader;
    Instruction* sourceLeader;   // first instruction the block had when it was built (follows replacements, not moves)

    std::vector<Label*> labels;
    std::vector<Instruction*> instructions;

    std::vector<BasicBlock*> successors;
    std::vector<BasicBlock*> predecessors;

public:
    BasicBlock(int id, Instruction* leader);

    int getId() const;

    Instruction* getLeader() const;
    Instruction* getSourceLeader() const;
    void setLeader(Instruction* newLeader);

    const std::vector<Label*>& getLabels() const;
    const std::vector<Instruction*>& getInstructions() const;

    const std::vector<BasicBlock*>& getSuccessors() const;
    const std::vector<BasicBlock*>& getPredecessors() const;

    void addLabel(Label* label);
    void addInstruction(Instruction* instruction);
    void removeInstruction(Instruction* instruction);
    void changeInstruction(Instruction* oldInstruction,Instruction* newInstruction);

    // Replaces the whole instruction list (same instructions, new order, or with some
    // added/removed) and keeps the leader pointing at the new first instruction.
    void setInstructions(const std::vector<Instruction*>& newInstructions);

    void addSuccessor(BasicBlock* block);
    void addPredecessor(BasicBlock* block);

    void removeSuccessor(BasicBlock* block);
    void removePredecessor(BasicBlock* block);

    void clearEdges();
};


using BlockSet = std::set<BasicBlock*, BlockIdLess>;

#endif