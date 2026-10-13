#ifndef ELIM_DEAD_CODE_H
#define ELIM_DEAD_CODE_H

#include "ControlFlowGraph.h"
#include "LivenessAnalysis.h"

class DeadCodeElimination {
private:
    ControlFlowGraph& cfg;
    LivenessAnalysis& liveness;

    bool isSideEffectFree(Instruction* instruction) const;

    void printLineCodeInfo(Instruction* instruction) const;
    // Performs dead-code elimination on one basic block.
    bool eliminateDeadCode(BasicBlock* block);

public:

    DeadCodeElimination(ControlFlowGraph& cfg,LivenessAnalysis& liveness);

    void run();
};

#endif
