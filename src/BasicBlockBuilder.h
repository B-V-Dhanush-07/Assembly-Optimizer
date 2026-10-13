#ifndef BASICBLOCKBUILDER_H
#define BASICBLOCKBUILDER_H

#include "AssemblyLine.h"
#include "BasicBlock.h"

#include <vector>
#include <unordered_set>

class BasicBlockBuilder {
private:
    std::vector<AssemblyLine*> lines;
    std::vector<BasicBlock*> blocks;

    std::unordered_set<Instruction*> leaders;

    void setLabelNextInstructions();
    void findLeaders();
    void buildBlocks();

public:
    BasicBlockBuilder(const std::vector<AssemblyLine*>& lines);

    ~BasicBlockBuilder();

    void build();

    const std::vector<BasicBlock*>& getBlocks() const;
    const std::unordered_set<Instruction*>& getLeaders() const;
};

#endif