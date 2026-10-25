#include <algorithm>
#include <exception>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/BasicBlock.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/ExtendedBasicBlock.h"
#include "../../src/ExtendedBasicBlockBuilder.h"
#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

static std::string blockName(const BasicBlock* block) {
    std::string name = "B" + std::to_string(block->getId());

    if (!block->getLabels().empty()) {
        name += " (" + block->getLabels().front()->getName() + ")";
    }

    return name;
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_EBB/Assembly_EBB.s";
    const std::string filePath = (argc > 1) ? argv[1] : defaultPath;

    try {
        std::cout << "Input assembly: " << filePath << '\n';

        // 1. Parse assembly.
        Parser parser;
        parser.parse(filePath);

        // 2. Build basic blocks.
        BasicBlockBuilder blockBuilder(parser.getLines());
        blockBuilder.build();

        // 3. Build the CFG (EBBs need predecessor information).
        ControlFlowGraph cfg(blockBuilder.getBlocks());
        cfg.build();

        const std::vector<BasicBlock*>& blocks = cfg.getBlocks();

        // 4. Build the extended basic blocks.
        ExtendedBasicBlockBuilder ebbBuilder;
        ebbBuilder.build(cfg);

        const std::vector<ExtendedBasicBlock>& ebbs = ebbBuilder.getEBBs();
        const BlockSet& leaders = ebbBuilder.getLeaders();

        std::cout << "\n========== EBB TEST ==========\n";
        std::cout << "Basic blocks: " << blocks.size() << '\n';
        std::cout << "Leaders:      ";
        for (const BasicBlock* leader : leaders) {
            std::cout << 'B' << leader->getId() << ' ';
        }
        std::cout << "\nEBBs:         " << ebbs.size() << '\n';

        // block -> how many EBBs contain it (must be exactly 1 for every block)
        std::map<const BasicBlock*, int> membership;

        int ebbNumber = 0;

        for (const ExtendedBasicBlock& ebb : ebbs) {
            const BasicBlock* leader = ebb.getLeader();

            std::cout << "\n------------------------------\n";
            std::cout << "EBB " << ebbNumber++ << "  leader = " << blockName(leader) << '\n';

            // getBlocks() holds every block of the EBB, INCLUDING the leader.
            std::cout << "Blocks:\n";
            for (const BasicBlock* member : ebb.getBlocks()) {
                membership[member]++;

                if (member == leader) {
                    std::cout << "  " << blockName(member) << "  [leader]\n";
                } else {
                    std::cout << "  " << blockName(member) << "  (pred: B" << member->getPredecessors().front()->getId() << ")\n";
                }
            }

            std::cout << "Instructions:\n";
            for (const BasicBlock* member : ebb.getBlocks()) {
                for (Instruction* instruction : member->getInstructions()) {
                    if (instruction != nullptr) {
                        instruction->printLineInfo();
                    }
                }
            }

            // Rule 1: every EBB leader is the entry block or has != 1 predecessors.
            if (leader != cfg.getEntry() && leader->getPredecessors().size() == 1) {
                std::cerr << "Error: " << blockName(leader)
                          << " is an EBB leader but has exactly one predecessor.\n";
                return 1;
            }

            // Rule 2: every non-leader block has exactly one predecessor,
            //         and that predecessor is in the same EBB.
            for (const BasicBlock* member : ebb.getBlocks()) {
                if (member == leader) {
                    continue;
                }

                if (member->getPredecessors().size() != 1) {
                    std::cerr << "Error: " << blockName(member)
                              << " is an EBB member but does not have exactly one predecessor.\n";
                    return 1;
                }

                const BasicBlock* pred = member->getPredecessors().front();
                const bool predInside =
                    ebb.getBlocks().count(const_cast<BasicBlock*>(pred)) != 0;

                if (!predInside) {
                    std::cerr << "Error: " << blockName(member)
                              << " has its predecessor outside its EBB.\n";
                    return 1;
                }
            }
        }

        // Rule 3: the EBBs partition the program (every block in exactly one EBB).
        for (const BasicBlock* block : blocks) {
            const int count = membership.count(block) ? membership[block] : 0;

            if (count != 1) {
                std::cerr << "Error: " << blockName(block)
                          << " appears in " << count << " EBBs (expected 1).\n";
                return 1;
            }
        }

        std::cout << "\nPartition check: every block is in exactly one EBB.\n";
        std::cout << "\n====== EBB TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "EBB test failed: " << e.what() << '\n';
        return 1;
    }

    return 0;
}