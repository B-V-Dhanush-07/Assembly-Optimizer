#ifndef DOMINANCE_H
#define DOMINANCE_H

#include "BasicBlock.h"
#include <set>

class Dominance {
private:
    BasicBlock* block;
    BlockSet dominators;
    BasicBlock* idom;

public:
    Dominance(BasicBlock* block);

    void addDominator(BasicBlock* dominator);
    void clearDominators();
    void setIdom(BasicBlock* idom);

    BasicBlock* getBlock() const;
    const BlockSet& getDominators() const;
    BasicBlock* getIdom() const;
};

#endif