#ifndef EXTENDEDBASICBLOCKBUILDER_H
#define EXTENDEDBASICBLOCKBUILDER_H

#include "BasicBlock.h"
#include "ControlFlowGraph.h"
#include "ExtendedBasicBlock.h"

#include <vector>
#include <set>

class ExtendedBasicBlockBuilder {
private:
    std::set<BasicBlock*> visited;
    std::set<BasicBlock*> leaders;
    std::vector<ExtendedBasicBlock> ebbs;

    void buildFrom(BasicBlock* block);

public:
    ExtendedBasicBlockBuilder();

    void build(ControlFlowGraph& cfg);

    const std::set<BasicBlock*>& getLeaders() const;

    const std::vector<ExtendedBasicBlock>& getEBBs() const;
};

#endif