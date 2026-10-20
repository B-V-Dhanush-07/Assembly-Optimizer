// Usage: test_AW <input.s> <output.s> [passes]
//   passes = comma list of: unreach,cpf,cp,ecs,po,dce,licm,lu,sched,schedx   (default: none = plain round trip)
//   "all" runs every pass in roadmap order.
//   sched  = instruction scheduling inside basic blocks
//   schedx = sched + hoisting above branches inside an EBB (opt-in, not part of "all")
#include <iostream>
#include <set>
#include <sstream>
#include <string>

#include "src/Parser.h"
#include "src/BasicBlockBuilder.h"
#include "src/ControlFlowGraph.h"
#include "src/ExtendedBasicBlockBuilder.h"
#include "src/LivenessAnalysis.h"
#include "src/Elim_Unreach_Code.h"
#include "src/Constant_Prop_Flod.h"
#include "src/Copy_Prop.h"
#include "src/Elim_Common_SubExp.h"
#include "src/Peephole_Optimization.h"
#include "src/Elim_Dead_Code.h"
#include "src/Loop_Invariant_Motion.h"
#include "src/Loop_Unrolling.h"
#include "src/Instruction_Scheduling.h"
#include "src/AssemblyWriter.h"

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: " << argv[0] << " <input.s> <output.s> [unreach,cpf,cp,ecs,po,dce,licm,lu,sched,schedx | all]\n";
        return 1;
    }

    std::set<std::string> passes;
    if (argc >= 4) {
        std::string list = argv[3];
        if (list == "all") {
            list = "unreach,cpf,cp,ecs,po,dce,licm,lu,sched";
        }
        std::stringstream ss(list);
        std::string item;
        while (std::getline(ss, item, ',')) {
            passes.insert(item);
        }
    }
    auto on = [&](const char* name) { return passes.count(name) != 0; };

    try {
        Parser parser;
        parser.parse(argv[1]);

        BasicBlockBuilder blockBuilder(parser.getLines());
        blockBuilder.build();

        ControlFlowGraph cfg(blockBuilder.getBlocks());
        cfg.build();

        if (on("unreach")) {
            Elim_Unreach_Code(cfg).run();
        }

        {   // EBB passes
            ExtendedBasicBlockBuilder ebbBuilder;
            ebbBuilder.build(cfg);
            if (on("cpf")) { Constant_Prop_Flod().run(ebbBuilder.getEBBs()); }
            if (on("cp"))  { Copy_Prop().run(ebbBuilder.getEBBs()); }
            if (on("ecs")) { Elim_Commom_SubExp().run(ebbBuilder.getEBBs()); }
        }

        if (on("po")) {
            Peephole_Optimization().run(cfg.getBlocks(), 5);
        }
        if (on("dce")) {
            LivenessAnalysis liveness(cfg);
            DeadCodeElimination(cfg, liveness).run();
        }

        // These two own the blocks/instructions they create: keep them alive until the write.
        Loop_Invariant_Motion licm(cfg);
        Loop_Unrolling unroller(cfg);
        if (on("licm")) { licm.run(); }
        if (on("lu"))   { unroller.run(); }

        // Scheduling goes last: every earlier pass shrinks or reshapes the blocks first.
        if (on("sched") || on("schedx")) {
            Instruction_Scheduling::Options schedOptions;
            schedOptions.crossBranch = on("schedx");
            Instruction_Scheduling(cfg, parser, schedOptions).run();
        }

        AssemblyWriter::Options options;
        options.header = "# Optimized by Assembly-Optimizer";
        AssemblyWriter writer(parser, cfg, options);

        std::string error;
        if (!writer.writeToFile(argv[2], &error)) {
            std::cerr << error << '\n';
            return 1;
        }
        std::cout << "Wrote " << argv[2] << '\n';
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}