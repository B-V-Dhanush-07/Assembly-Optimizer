#include "Dominance.h"

Dominance::Dominance(BasicBlock* block) {
    this->block = block;
    this->idom = nullptr;
}

void Dominance::addDominator(BasicBlock* dominator) {
    dominators.insert(dominator);
}

void Dominance::clearDominators() {
    dominators.clear();
}

void Dominance::setIdom(BasicBlock* idom) {
    this->idom = idom;
}

BasicBlock* Dominance::getBlock() const {
    return block;
}

const std::set<BasicBlock*>& Dominance::getDominators() const {
    return dominators;
}

BasicBlock* Dominance::getIdom() const {
    return idom;
}