
#include <iostream>
#include <string>
#include <exception>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/BasicBlock.h"

using namespace std;

int main(int argc, char* argv[]) {
    const string defaultPath = "tests/test_basicblock/Assembly_BasicBlock.s";

    const string filePath = (argc >= 2) ? argv[1] : defaultPath;

    try {
        cout << "Parsing file: " << filePath << '\n';

        Parser parser;
        parser.parse(filePath);

        BasicBlockBuilder builder(parser.getLines());
        builder.build();

        const auto& blocks = builder.getBlocks();

        cout << "\n========================================\n";
        cout << "       BASIC BLOCK BUILDER TEST\n";
        cout << "========================================\n";

        cout << "Total basic blocks: " << blocks.size() << "\n\n";

        for (const BasicBlock* block : blocks) {
            if (block == nullptr) {
                cerr << "ERROR: Null basic block encountered.\n";
                return 1;
            }

            cout << "----------------------------------------\n";
            cout << "Basic Block ID: B" << block->getId() << '\n';

            cout << "Instructions:\n";

            for (const Instruction* instruction : block->getInstructions()) {
                if (instruction != nullptr) {
                    instruction->printLineInfo();
                }
            }
        }

        cout << "\n========================================\n";
        cout << "  BASIC BLOCK BUILDER TEST COMPLETED\n";
        cout << "========================================\n";
    }
    catch (const exception& e) {
        cerr << "\nBASIC BLOCK BUILDER TEST FAILED\n";
        cerr << "Error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
