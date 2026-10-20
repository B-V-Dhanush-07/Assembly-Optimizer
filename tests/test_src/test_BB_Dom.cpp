#include <iostream>
#include <vector>
#include <set>
#include <string>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/ExtendedBasicBlock.h"
#include "../../src/ExtendedBasicBlockBuilder.h"
#include "../../src/DepthFirstSearch.h"
#include "../../src/DominanceBuilder.h"
#include "../../src/Elim_Unreach_Code.h"
#include "../../src/BasicBlock.h"

#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

using namespace std;


// ============================================================
// Helper function to print traversal order
// ============================================================

void printOrder(const string& name,const vector<BasicBlock*>& order){
    cout << name << ": ";

    for (BasicBlock* block : order){
        cout << "B"
             << block->getId()
             << " ";
    }

    cout << "\n";
}


// ============================================================
// MAIN
// ============================================================

int main() {
    string filePath = "tests/test_asm/Assembly2.s";


    // ============================================================
    // 1. Parse assembly file
    // ============================================================

    cout << "File : "<<  filePath << "\n\n";

    Parser parser;

    parser.parse(filePath);

    cout << "Total parsed lines : "
         << parser.getLines().size()
         << "\n";


    // ============================================================
    // 2. Build Basic Blocks
    // ============================================================

    BasicBlockBuilder builder(parser.getLines());

    builder.build();

    // No copy: builder owns the blocks and outlives every use of this reference.
    const vector<BasicBlock*>& blocks =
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
// 4. Dominance Computation
// ============================================================

DominanceBuilder dominanceBuilder(cfg);

dominanceBuilder.build();

const vector<Dominance*>& dominances = dominanceBuilder.getDominances();


cout << "\n";
cout << "========================================\n";
cout << "          DOMINANCE INFORMATION\n";
cout << "========================================\n";

for (Dominance* dominance : dominances)
{
    BasicBlock* block =
        dominance->getBlock();

    cout << "\nB"
         << block->getId()
         << "\n";

    // --------------------------------------------------------
    // Dominators
    // --------------------------------------------------------

    cout << "  Dominators: ";

    for (BasicBlock* dominator :
         dominance->getDominators())
    {
        cout << "B"
             << dominator->getId()
             << " ";
    }

    cout << "\n";


    // --------------------------------------------------------
    // Immediate Dominator
    // --------------------------------------------------------

    cout << "  IDOM: ";

    BasicBlock* idom =
        dominance->getIdom();

    if (idom == nullptr)
    {
        cout << "NONE";
    }
    else
    {
        cout << "B"
             << idom->getId();
    }

    cout << "\n";
}


// ============================================================
// 9. Unreachable Code Elimination
// ============================================================

cout << "\n";
cout << "========================================\n";
cout << "       UNREACHABLE CODE ELIMINATION\n";
cout << "========================================\n";

Elim_Unreach_Code unreachableCode(cfg);

unreachableCode.run();

// ============================================================
// 10. DFS OVER UPDATED CFG
// ============================================================

DepthFirstSearch dfsCFGAfter;

dfsCFGAfter.runOverCFG(cfg);

cout << "\n";
cout << "========================================\n";
cout << "       DFS OVER UPDATED CFG\n";
cout << "========================================\n";

printOrder("Preorder", dfsCFGAfter.getPreorder());
printOrder("Postorder", dfsCFGAfter.getPostorder());
printOrder("Reverse Postorder",
           dfsCFGAfter.getReversePostorder());


// ============================================================
// 11. REBUILD EXTENDED BASIC BLOCKS
// ============================================================

ExtendedBasicBlockBuilder ebbBuilderAfter;

ebbBuilderAfter.build(cfg);

// ============================================================
// 12. DFS OVER UPDATED EBBs
// ============================================================

cout << "\n";
cout << "========================================\n";
cout << "       DFS OVER UPDATED EBBs\n";
cout << "========================================\n";

int newEbbNumber = 0;

for (const ExtendedBasicBlock& ebb :
     ebbBuilderAfter.getEBBs())
{
    cout << "\nEBB "
         << newEbbNumber++
         << "\n";

    cout << "Root: B"
         << ebb.getLeader()->getId()
         << "\n";

    DepthFirstSearch dfsEBBAfter;

    dfsEBBAfter.runOverEBB(ebb);

    printOrder("Preorder",
               dfsEBBAfter.getPreorder());

    printOrder("Postorder",
               dfsEBBAfter.getPostorder());

    printOrder("Reverse Postorder",
               dfsEBBAfter.getReversePostorder());
}

// ============================================================
// 13. DOMINANCE ON UPDATED CFG
// ============================================================

DominanceBuilder dominanceBuilderAfter(cfg);

dominanceBuilderAfter.build();

const vector<Dominance*>& dominancesAfter =
    dominanceBuilderAfter.getDominances();

cout << "\n";
cout << "========================================\n";
cout << "    DOMINANCE AFTER UNREACHABLE CODE\n";
cout << "========================================\n";

for (Dominance* dominance : dominancesAfter)
{
    BasicBlock* block =
        dominance->getBlock();

    cout << "\nB"
         << block->getId()
         << "\n";

    cout << "  Dominators: ";

    for (BasicBlock* dominator :
         dominance->getDominators())
    {
        cout << "B"
             << dominator->getId()
             << " ";
    }

    cout << "\n";

    cout << "  IDOM: ";

    BasicBlock* idom =
        dominance->getIdom();

    if (idom == nullptr)
    {
        cout << "NONE";
    }
    else
    {
        cout << "B"
             << idom->getId();
    }

    cout << "\n";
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