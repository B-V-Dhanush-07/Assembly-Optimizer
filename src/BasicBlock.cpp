#include "BasicBlock.h"
#include <algorithm>

BasicBlock::BasicBlock(int id, Instruction* leader) {
    this->id = id;
    this->leader = leader;
    this->sourceLeader = leader;
}

int BasicBlock::getId() const {
    return id;
}

Instruction* BasicBlock::getLeader() const {
    return leader;
}

Instruction* BasicBlock::getSourceLeader() const {
    return sourceLeader;
}

void BasicBlock::setLeader(Instruction* newLeader) {
    leader = newLeader;
}

const std::vector<Label*>& BasicBlock::getLabels() const {
    return labels;
}

const std::vector<Instruction*>& BasicBlock::getInstructions() const {
    return instructions;
}

const std::vector<BasicBlock*>& BasicBlock::getSuccessors() const {
    return successors;
}

const std::vector<BasicBlock*>& BasicBlock::getPredecessors() const {
    return predecessors;
}

void BasicBlock::addLabel(Label* label) {
    labels.push_back(label);
}

void BasicBlock::addInstruction(Instruction* instruction) {
    instructions.push_back(instruction);
}

void BasicBlock::removeInstruction(Instruction* instruction) {
    auto it = std::find(instructions.begin(),instructions.end(),instruction);

    if (it != instructions.end()) {
        instructions.erase(it);
    }
}

void BasicBlock::changeInstruction(Instruction* oldInstruction,Instruction* newInstruction) {
    
    if (oldInstruction == nullptr || newInstruction == nullptr) {
        return;
    }

    for (Instruction*& instruction : instructions) {
        if (instruction == oldInstruction) {
            instruction = newInstruction;

            // Keep the block's leader pointer consistent.
            if (leader == oldInstruction) {
                leader = newInstruction;
            }
            if (sourceLeader == oldInstruction) {
                sourceLeader = newInstruction;
            }

            return;
        }
    }
}

void BasicBlock::setInstructions(const std::vector<Instruction*>& newInstructions) {
    instructions = newInstructions;

    if (!instructions.empty()) {
        leader = instructions.front();
    }
}

void BasicBlock::addSuccessor(BasicBlock* block) {
    successors.push_back(block);
}

void BasicBlock::addPredecessor(BasicBlock* block) {
    predecessors.push_back(block);
}

void BasicBlock::removeSuccessor(BasicBlock* block) {
    if (block == nullptr) {
        return;
    }

    auto it = std::find(successors.begin(), successors.end(), block);
    if (it != successors.end()) {
        successors.erase(it);
    }
}

void BasicBlock::removePredecessor(BasicBlock* block) {
    if (block == nullptr) {
        return;
    }

    auto it = std::find(predecessors.begin(), predecessors.end(), block);
    if (it != predecessors.end()) {
        predecessors.erase(it);
    }
}

void BasicBlock::clearEdges() {
    successors.clear();
    predecessors.clear();
}

bool BlockIdLess::operator()(const BasicBlock* a, const BasicBlock* b) const {
    return a->getId() < b->getId();
}