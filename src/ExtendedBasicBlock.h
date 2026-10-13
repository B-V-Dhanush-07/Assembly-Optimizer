#ifndef EXTENDEDBASICBLOCK_H
#define EXTENDEDBASICBLOCK_H

#include "BasicBlock.h"
#include <set>

class ExtendedBasicBlock {
private:
    BasicBlock* leader;
    BlockSet blocks;

public:
    ExtendedBasicBlock(BasicBlock* leader);

    void addBlock(BasicBlock* block);
    
    BasicBlock* getLeader() const;
    const BlockSet& getBlocks() const;
};

#endif