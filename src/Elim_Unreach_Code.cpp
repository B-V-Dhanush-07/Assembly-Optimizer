#include "Elim_Unreach_Code.h"

#include <iostream>
#include <algorithm>
#include <set>

Elim_Unreach_Code::Elim_Unreach_Code(ControlFlowGraph& cfg) : cfg(cfg) {}

void Elim_Unreach_Code::printBlockInfo(BasicBlock* block) {
    if (block == nullptr) {
        return;
    }

    std::cout << "\n========== Unreachable Block ==========\n";

    // Block ID
    std::cout << "Block ID: " << block->getId() << "\n";

    // Labels
    std::cout << "\nLabels:\n";
    for (Label* label : block->getLabels()) {
        if (label != nullptr) {
            label->printLineInfo();
        }
    }

    // Instructions
    std::cout << "\nInstructions:\n";
    for (Instruction* instruction : block->getInstructions()) {
        if (instruction != nullptr) {
            instruction->printLineInfo();
        }
    }

    // Predecessors
    std::cout << "\nPredecessors:\n";
    for (BasicBlock* predecessor : block->getPredecessors()) {
        if (predecessor != nullptr) {
            std::cout << "  Block " << predecessor->getId() << "\n";
        }
    }

    // Successors
    std::cout << "\nSuccessors:\n";
    for (BasicBlock* successor : block->getSuccessors()) {
        if (successor != nullptr) {
            std::cout << "  Block " << successor->getId() << "\n";
        }
    }

    std::cout << "\n=======================================\n";
}

void Elim_Unreach_Code::delete_block(BasicBlock* block) {

    if (block == nullptr) {
        return;
    }

    printBlockInfo(block);
    cfg.removeBlock(block);
}

void Elim_Unreach_Code::run() {
    // Deliberate copy: delete_block() -> cfg.removeBlock() erases from the CFG's own
    // vector, which would invalidate a reference while we are looping over it.
    std::vector<BasicBlock*> blocks = cfg.getBlocks();

    if (blocks.empty()) {
        return;
    }

    // Removing a block that the entry cannot reach never changes what the entry
    // can reach, so one reachability pass is enough.
    DepthFirstSearch dfs;
    dfs.runReachability(cfg);

    const std::vector<BasicBlock*>& visited = dfs.getPreorder();
    std::set<BasicBlock*> reachable(visited.begin(), visited.end());

    for (BasicBlock* block : blocks) {
        if (reachable.count(block) == 0) {
            delete_block(block);
        }
    }
}