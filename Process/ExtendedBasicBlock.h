#ifndef EXTENDEDBASICBLOCK_H
#define EXTENDEDBASICBLOCK_H

#include "BasicBlock.h"
#include <set>

class ExtendedBasicBlock {
private:
    BasicBlock* leader;
    std::set<BasicBlock*> blocks;

public:
    ExtendedBasicBlock(BasicBlock* leader);

    void addBlock(BasicBlock* block);
    
    BasicBlock* getLeader() const;
    const std::set<BasicBlock*>& getBlocks() const;
};

#endif