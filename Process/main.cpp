#include <iostream>
#include <vector>

#include "Parser.h"
#include "BasicBlockBuilder.h"
#include "ControlFlowGraph.h"
#include "ExtendedBasicBlocks.h"
#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"

using namespace std;

int main()
{
    string filePath =
        "/home/dhanush/Documents/IITH/Semester_3/Computer_Architecture/Assignments/cs25btech11008.s";


    // ============================================================
    // 1. Parse assembly file
    // ============================================================

    Parser parser(filePath);
    parser.parse();

    cout << "Total lines: "
         << parser.getLines().size()
         << "\n\n";


    // Print instructions
    for (AssemblyLine* line : parser.getLines())
    {
        Instruction* instruction =
            dynamic_cast<Instruction*>(line);

        if (instruction != nullptr)
        {
            cout << "Instruction: "
                 << instruction->getMnemonic()
                 << '\n';
        }
    }


    // ============================================================
    // 2. Build Basic Blocks
    // ============================================================

    BasicBlockBuilder builder(parser.getLines());

    builder.build();

    cout << "\n";
    cout << "Leaders:\n";

    for (auto leader : builder.getLeaders())
    {
        cout << "LEADER FOUND: "
             << leader->getMnemonic()
             << "\n";
    }


    vector<BasicBlock*> blocks =
        builder.getBlocks();


    // ============================================================
    // 3. Build Control Flow Graph
    // ============================================================

    ControlFlowGraph cfg(blocks);

    cfg.build();


    // ============================================================
    // 4. Print Basic Blocks and CFG
    // ============================================================

    cout << "\n";
    cout << "========================================\n";
    cout << "          BASIC BLOCKS / CFG\n";
    cout << "========================================\n";

    for (BasicBlock* block : cfg.getBlocks())
    {
        cout << "\n";
        cout << "========================\n";

        cout << "Basic Block: "
             << block->getId()
             << "\n";


        // --------------------------------------------------------
        // Labels
        // --------------------------------------------------------

        cout << "Labels:\n";

        for (Label* label : block->getLabels())
        {
            cout << "  "
                 << label->getName()
                 << "\n";
        }


        // --------------------------------------------------------
        // Instructions
        // --------------------------------------------------------

        cout << "Instructions:\n";

        for (Instruction* instruction :
             block->getInstructions())
        {
            cout << "  "
                 << instruction->getMnemonic();

            vector<string> operands =
                instruction->getOperands();

            if (!operands.empty())
            {
                cout << " ";

                for (size_t i = 0;
                     i < operands.size();
                     i++)
                {
                    cout << operands[i];

                    if (i + 1 < operands.size())
                    {
                        cout << ", ";
                    }
                }
            }

            cout << "\n";
        }


        // --------------------------------------------------------
        // Successors
        // --------------------------------------------------------

        cout << "Successors: ";

        for (BasicBlock* successor :
             block->getSuccessors())
        {
            cout << successor->getId()
                 << " ";
        }

        cout << "\n";


        // --------------------------------------------------------
        // Predecessors
        // --------------------------------------------------------

        cout << "Predecessors: ";

        for (BasicBlock* predecessor :
             block->getPredecessors())
        {
            cout << predecessor->getId()
                 << " ";
        }

        cout << "\n";
    }


    // ============================================================
    // 5. Build Extended Basic Blocks
    // ============================================================

    ExtendedBasicBlocks ebbs;


    // Assuming the first basic block is the entry block
    BasicBlock* entry =
        cfg.getBlocks().front();


    ebbs.Build_All_Ebbs(entry);


    // ============================================================
    // 6. Print Extended Basic Blocks
    // ============================================================

    cout << "\n\n";
    cout << "========================================\n";
    cout << "       EXTENDED BASIC BLOCKS\n";
    cout << "========================================\n";


    int ebbNumber = 0;

    for (const auto& ebb : ebbs.getAllEbbs())
    {
        BasicBlock* root = ebb.first;

        const set<BasicBlock*>& blocksInEbb =
            ebb.second;


        cout << "\n";
        cout << "EBB "
             << ebbNumber++
             << "\n";


        // Root
        cout << "Root: B"
             << root->getId()
             << "\n";


        // Blocks
        cout << "Blocks: ";

        for (BasicBlock* block : blocksInEbb)
        {
            cout << "B"
                 << block->getId()
                 << " ";
        }

        cout << "\n";
    }


    cout << "\n";
    cout << "========================================\n";


    return 0;
}