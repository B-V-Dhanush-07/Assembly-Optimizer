#include "Elim_Unreach_Code.h"

#include <iostream>
#include <algorithm>

Elim_Unreach_Code::Elim_Unreach_Code(ControlFlowGraph& cfg) : cfg(cfg) {}

bool Elim_Unreach_Code::No_Path(BasicBlock* entry, BasicBlock* block) {
    DepthFirstSearch dfs;

    dfs.runReachability(cfg);
    const std::vector<BasicBlock*>& preorder = dfs.getPreorder();

    return std::find(preorder.begin(), preorder.end(), block) == preorder.end();
}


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
            std::cout << "  Line " << label->getLineNumber() << ": " << label->getRawLine() << "\n";
        }
    }


    // Instructions
    std::cout << "\nInstructions:\n";
    for (Instruction* instruction : block->getInstructions()) {
        if (instruction != nullptr) {
            std::cout << "  Line " << instruction->getLineNumber() << ": " << instruction->getRawLine() << "\n";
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
    std::vector<BasicBlock*> blocks = cfg.getBlocks();

    if (blocks.empty()) {
        return;
    }

    BasicBlock* entry = blocks[0];
    bool again;

    do {
        again = false;
        blocks = cfg.getBlocks();

        for (BasicBlock* block : blocks) {
            if (block == entry) {
                continue;
            }
            if (No_Path(entry, block)) {
                delete_block(block);
                again = true;
            }
        }

    } while (again);
}