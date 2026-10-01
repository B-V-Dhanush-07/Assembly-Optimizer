#include <iostream>
#include <vector>
#include <set>
#include <string>

#include "Parser.h"
#include "BasicBlockBuilder.h"
#include "ControlFlowGraph.h"
#include "ExtendedBasicBlock.h"
#include "ExtendedBasicBlockBuilder.h"
#include "DepthFirstSearch.h"

#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"

using namespace std;


// ============================================================
// Helper function to print traversal order
// ============================================================

void printOrder(
    const string& name,
    const vector<BasicBlock*>& order)
{
    cout << name << ": ";

    for (BasicBlock* block : order)
    {
        cout << "B"
             << block->getId()
             << " ";
    }

    cout << "\n";
}


// ============================================================
// MAIN
// ============================================================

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
         << "\n";


    // ============================================================
    // 2. Build Basic Blocks
    // ============================================================

    BasicBlockBuilder builder(parser.getLines());

    builder.build();

    vector<BasicBlock*> blocks =
        builder.getBlocks();


    cout << "\n";
    cout << "========================================\n";
    cout << "             BASIC BLOCKS\n";
    cout << "========================================\n";

    for (BasicBlock* block : blocks)
    {
        cout << "\nB"
             << block->getId()
             << "\n";

        cout << "Instructions: ";

        for (Instruction* instruction :
             block->getInstructions())
        {
            cout << instruction->getMnemonic()
                 << " ";
        }

        cout << "\n";
    }


    // ============================================================
    // 3. Build Control Flow Graph
    // ============================================================

    ControlFlowGraph cfg(blocks);

    cfg.build();


    // ============================================================
    // 4. Print CFG
    // ============================================================

    cout << "\n";
    cout << "========================================\n";
    cout << "                CFG\n";
    cout << "========================================\n";

    for (BasicBlock* block : cfg.getBlocks())
    {
        cout << "\nB"
             << block->getId()
             << "\n";

        cout << "  Successors: ";

        for (BasicBlock* successor :
             block->getSuccessors())
        {
            cout << "B"
                 << successor->getId()
                 << " ";
        }

        cout << "\n";

        cout << "  Predecessors: ";

        for (BasicBlock* predecessor :
             block->getPredecessors())
        {
            cout << "B"
                 << predecessor->getId()
                 << " ";
        }

        cout << "\n";
    }


    // ============================================================
    // 5. DFS OVER CFG
    // ============================================================

    DepthFirstSearch dfsCFG;

    dfsCFG.runOverCFG(cfg);


    cout << "\n";
    cout << "========================================\n";
    cout << "          DFS OVER CFG\n";
    cout << "========================================\n";

    printOrder(
        "Preorder",
        dfsCFG.getPreorder()
    );

    printOrder(
        "Postorder",
        dfsCFG.getPostorder()
    );

    printOrder(
        "Reverse Postorder",
        dfsCFG.getReversePostorder()
    );


    // ------------------------------------------------------------
    // Pre/Post numbers
    // ------------------------------------------------------------

    cout << "\nPre/Post numbers:\n";

    for (BasicBlock* block : cfg.getBlocks())
    {
        cout << "B"
             << block->getId()
             << " : pre = "
             << dfsCFG.getPre(block)
             << ", post = "
             << dfsCFG.getPost(block)
             << "\n";
    }


    // ============================================================
    // 6. Build Extended Basic Blocks
    // ============================================================

    ExtendedBasicBlockBuilder ebbBuilder;

    ebbBuilder.build(cfg);


    // ============================================================
    // 7. Print Extended Basic Blocks
    // ============================================================

    cout << "\n";
    cout << "========================================\n";
    cout << "       EXTENDED BASIC BLOCKS\n";
    cout << "========================================\n";

    int ebbNumber = 0;

    for (const ExtendedBasicBlock& ebb :
         ebbBuilder.getEBBs())
    {
        cout << "\nEBB "
             << ebbNumber++
             << "\n";

        cout << "Root: B"
             << ebb.getLeader()->getId()
             << "\n";

        cout << "Blocks: ";

        for (BasicBlock* block :
             ebb.getBlocks())
        {
            cout << "B"
                 << block->getId()
                 << " ";
        }

        cout << "\n";
    }


    // ============================================================
    // 8. DFS OVER EACH EBB
    // ============================================================

    cout << "\n";
    cout << "========================================\n";
    cout << "          DFS OVER EACH EBB\n";
    cout << "========================================\n";

    ebbNumber = 0;

    for (const ExtendedBasicBlock& ebb :
         ebbBuilder.getEBBs())
    {
        cout << "\n";
        cout << "----------------------------------------\n";

        cout << "EBB "
             << ebbNumber++
             << "\n";

        cout << "Root: B"
             << ebb.getLeader()->getId()
             << "\n";

        cout << "Blocks: ";

        for (BasicBlock* block :
             ebb.getBlocks())
        {
            cout << "B"
                 << block->getId()
                 << " ";
        }

        cout << "\n";


        // --------------------------------------------------------
        // Run DFS directly on this EBB
        // --------------------------------------------------------

        DepthFirstSearch dfsEBB;

        dfsEBB.runOverEBB(ebb);


        // --------------------------------------------------------
        // Print traversal orders
        // --------------------------------------------------------

        printOrder(
            "Preorder",
            dfsEBB.getPreorder()
        );

        printOrder(
            "Postorder",
            dfsEBB.getPostorder()
        );

        printOrder(
            "Reverse Postorder",
            dfsEBB.getReversePostorder()
        );


        // --------------------------------------------------------
        // Print pre/post numbers
        // --------------------------------------------------------

        cout << "Pre/Post numbers:\n";

        for (BasicBlock* block :
             ebb.getBlocks())
        {
            cout << "B"
                 << block->getId()
                 << " : pre = "
                 << dfsEBB.getPre(block)
                 << ", post = "
                 << dfsEBB.getPost(block)
                 << "\n";
        }
    }


    // ============================================================
    // DONE
    // ============================================================

    cout << "\n";
    cout << "========================================\n";
    cout << "                 DONE\n";
    cout << "========================================\n";

    return 0;
}