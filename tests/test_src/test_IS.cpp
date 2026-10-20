// Usage: test_IS <assembly-file-path> [x]
//   Runs instruction scheduling and prints the program it would write.
//   A second argument "x" also enables the EBB extension (hoisting above branches).
#include <iostream>
#include <string>
#include <exception>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/Instruction_Scheduling.h"
#include "../../src/AssemblyWriter.h"

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <assembly-file-path> [x]\n";
        return 1;
    }

    try {
        const std::string inputFile = argv[1];
        const bool crossBranch = (argc >= 3 && std::string(argv[2]) == "x");

        Parser parser;
        parser.parse(inputFile);

        BasicBlockBuilder blockBuilder(parser.getLines());
        blockBuilder.build();

        ControlFlowGraph cfg(blockBuilder.getBlocks());
        cfg.build();

        std::cout << "Input file: " << inputFile << '\n';

        Instruction_Scheduling::Options options;
        options.crossBranch = crossBranch;
        Instruction_Scheduling scheduling(cfg, parser, options);
        scheduling.run();

        std::cout << "Blocks reordered: " << scheduling.getReorderedBlocks()
                  << ", hoisted above a branch: " << scheduling.getHoistedCount()
                  << ", modelled cycles saved: " << scheduling.getCyclesSaved() << '\n';
        std::cout << "---- program ----\n";

        AssemblyWriter writer(parser, cfg);
        writer.write(std::cout);
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
