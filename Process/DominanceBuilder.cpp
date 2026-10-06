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
    DepthFirstSearch dfs;
    dfs.runOverCFG(cfg);

    // Dominance is only defined for blocks reachable from the entry.
    DepthFirstSearch reachability;
    reachability.runReachability(cfg);

    const std::vector<BasicBlock*>& visitedFromEntry = reachability.getPreorder();
    std::set<BasicBlock*> reachable(visitedFromEntry.begin(), visitedFromEntry.end());

    reversePostorder.clear();
    for (BasicBlock* block : dfs.getReversePostorder()) {
        if (reachable.count(block)) {
            reversePostorder.push_back(block);
        }
    }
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

    BasicBlock* entry = blocks[0];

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
            std::set<BasicBlock*> newDominators = firstPredDominance->getDominators();

            // Intersect with DOM of every other predecessor.
            for (size_t i = 1; i < predecessors.size(); i++) {
                Dominance* predDominance = findDominance(predecessors[i]);
                if (predDominance == nullptr) {
                    continue;
                }

                std::set<BasicBlock*> intersection;
                const std::set<BasicBlock*>& predDom = predDominance->getDominators();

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


void DominanceBuilder::computeImmediateDominators(){
    if (reversePostorder.empty()) {
        return;
    }

    BasicBlock* entry = blocks[0];

    // Tmp(n) = Domin(n) - {n}
    std::map<BasicBlock*, std::set<BasicBlock*>> Tmp;

    for (BasicBlock* n : reversePostorder) {
        Dominance* dominance = findDominance(n);
        Tmp[n] = dominance->getDominators();

        Tmp[n].erase(n);
    }


    // for each n in N - {r}
    for (BasicBlock* n : reversePostorder) {
        if (n == entry) {
            continue;
        }
        // for each s in Tmp(n)
        for (BasicBlock* s : Tmp[n]) {
            // for each t in Tmp(n) - {s}
            std::set<BasicBlock*> candidates = Tmp[n];
            candidates.erase(s);

            for (BasicBlock* t : candidates) {
                // if t ∈ Tmp(s)
                if (Tmp[s].find(t) != Tmp[s].end()) {
                    // Tmp(n) -= {t}
                    Tmp[n].erase(t);
                }
            }
        }
    }


    // Idom(n) = the only element of Tmp(n)
    for (BasicBlock* n : reversePostorder) {
        if (n == entry) {
            findDominance(n)->setIdom(nullptr);
            continue;
        }
        if (Tmp[n].size() == 1) {
            BasicBlock* idom = *Tmp[n].begin();
            findDominance(n)->setIdom(idom);
        }
        else {
            findDominance(n)->setIdom(nullptr);
        }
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