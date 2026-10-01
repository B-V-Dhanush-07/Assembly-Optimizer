#include "ExtendedBasicBlockBuilder.h"

ExtendedBasicBlockBuilder::ExtendedBasicBlockBuilder() {}

void ExtendedBasicBlockBuilder::buildFrom(BasicBlock* root) {
    if (root == nullptr || visited.count(root)) {
        return;
    }

    visited.insert(root);
    ExtendedBasicBlock ebb(root);

    std::vector<BasicBlock*> worklist;
    worklist.push_back(root);

    while (!worklist.empty()) {
        BasicBlock* current = worklist.back();
        worklist.pop_back();

        for (BasicBlock* successor : current->getSuccessors()) {
            if (successor == nullptr)     continue;
            if (leaders.count(successor)) continue;   
            if (visited.count(successor)) continue;

            ebb.addBlock(successor);
            visited.insert(successor);
            worklist.push_back(successor);           
        }
    }

    ebbs.push_back(ebb);
}
void ExtendedBasicBlockBuilder::build(ControlFlowGraph& cfg) {

    visited.clear();
    leaders.clear();
    ebbs.clear();

    const std::vector<BasicBlock*>& blocks = cfg.getBlocks();

    if (blocks.empty()){
        return;
    }

    BasicBlock* entry = blocks[0];

    leaders.insert(entry);
    for (BasicBlock* b : blocks) {
        if (b->getPredecessors().size() != 1) {
            leaders.insert(b);
        }
    }

    buildFrom(entry);
    
    for (BasicBlock* b : blocks) {
        if (leaders.count(b)) {
            buildFrom(b);
        }
    }

    for (BasicBlock* b : blocks) {
        if (!visited.count(b)) {
            leaders.insert(b);
            buildFrom(b);
        }
    }
}

const std::set<BasicBlock*>& ExtendedBasicBlockBuilder::getLeaders() const {
    return leaders;
}

const std::vector<ExtendedBasicBlock>& ExtendedBasicBlockBuilder::getEBBs() const {
    return ebbs;
}