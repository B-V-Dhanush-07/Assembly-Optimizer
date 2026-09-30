#include <iostream>
#include <vector>

#include "Parser.h"
#include "BasicBlockBuilder.h"
#include "ControlFlowGraph.h"
#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"

using namespace std;

int main() {

    std::string filePath =
        "/home/dhanush/Documents/IITH/Semester_3/Computer_Architecture/Assignments/cs25btech11008.s";

    // 1. Parse assembly file
    Parser parser(filePath);
    parser.parse();

    std::cout << "Total lines: "
          << parser.getLines().size() << '\n';

for (AssemblyLine* line : parser.getLines()) {

    Instruction* instruction =
        dynamic_cast<Instruction*>(line);

    if (instruction != nullptr) {
        std::cout << "Instruction: "
                  << instruction->getMnemonic()
                  << '\n';
    }
}

    // 2. Build basic blocks
    BasicBlockBuilder builder(parser.getLines());
    builder.build();

    cout << "leaders "<< '\n';
   for (auto leader : builder.getLeaders()) {
    std::cout << "LEADER FOUND: "
              << leader->getMnemonic()
              << "\n";
}
    cout << '\n';
    std::vector<BasicBlock*> blocks = builder.getBlocks();

    // 3. Build CFG
    ControlFlowGraph cfg(blocks);
    cfg.build();

    // 4. Print basic blocks and CFG
    for (BasicBlock* block : cfg.getBlocks()) {

        std::cout << "========================\n";
        std::cout << "Basic Block: "
                  << block->getId() << "\n";

        // Labels
        std::cout << "Labels:\n";

        for (Label* label : block->getLabels()) {
            std::cout << "  " << label->getName() << "\n";
        }

        // Instructions
        std::cout << "Instructions:\n";

        for (Instruction* instruction : block->getInstructions()) {
            std::cout << "  "
                      << instruction->getMnemonic();

            std::vector<std::string> operands =
                instruction->getOperands();

            if (!operands.empty()) {
                std::cout << " ";

                for (size_t i = 0; i < operands.size(); i++) {
                    std::cout << operands[i];

                    if (i + 1 < operands.size()) {
                        std::cout << ", ";
                    }
                }
            }

            std::cout << "\n";
        }

        // Successors
        std::cout << "Successors: ";

        for (BasicBlock* successor : block->getSuccessors()) {
            std::cout << successor->getId() << " ";
        }

        std::cout << "\n";

        // Predecessors
        std::cout << "Predecessors: ";

        for (BasicBlock* predecessor : block->getPredecessors()) {
            std::cout << predecessor->getId() << " ";
        }

        std::cout << "\n";
    }

    std::cout << "========================\n";

    return 0;
}