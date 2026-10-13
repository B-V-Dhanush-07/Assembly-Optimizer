
#include <iostream>
#include <string>
#include <vector>
#include <exception>

#include "../src/Parser.h"
#include "../src/BasicBlockBuilder.h"
#include "../src/BasicBlock.h"
#include "../src/Peephole_Optimization.h"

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
        std::cout << "Basic blocks created: "
                  << blocks.size() << '\n';

        // 3. Run peephole optimization with window size 5.
        Peephole_Optimization peephole;
        peephole.run(blocks, 5);

        std::cout << "Peephole optimization test completed.\n";
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
