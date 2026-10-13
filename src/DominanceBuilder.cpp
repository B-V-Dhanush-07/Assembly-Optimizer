#include "DominanceBuilder.h"

#include <set>
#include <algorithm>


DominanceBuilder::DominanceBuilder(ControlFlowGraph& cfg) : cfg(cfg) {
    blocks = cfg.getBlocks();
}

DominanceBuilder::~DominanceBuilder() {
    for (Dominance* dominance : dominances) {
        delete dominance;
    }
}

void DominanceBuilder::performDFS() {
    // Dominance is only defined for blocks reachable from the entry,
    // and the reachability DFS visits exactly those blocks.
    DepthFirstSearch reachability;
    reachability.runReachability(cfg);

    reversePostorder = reachability.getReversePostorder();
}

void DominanceBuilder::initializeDominance() {
    for (BasicBlock* block : blocks) {
        dominances.push_back(new Dominance(block));
    }
}


Dominance* DominanceBuilder::findDominance(BasicBlock* block) {
    for (Dominance* dominance : dominances) {
        if (dominance->getBlock() == block) {
            return dominance;
        }
    }
    return nullptr;
}


void DominanceBuilder::computeDominance() {
    if (reversePostorder.empty()) {
        return;
    }

    BasicBlock* entry = cfg.getEntry();

    std::set<BasicBlock*> reachable(reversePostorder.begin(),reversePostorder.end());

    for (BasicBlock* block : reversePostorder) {

        Dominance* dominance = findDominance(block);
        for (BasicBlock* reachableBlock : reachable) {
            dominance->addDominator(reachableBlock);
        }
    }

    Dominance* entryDominance = findDominance(entry);

    entryDominance->clearDominators();
    entryDominance->addDominator(entry);

    bool changed = true;
    while (changed) {
        changed = false;
        for (BasicBlock* block : reversePostorder) {
            if (block == entry) {
                continue;
            }
            // Ignore predecessors that the entry cannot reach: they have no dominators.
            std::vector<BasicBlock*> predecessors;
            for (BasicBlock* predecessor : block->getPredecessors()) {
                if (reachable.count(predecessor)) {
                    predecessors.push_back(predecessor);
                }
            }

            if (predecessors.empty()) {
                continue;
            }

            Dominance* firstPredDominance = findDominance(predecessors[0]);

            if (firstPredDominance == nullptr) {
                continue;
            }

            //For intialization (Because of intersection)
            BlockSet newDominators = firstPredDominance->getDominators();

            // Intersect with DOM of every other predecessor.
            for (size_t i = 1; i < predecessors.size(); i++) {
                Dominance* predDominance = findDominance(predecessors[i]);
                if (predDominance == nullptr) {
                    continue;
                }

                BlockSet intersection;
                const BlockSet& predDom = predDominance->getDominators();

                for (BasicBlock* candidate : newDominators) {
                    if (predDom.find(candidate) != predDom.end()) {
                        intersection.insert(candidate);
                    }
                }

                newDominators = intersection;
            }

            newDominators.insert(block);

            Dominance* currentDominance = findDominance(block);

            if (currentDominance->getDominators() != newDominators) {
                currentDominance->clearDominators();
                for (BasicBlock* dominator : newDominators) {
                    currentDominance->addDominator(dominator);
                }
                changed = true;
            }
        }
    }
}


void DominanceBuilder::computeImmediateDominators() {
    if (reversePostorder.empty()) {
        return;
    }

    BasicBlock* entry = cfg.getEntry();

    for (BasicBlock* n : reversePostorder) {
        Dominance* dominance = findDominance(n);

        if (n == entry) {
            dominance->setIdom(nullptr);
            continue;
        }

        // Tmp(n) := Domin(n) - {n}
        std::set<BasicBlock*> tmp;
        for (BasicBlock* d : dominance->getDominators()) {
            if (d != n) {
                tmp.insert(d);
            }
        }

        // Snapshot, so we are not iterating over the set we are erasing from.
        const std::set<BasicBlock*> strictDominators = tmp;

        for (BasicBlock* s : strictDominators) {
            Dominance* sDominance = findDominance(s);
            if (sDominance == nullptr) {
                continue;
            }

            for (BasicBlock* t : strictDominators) {
                if (t == s) {
                    continue;
                }

                // if t in Tmp(s) then Tmp(n) -= {t}
                // t dominates s, and s dominates n, so t is not the immediate one.
                if (sDominance->getDominators().count(t)) {
                    tmp.erase(t);
                }
            }
        }

        // Idom(n) := the single element left in Tmp(n)
        dominance->setIdom(tmp.empty() ? nullptr : *tmp.begin());
    }
}


void DominanceBuilder::build(){
    performDFS();
    initializeDominance();
    computeDominance();
    computeImmediateDominators();
}


const std::vector<Dominance*>& DominanceBuilder::getDominances() const{
    return dominances;
}