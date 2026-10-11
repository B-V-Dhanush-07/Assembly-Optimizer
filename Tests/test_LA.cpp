#include "../Process/Parser.h"
#include "../Process/BasicBlockBuilder.h"
#include "../Process/ControlFlowGraph.h"
#include "../Process/LivenessAnalysis.h"
#include "../Process/DepthFirstSearch.h"

#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <unordered_set>
#include <cstdlib>
#include <exception>

using namespace std;

void printRegisterSet(const string& name,
                      const unordered_set<string>& registers) {
    cout << "  " << name << " = { ";

    vector<string> sortedRegisters(registers.begin(), registers.end());
    sort(sortedRegisters.begin(), sortedRegisters.end());

    for (size_t i = 0; i < sortedRegisters.size(); ++i) {
        cout << sortedRegisters[i];

        if (i + 1 < sortedRegisters.size()) {
            cout << ", ";
        }
    }

    cout << " }\n";
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        cerr << "Usage: " << argv[0] << " <assembly-file-path>\n";
        return EXIT_FAILURE;
    }

    const string filePath = argv[1];

    try {
        // 1. Parse the assembly file.

        cout << "File : "<<  argv[1] << "\n\n";
        Parser parser(filePath);
        parser.parse();

        // 2. Build basic blocks.
        BasicBlockBuilder blockBuilder(parser.getLines());
        blockBuilder.build();

        // 3. Build the control-flow graph.
        ControlFlowGraph cfg(blockBuilder.getBlocks());
        cfg.build();

        DepthFirstSearch dfs;
        dfs.runOverCFG(cfg);

        cout << "Post Order : ";

        for(auto block : dfs.getPostorder()){
            cout << "B"<<  block->getId() << ", ";
        }
        cout << '\n';

        // 4. Run global liveness analysis.
        LivenessAnalysis liveness(cfg);
        liveness.run();

        // 5. Print results for every block.

        const vector<BasicBlock*>& blocks = cfg.getBlocks();

        cout << "\n========== LIVENESS ANALYSIS ==========\n";
        cout << "Assembly file: " << filePath << '\n';
        cout << "Number of basic blocks: " << blocks.size() << '\n';

        for (BasicBlock* block : blocks) {
            if (block == nullptr) {
                continue;
            }

            cout << "\n========================================\n";
            cout << "Basic Block B" << block->getId() << '\n';
            cout << "========================================\n";

            // Print every instruction with its sources and destination.
            cout << "\nInstructions:\n";

            for (Instruction* instruction : block->getInstructions()) {
                if (instruction == nullptr) {
                    continue;
                }

                cout << "  Instruction: "
                     << instruction->getRawLine() << '\n';

                const vector<string> sources = instruction->getSources();

                cout << "    Sources     = { ";

                for (size_t i = 0; i < sources.size(); ++i) {
                    cout << sources[i];

                    if (i + 1 < sources.size()) {
                        cout << ", ";
                    }
                }

                cout << " }\n";

                const string destination = instruction->getDestination();

                cout << "    Destination = { ";

                if (!destination.empty()) {
                    cout << destination;
                }

                cout << " }\n";
            }

            // Print block-level liveness information.
            cout << "\nLiveness Information:\n";

            printRegisterSet("USE", liveness.getUSE(block));
            printRegisterSet("DEF", liveness.getDEF(block));
            printRegisterSet("IN ", liveness.getIN(block));
            printRegisterSet("OUT", liveness.getOUT(block));
        }

        cout << "\n========== ANALYSIS COMPLETE ==========\n";
    }
    catch (const exception& e) {
        cerr << "Error: " << e.what() << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}