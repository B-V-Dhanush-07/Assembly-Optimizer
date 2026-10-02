#ifndef DOMINANCE_H
#define DOMINANCE_H

#include "BasicBlock.h"
#include <set>

class Dominance {
private:
    BasicBlock* block;
    std::set<BasicBlock*> dominators;
    BasicBlock* idom;

public:
    Dominance(BasicBlock* block);

    void addDominator(BasicBlock* dominator);
    void clearDominators();
    void setIdom(BasicBlock* idom);

    BasicBlock* getBlock() const;
    const std::set<BasicBlock*>& getDominators() const;
    BasicBlock* getIdom() const;
};

#endif