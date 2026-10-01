#include "ExtendedBasicBlock.h"

ExtendedBasicBlock::ExtendedBasicBlock(BasicBlock* leader) : leader(leader) {
    if (leader != nullptr) {
        blocks.insert(leader);
    }
}

void ExtendedBasicBlock::addBlock(BasicBlock* block) {
    if (block != nullptr) {
        blocks.insert(block);
    }
}

BasicBlock* ExtendedBasicBlock::getLeader() const {
    return leader;
}

const std::set<BasicBlock*>& ExtendedBasicBlock::getBlocks() const {
    return blocks;
}