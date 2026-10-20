#include <iostream>
#include <string>
#include <vector>
#include <exception>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/ExtendedBasicBlock.h"
#include "../../src/ExtendedBasicBlockBuilder.h"
#include "../../src/Copy_Prop.h"

int main(int argc, char* argv[]) {
    const std::string filePath =
        (argc > 1) ? argv[1] : "tests/test_asm/Assembly_CopyProp.s";

    try {
        std::cout << "Input file: " << filePath << "\n\n";

        // 1. Parse assembly.
        Parser parser;
        parser.parse(filePath);

        // 2. Build basic blocks.
        BasicBlockBuilder blockBuilder(parser.getLines());
        blockBuilder.build();

        const std::vector<BasicBlock*>& blocks =
            blockBuilder.getBlocks();

        std::cout << "Basic blocks created: "
                  << blocks.size() << '\n';

        // 3. Build the CFG.
        ControlFlowGraph cfg(blocks);
        cfg.build();

        // 4. Build EBBs.
        ExtendedBasicBlockBuilder ebbBuilder;
        ebbBuilder.build(cfg);

        const std::vector<ExtendedBasicBlock>& ebbs =
            ebbBuilder.getEBBs();

        std::cout << "EBBs created: "
                  << ebbs.size() << "\n\n";

        // 5. Run copy propagation.
        std::cout << "===== Copy Propagation Changes =====\n";

        Copy_Prop copyProp;
        copyProp.run(ebbs);

    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
