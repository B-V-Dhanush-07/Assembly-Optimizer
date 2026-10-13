#include "Natural_Loopdetection.h"

#include <algorithm>

Natural_Loopdetection::Natural_Loopdetection(ControlFlowGraph& cfg,const std::vector<Dominance*>& dominances)
    : cfg(cfg), dominances(dominances) {}

Dominance* Natural_Loopdetection::findDominance(BasicBlock* block) const {
    for (Dominance* dominance : dominances) {
        if (dominance->getBlock() == block) {
            return dominance;
        }
    }

    return nullptr;
}

NaturalLoop* Natural_Loopdetection::findLoop(BasicBlock* header) {
    for (NaturalLoop& loop : loops) {
        if (loop.header == header) {
            return &loop;
        }
    }

    return nullptr;
}

// Phase 1: Find every edge n -> h where h dominates n.
void Natural_Loopdetection::findBackEdges() {
    backEdges.clear();

    for (BasicBlock* source : cfg.getBlocks()) {
        Dominance* sourceDominance = findDominance(source);

        // Unreachable blocks have no computed dominator information.
        if (sourceDominance == nullptr || sourceDominance->getDominators().empty()) {
            continue;
        }

        for (BasicBlock* successor : source->getSuccessors()) {
            const BlockSet& dominators = sourceDominance->getDominators();

            // successor dominates source => back edge.
            if (dominators.find(successor) != dominators.end()) {
                backEdges.push_back({source, successor});
            }
        }
    }
}

// Phase 2: Construct a natural loop for each back edge. Loops sharing a header are merged into one NaturalLoop.
void Natural_Loopdetection::constructNaturalLoops() {
    loops.clear();

    for (const BackEdge& edge : backEdges) {
        BasicBlock* source = edge.source;
        BasicBlock* header = edge.header;

        NaturalLoop* loop = findLoop(header);

        if (loop == nullptr) {
            loops.push_back({header, {}, {}});
            loop = &loops.back();
        }

        loop->backEdges.push_back(edge);

        // Every natural loop contains its header and back-edge source.
        loop->blocks.insert(header);
        loop->blocks.insert(source);

        // A self-loop consists only of its header.
        if (source == header) {
            continue;
        }

        // Walk backwards from the source through predecessors. Stop expanding when we reach the header.
        std::vector<BasicBlock*> worklist;
        worklist.push_back(source);

        while (!worklist.empty()) {
            BasicBlock* current = worklist.back();
            worklist.pop_back();

            if (current == header) {
                continue;
            }

            for (BasicBlock* predecessor : current->getPredecessors()) {
                // The header is already included.
                if (predecessor == header) {
                    continue;
                }
                // Insert returns true only for a newly discovered block.
                if (loop->blocks.insert(predecessor).second) {
                    worklist.push_back(predecessor);
                }
            }
        }
    }
}

void Natural_Loopdetection::detect() {
    backEdges.clear();
    loops.clear();

    findBackEdges();
    constructNaturalLoops();
}

const std::vector<BackEdge>& Natural_Loopdetection::getBackEdges() const {
    return backEdges;
}

const std::vector<NaturalLoop>& Natural_Loopdetection::getLoops() const {
    return loops;
}
