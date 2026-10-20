#include <iostream>
#include <cassert>
#include <vector>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/DominanceBuilder.h"
#include "../../src/Natural_Loopdetection.h"

using namespace std;

int main(int argc, char* argv[]) {

    if (argc < 2) {
        cerr << "Usage: " << argv[0] << " <assembly_file>\n";
        return 1;
    }

    const string filePath = argv[1];

    cout << "Input file: " << filePath << "\n";

    // 1. Parse assembly.
    Parser parser;
    parser.parse(filePath);

    // 2. Build basic blocks.
    BasicBlockBuilder blockBuilder(parser.getLines());
    blockBuilder.build();

    const vector<BasicBlock*>& blocks = blockBuilder.getBlocks();

    cout << "Basic blocks created: " << blocks.size() << "\n";

    // 3. Build CFG.
    ControlFlowGraph cfg(blocks);
    cfg.build();

    // 4. Compute dominance information.
    DominanceBuilder dominanceBuilder(cfg);
    dominanceBuilder.build();

    // 5. Detect natural loops.
    Natural_Loopdetection detector(
        cfg,
        dominanceBuilder.getDominances()
    );

    detector.detect();

    // 6. Print back edges.
    cout << "\n========== BACK EDGES ==========\n";

    for (const BackEdge& edge : detector.getBackEdges()) {
        cout << "B" << edge.source->getId()
             << " -> B" << edge.header->getId()
             << "\n";
    }

    // 7. Print natural loops.
    cout << "\n========== NATURAL LOOPS ==========\n";

    for (const NaturalLoop& loop : detector.getLoops()) {
        cout << "\nHeader: B" << loop.header->getId() << "\n";

        cout << "Back edges:\n";

        for (const BackEdge& edge : loop.backEdges) {
            cout << "  B" << edge.source->getId()
                 << " -> B" << edge.header->getId()
                 << "\n";
        }

        cout << "Loop blocks: ";

        for (BasicBlock* block : loop.blocks) {
            cout << "B" << block->getId() << " ";
        }

        cout << "\n";
    }

    cout << "\nTotal back edges: "
         << detector.getBackEdges().size() << "\n";

    cout << "Total natural loops: "
         << detector.getLoops().size() << "\n";

   // 8. Correctness checks for Assembly_NLD.s.
    assert(detector.getBackEdges().size() == 5);
    assert(detector.getLoops().size() == 4);

    // Every loop must have a valid header and contain it.
    for (const NaturalLoop& loop : detector.getLoops()) {
        assert(loop.header != nullptr);

        assert(
            loop.blocks.find(loop.header) != loop.blocks.end()
        );

        assert(!loop.backEdges.empty());

        // Every back edge must target its loop's header.
        for (const BackEdge& edge : loop.backEdges) {
            assert(edge.header == loop.header);
        }
    }

    cout << "\nAll natural loop tests passed.\n";   
    return 0;
}