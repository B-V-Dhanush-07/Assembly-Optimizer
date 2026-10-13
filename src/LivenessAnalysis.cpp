#include "LivenessAnalysis.h"
#include "DepthFirstSearch.h"

#include <queue>
#include <utility>

namespace {
// Registers that are live when the function returns: return values and
// callee-saved/special registers the caller still expects.
const char* const kExitLive[] = {
    "a0", "a1", "fa0", "fa1",
    "sp", "gp", "tp",
    "s0", "s1", "s2", "s3", "s4", "s5", "s6",
    "s7", "s8", "s9", "s10", "s11"
};
}

LivenessAnalysis::LivenessAnalysis(ControlFlowGraph& cfg)
    : cfg(cfg), blocks(cfg.getBlocks()) {}

// True if the call/tail at the end of `block` targets a label that is a block
// in this CFG, so the callee's own USE set already flows back via the edge.
bool LivenessAnalysis::callTargetResolved(BasicBlock* block, Instruction* instruction) const {
    const std::string& target = instruction->getJumpTarget();
    if (target.empty()) {
        return false;                          // indirect call: callee unknown
    }

    for (BasicBlock* successor : block->getSuccessors()) {
        if (successor == nullptr) {
            continue;
        }
        for (Label* label : successor->getLabels()) {
            if (label != nullptr && label->getName() == target) {
                return true;
            }
        }
    }
    return false;                              // external function (e.g. printf)
}

std::vector<std::string> LivenessAnalysis::effectiveSources(BasicBlock* block, Instruction* instruction) const {
    const bool callLike = instruction->getIsCall() || instruction->getMnemonic() == "tail";
    const bool resolved = callLike && callTargetResolved(block, instruction);
    return instruction->getNormalizedSources(!resolved);
}

void LivenessAnalysis::computeUseDef() {
    USE.clear();
    DEF.clear();
    IN.clear();
    OUT.clear();
    definedAnywhere.clear();

    for (BasicBlock* block : blocks) {
        if (block == nullptr) {
            continue;
        }

        RegisterSet& use = USE[block];
        RegisterSet& def = DEF[block];

        for (Instruction* instruction : block->getInstructions()) {
            if (instruction == nullptr) {
                continue;
            }

            // Sources are read by this instruction.
            for (const std::string& source : effectiveSources(block, instruction)) {   // changed
                if (!source.empty() && def.find(source) == def.end()) {
                    use.insert(source);
                }
            }

            // Destination is written by this instruction.
            const std::string destination = instruction->getNormalizedDestination();

            if (!destination.empty()) {
                def.insert(destination);
            }
        }

        definedAnywhere.insert(def.begin(), def.end());

        // Initialize the data-flow sets.
        IN[block];
        OUT[block];
    }
}

void LivenessAnalysis::solveDataFlow() {
    DepthFirstSearch dfs;
    dfs.runOverCFG(cfg);

    // Postorder is a useful initial traversal order for
    // backward data-flow analysis.
    const std::vector<BasicBlock*>& order = dfs.getPostorder();

    std::queue<BasicBlock*> worklist;
    std::unordered_set<BasicBlock*> inWorklist;

    // Initially process blocks in DFS postorder.
    for (BasicBlock* block : order) {
        if (block != nullptr && inWorklist.insert(block).second) {
            worklist.push(block);
        }
    }

    while (!worklist.empty()) {
        BasicBlock* block = worklist.front();
        worklist.pop();
        inWorklist.erase(block);

        // OUT[b] = union of IN[s] for every successor s.
        RegisterSet newOut;

        for (BasicBlock* successor : block->getSuccessors()) {
            if (successor == nullptr) {
                continue;
            }

            auto it = IN.find(successor);
            if (it != IN.end()) {
                newOut.insert(it->second.begin(), it->second.end());
            }
        }

        // Exit block (no successors): return-value and callee-saved registers
        // stay live, but only if the function writes them.
        if (block->getSuccessors().empty()) {
            for (const char* reg : kExitLive) {
                if (definedAnywhere.count(reg)) {
                    newOut.insert(reg);
                }
            }
        }

        // IN[b] = USE[b] union (OUT[b] - DEF[b]).
        RegisterSet newIn = USE[block];

        for (const std::string& reg : newOut) {
            if (DEF[block].find(reg) == DEF[block].end()) {
                newIn.insert(reg);
            }
        }

        const bool changed = (newIn != IN[block]) || (newOut != OUT[block]);

        IN[block] = std::move(newIn);
        OUT[block] = std::move(newOut);

        // Liveness flows backward: changes propagate to predecessors.
        if (changed) {
            for (BasicBlock* predecessor : block->getPredecessors()) {
                if (predecessor != nullptr && inWorklist.insert(predecessor).second) {
                    worklist.push(predecessor);
                }
            }
        }
    }
}

void LivenessAnalysis::run() {
    computeUseDef();
    solveDataFlow();
}

const LivenessAnalysis::RegisterSet& LivenessAnalysis::getUSE(BasicBlock* block) const {
    static const RegisterSet emptySet;

    auto it = USE.find(block);
    return (it != USE.end()) ? it->second : emptySet;
}

const LivenessAnalysis::RegisterSet& LivenessAnalysis::getDEF(BasicBlock* block) const {
    static const RegisterSet emptySet;

    auto it = DEF.find(block);
    return (it != DEF.end()) ? it->second : emptySet;
}

const LivenessAnalysis::RegisterSet& LivenessAnalysis::getIN(BasicBlock* block) const {
    static const RegisterSet emptySet;

    auto it = IN.find(block);
    return (it != IN.end()) ? it->second : emptySet;
}

const LivenessAnalysis::RegisterSet& LivenessAnalysis::getOUT(BasicBlock* block) const {
    static const RegisterSet emptySet;

    auto it = OUT.find(block);
    return (it != OUT.end()) ? it->second : emptySet;
}