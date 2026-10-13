
#ifndef NATURALLOOPDETECTION_H
#define NATURALLOOPDETECTION_H

#include "BasicBlock.h"
#include "ControlFlowGraph.h"
#include "Dominance.h"

#include <vector>

struct BackEdge {
    BasicBlock* source;
    BasicBlock* header;
};

struct NaturalLoop {
    BasicBlock* header;
    BlockSet blocks;
    std::vector<BackEdge> backEdges;
};

class Natural_Loopdetection {
private:
    ControlFlowGraph& cfg;
    const std::vector<Dominance*>& dominances;

    std::vector<BackEdge> backEdges;
    std::vector<NaturalLoop> loops;

    Dominance* findDominance(BasicBlock* block) const;
    NaturalLoop* findLoop(BasicBlock* header);

    void findBackEdges();
    void constructNaturalLoops();

public:
    Natural_Loopdetection(ControlFlowGraph& cfg,const std::vector<Dominance*>& dominances);

    void detect();

    const std::vector<BackEdge>& getBackEdges() const;
    const std::vector<NaturalLoop>& getLoops() const;
};

#endif
