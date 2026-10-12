
#include <iostream>
#include <vector>

#include "../Process/Parser.h"
#include "../Process/BasicBlockBuilder.h"
#include "../Process/ControlFlowGraph.h"
#include "../Process/ExtendedBasicBlockBuilder.h"
#include "../Process/Constant_Prop_Flod.h"

int main(int argc, char* argv[]) {
    try {
        // 1. Validate command-line arguments
        if (argc != 2) {
            std::cerr << "Usage: " << argv[0]
                      << " <assembly_file>\n";
            return 1;
        }

        const std::string filePath = argv[1];

        std::cout << "========== Constant Propagation Test ==========\n\n";
        std::cout << "Input file: " << filePath << "\n\n";

        // 2. Parse the input assembly file
        Parser parser(filePath);
        parser.parse();

        const std::vector<AssemblyLine*>& lines = parser.getLines();

        // 3. Build basic blocks
        BasicBlockBuilder blockBuilder(lines);
        blockBuilder.build();

        const std::vector<BasicBlock*>& blocks =
            blockBuilder.getBlocks();

        std::cout << "Basic blocks created: "
                  << blocks.size() << '\n';

        // 4. Build the CFG
        ControlFlowGraph cfg(blocks);
        cfg.build();

        // 5. Build extended basic blocks
        ExtendedBasicBlockBuilder ebbBuilder;
        ebbBuilder.build(cfg);

        const std::vector<ExtendedBasicBlock>& ebbs =
            ebbBuilder.getEBBs();

        std::cout << "EBBs created: "
                  << ebbs.size() << "\n\n";

        // 6. Run constant propagation
        Constant_Prop_Flod constantPropagation;
        constantPropagation.run(ebbs);

        std::cout << "\n========== Test Complete ==========\n";
    }
    catch (const std::exception& e) {
        std::cerr << "Test failed: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
