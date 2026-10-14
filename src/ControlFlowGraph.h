#ifndef CONTROLFLOWGRAPH_H
#define CONTROLFLOWGRAPH_H

#include "BasicBlock.h"

#include <vector>

class ControlFlowGraph {
private:
    std::vector<BasicBlock*> blocks;

    // Block where execution starts: "_start", else "main", else the first block.
    // It is NOT always blocks[0] (functions may come before main in the file).
    BasicBlock* entry;

    BasicBlock* findBlockByLabel(const std::string& label) const;
    void chooseEntry();

public:
    ControlFlowGraph(const std::vector<BasicBlock*>& blocks);

    void build();

    const std::vector<BasicBlock*>& getBlocks() const;
    BasicBlock* getEntry() const;

    void removeBlock(BasicBlock* block);

    // Insert a new block right before 'before' (program order). before == nullptr appends.
    void insertBlock(BasicBlock* block, BasicBlock* before);

    // Throw away every edge and build them again (call after blocks or jumps changed).
    void rebuild();
};

#endif