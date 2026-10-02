#ifndef DOMINANCEBUILDER_H
#define DOMINANCEBUILDER_H

#include "BasicBlock.h"
#include "ControlFlowGraph.h"
#include "Dominance.h"
#include "DepthFirstSearch.h"

#include <vector>

class DominanceBuilder {
private:
    ControlFlowGraph& cfg;

    std::vector<BasicBlock*> blocks;
    std::vector<Dominance*> dominances;

    std::vector<BasicBlock*> reversePostorder;

    void performDFS();
    void initializeDominance();
    void computeDominance();
    void computeImmediateDominators();

    Dominance* findDominance(BasicBlock* block);

public:
    DominanceBuilder(ControlFlowGraph& cfg);

    ~DominanceBuilder();

    void build();

    const std::vector<Dominance*>& getDominances() const;
};

#endif