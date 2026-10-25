#include <algorithm>
#include <exception>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/BasicBlock.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

static void printBlockList(const std::vector<BasicBlock*>& list) {
    if (list.empty()) {
        std::cout << "-";
        return;
    }

    for (const BasicBlock* block : list) {
        if (block != nullptr) {
            std::cout << 'B' << block->getId() << ' ';
        }
    }
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_CFG/Assembly_CFG.s";
    const std::string filePath = (argc > 1) ? argv[1] : defaultPath;

    try {
        std::cout << "Input assembly: " << filePath << '\n';

        // 1. Parse assembly.
        Parser parser;
        parser.parse(filePath);

        // 2. Build basic blocks.
        BasicBlockBuilder builder(parser.getLines());
        builder.build();

        // 3. Build the control-flow graph (adds predecessor/successor edges).
        ControlFlowGraph cfg(builder.getBlocks());
        cfg.build();

        const std::vector<BasicBlock*>& blocks = cfg.getBlocks();

        std::cout << "\n========== CFG TEST ==========\n";
        std::cout << "Basic blocks: " << blocks.size() << '\n';

        if (cfg.getEntry() != nullptr) {
            std::cout << "Entry block:  B" << cfg.getEntry()->getId() << '\n';
        }

        int edgeCount = 0;

        for (const BasicBlock* block : blocks) {
            if (block == nullptr) {
                std::cerr << "Error: encountered a null basic block.\n";
                return 1;
            }

            std::cout << "\n------------------------------\n";
            std::cout << "Block B" << block->getId() << '\n';

            std::cout << "Labels: ";
            if (block->getLabels().empty()) {
                std::cout << "-";
            }
            for (Label* label : block->getLabels()) {
                std::cout << label->getName() << ' ';
            }
            std::cout << '\n';

            std::cout << "Instructions:\n";
            for (Instruction* instruction : block->getInstructions()) {
                if (instruction != nullptr) {
                    instruction->printLineInfo();
                }
            }

            std::cout << "Predecessors: ";
            printBlockList(block->getPredecessors());

            std::cout << "\nSuccessors:   ";
            printBlockList(block->getSuccessors());
            std::cout << '\n';

            edgeCount += static_cast<int>(block->getSuccessors().size());

            // Consistency check: every edge must be recorded on both ends.
            for (BasicBlock* successor : block->getSuccessors()) {
                const auto& preds = successor->getPredecessors();
                if (std::find(preds.begin(), preds.end(), block) == preds.end()) {
                    std::cerr << "Error: edge B" << block->getId() << " -> B" << successor->getId() << " missing from predecessor list.\n";
                    return 1;
                }
            }
        }

        // 4. Reachability from the entry block.
        std::set<const BasicBlock*> reachable;
        std::vector<const BasicBlock*> worklist;

        if (cfg.getEntry() != nullptr) {
            reachable.insert(cfg.getEntry());
            worklist.push_back(cfg.getEntry());
        }

        while (!worklist.empty()) {
            const BasicBlock* current = worklist.back();
            worklist.pop_back();

            for (const BasicBlock* successor : current->getSuccessors()) {
                if (reachable.insert(successor).second) {
                    worklist.push_back(successor);
                }
            }
        }

        std::cout << "\n------------------------------\n";
        std::cout << "Total edges: " << edgeCount << '\n';
        std::cout << "Unreachable blocks: ";

        bool any = false;
        for (const BasicBlock* block : blocks) {
            if (reachable.count(block) == 0) {
                std::cout << 'B' << block->getId() << ' ';
                any = true;
            }
        }
        if (!any) {
            std::cout << "-";
        }

        std::cout << "\n\n====== CFG TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "CFG test failed: " << e.what() << '\n';
        return 1;
    }

    return 0;
}