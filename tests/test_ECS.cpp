#include <iostream>
#include <string>
#include <vector>

#include "../Process/Elim_Common_SubExp.h"
#include "../Process/Parser.h"
#include "../Process/BasicBlockBuilder.h"
#include "../Process/ControlFlowGraph.h"
#include "../Process/ExtendedBasicBlock.h"
#include "../Process/ExtendedBasicBlockBuilder.h"

// Include your EBB builder header as well, if your project has one.

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0]
                  << " <assembly-file-path>\n";
        return 1;
    }

    try {
        const std::string inputFile = argv[1];

        // 1. Parse the assembly file.
        Parser parser;
        parser.parse(inputFile);

        // 2. Build basic blocks.
        BasicBlockBuilder blockBuilder(parser.getLines());
        blockBuilder.build();

        std::vector<BasicBlock*> blocks = blockBuilder.getBlocks();

        std::cout << "Input file: " << inputFile << '\n';
        std::cout << "Basic blocks created: "<< blocks.size() << '\n';

        ControlFlowGraph cfg(blocks);
        cfg.build();

        ExtendedBasicBlockBuilder ebbb;
        ebbb.build(cfg);

        Elim_Commom_SubExp ECSe;
        ECSe.run(ebbb.getEBBs());

        std::cout << "Common subexpression elimination test completed.\n";
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}