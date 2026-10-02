#ifndef CONTROLFLOWGRAPH_H
#define CONTROLFLOWGRAPH_H

#include "BasicBlock.h"

#include <vector>

class ControlFlowGraph {
private:
    std::vector<BasicBlock*> blocks;

    BasicBlock* findBlockByLabel(const std::string& label) const;

public:
    ControlFlowGraph(const std::vector<BasicBlock*>& blocks);

    void build();

    std::vector<BasicBlock*> getBlocks() const;

    void removeBlock(BasicBlock* block);
};

#endif