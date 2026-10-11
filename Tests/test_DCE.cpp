#include <iostream>
#include <string>
#include <vector>

#include "../Process/Parser.h"
#include "../Process/BasicBlockBuilder.h"
#include "../Process/BasicBlock.h"
#include "../Process/ControlFlowGraph.h"
#include "../Process/LivenessAnalysis.h"
#include "../Process/Elim_Dead_Code.h"

using namespace std;

// Print a set of registers.
void printRegisterSet(
    const string& name,
    const unordered_set<string>& registers
) {
    cout << name << " = { ";

    for (const string& reg : registers) {
        cout << reg << " ";
    }

    cout << "}\n";
}

// Print destination and sources for every instruction.
void printInstructionInfo(BasicBlock* block) {
    cout << "\n  Instruction Information:\n";

    for (Instruction* instruction : block->getInstructions()) {
        if (instruction == nullptr) {
            continue;
        }

        cout << "    Instruction: "
             << instruction->getRawLine() << '\n';

        cout << "      Destination: ";

        string destination = instruction->getDestination();

        if (destination.empty()) {
            cout << "(none)";
        } else {
            cout << destination;
        }

        cout << '\n';

        cout << "      Sources: { ";

        vector<string> sources = instruction->getSources();

        for (const string& source : sources) {
            cout << source << " ";
        }

        cout << "}\n";
    }
}

// Print CFG and liveness information.
void printCFG(
    const ControlFlowGraph& cfg,
    const LivenessAnalysis& liveness,
    const string& title
) {
    cout << "\n========== " << title << " ==========\n";

    for (BasicBlock* block : cfg.getBlocks()) {
        cout << "\n----------------------------------\n";
        cout << "Basic Block B" << block->getId() << '\n';
        cout << "----------------------------------\n";

        // Print labels.
        for (Label* label : block->getLabels()) {
            if (label != nullptr) {
                cout << label->getRawLine() << '\n';
            }
        }

        // Print instructions.
        for (Instruction* instruction : block->getInstructions()) {
            if (instruction != nullptr) {
                cout << "  " << instruction->getRawLine() << '\n';
            }
        }

        // Print USE, DEF, IN, and OUT.
        printRegisterSet("USE", liveness.getUSE(block));
        printRegisterSet("DEF", liveness.getDEF(block));
        printRegisterSet("IN ", liveness.getIN(block));
        printRegisterSet("OUT", liveness.getOUT(block));

        // Print destination and sources per instruction.
        printInstructionInfo(block);

        // Print successors.
        cout << "\n  Successors: { ";
        for (BasicBlock* successor : block->getSuccessors()) {
            cout << "B" << successor->getId() << " ";
        }
        cout << "}\n";

        // Print predecessors.
        cout << "  Predecessors: { ";
        for (BasicBlock* predecessor : block->getPredecessors()) {
            cout << "B" << predecessor->getId() << " ";
        }
        cout << "}\n";
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cerr << "Usage: " << argv[0]
             << " <assembly_file>\n";
        return 1;
    }

    try {
        // 1. Parse assembly.

        cout << "File : "<<  argv[1] << "\n\n";

        Parser parser(argv[1]);
        parser.parse();

        // 2. Build basic blocks.
        BasicBlockBuilder builder(parser.getLines());
        builder.build();

        // 3. Build CFG.
        ControlFlowGraph cfg(builder.getBlocks());
        cfg.build();

        // 4. Run liveness analysis before DCE.
        LivenessAnalysis liveness(cfg);
        liveness.run();

        printCFG(
            cfg,
            liveness,
            "BEFORE DEAD CODE ELIMINATION"
        );

        // 5. Run dead code elimination.
        DeadCodeElimination dce(cfg, liveness);
        dce.run();

        // 6. Print updated liveness results and instructions.
        // DCE may have changed the instructions, so recompute
        // liveness before printing.
        liveness.run();

        printCFG(
            cfg,
            liveness,
            "AFTER DEAD CODE ELIMINATION"
        );

    } catch (const exception& e) {
        cerr << "Error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
