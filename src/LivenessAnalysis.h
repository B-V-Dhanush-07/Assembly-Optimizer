#ifndef LIVENESSANALYSIS_H
#define LIVENESSANALYSIS_H

#include "BasicBlock.h"
#include "ControlFlowGraph.h"

#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>

class LivenessAnalysis {
private:
    using RegisterSet = std::unordered_set<std::string>;

    ControlFlowGraph& cfg;
    std::vector<BasicBlock*> blocks;

    std::unordered_map<BasicBlock*, RegisterSet> USE;
    std::unordered_map<BasicBlock*, RegisterSet> DEF;
    std::unordered_map<BasicBlock*, RegisterSet> IN;
    std::unordered_map<BasicBlock*, RegisterSet> OUT;

    // Union of DEF over all blocks: only registers written somewhere in the
    // function can ever be affected by what is live at the exit boundary.
    RegisterSet definedAnywhere;

    // Compute USE and DEF for every basic block.
    bool callTargetResolved(BasicBlock* block, Instruction* instruction) const;
    void computeUseDef();

    // Compute IN and OUT until a fixed point is reached.
    void solveDataFlow();

public:
    // Initialize the analysis using the complete CFG.
    explicit LivenessAnalysis(ControlFlowGraph& cfg);

    // Run the complete liveness analysis.
    void run();

    // register; only an unresolved (external/indirect) callee does.
    std::vector<std::string> effectiveSources(BasicBlock* block, Instruction* instruction) const;

    // Retrieve the computed register sets for a block.
    const RegisterSet& getUSE(BasicBlock* block) const;
    const RegisterSet& getDEF(BasicBlock* block) const;
    const RegisterSet& getIN(BasicBlock* block) const;
    const RegisterSet& getOUT(BasicBlock* block) const;
};

#endif