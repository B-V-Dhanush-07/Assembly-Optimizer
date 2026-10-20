#include <iostream>
#include <cassert>
#include <vector>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/Natural_Loopdetection.h"
#include "../../src/Loop_Unrolling.h"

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

    // 4. Loop unrolling.
    Loop_Unrolling lu(cfg);

    int unrolled = lu.run();

    cout << "Loops unrolled: " << unrolled << "\n";

    return 0;
}