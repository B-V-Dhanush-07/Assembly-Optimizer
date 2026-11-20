#include "PassManager.h"

#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>

#include "Parser.h"
#include "BasicBlockBuilder.h"
#include "ControlFlowGraph.h"
#include "ExtendedBasicBlockBuilder.h"
#include "LivenessAnalysis.h"
#include "Elim_Unreach_Code.h"
#include "Constant_Prop_Flod.h"
#include "Copy_Prop.h"
#include "Elim_Common_SubExp.h"
#include "Peephole_Optimization.h"
#include "Elim_Dead_Code.h"
#include "Loop_Invariant_Motion.h"
#include "Loop_Unrolling.h"
#include "Instruction_Scheduling.h"
#include "Processor.h"
#include "AssemblyWriter.h"

namespace {

// One full pass over the pipeline: parse inputPath, run the passes, write outputPath.
bool runOnce(const std::string& inputPath, const std::string& outputPath,
             const std::set<std::string>& passes, const Processor::Model& cpu, std::string* error) {
    auto on = [&](const char* name) { return passes.count(name) != 0; };

    Parser parser;
    parser.parse(inputPath);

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
        Instruction_Scheduling(cfg, parser, Processor::schedulingOptions(cpu, on("schedx"))).run();
    }


    AssemblyWriter writer(parser, cfg);   // no header here, it is added once at the very end
    return writer.writeToFile(outputPath, error);
}

bool readFile(const std::string& path, std::string& text) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

// One round run pass by pass: every pass reads the file the previous one wrote, and the
// hook sees the code after each pass that changed something. Ends in roundOut.
bool runRoundStepwise(const std::string& inputPath, const std::string& roundOut,
                      const std::set<std::string>& passes, int round, const Processor::Model& cpu,
                      const PassManager::AfterPassHook& hook, std::string* error) {
    const std::string step[2] = { roundOut + ".step0.tmp", roundOut + ".step1.tmp" };
    auto cleanup = [&] { std::remove(step[0].c_str()); std::remove(step[1].c_str()); };

    std::string current = inputPath, before, after;
    readFile(inputPath, before);
    int n = 0;
    for (const std::string& key : PassManager::passOrder()) {
        if (key == "schedx") continue;                       // handled together with sched
        std::set<std::string> only;
        if (key == "sched") {
            if (passes.count("sched"))  only.insert("sched");
            if (passes.count("schedx")) only.insert("schedx");
        } else if (passes.count(key)) {
            only.insert(key);
        }
        if (only.empty()) continue;

        const std::string& target = step[n++ % 2];
        if (!runOnce(current, target, only, cpu, error)) { cleanup(); return false; }
        if (!readFile(target, after)) { cleanup(); if (error) *error = "Cannot read back " + target; return false; }

        if (after != before) {
            const std::string name = only.count("schedx") ? "schedx" : key;
            if (hook && !hook(name, round, target)) {
                cleanup();
                if (error) *error = "stopped after pass '" + name + "' in round " + std::to_string(round);
                return false;
            }
        }
        before = after;
        current = target;
    }

    // Copy the last step (or the unchanged input) to the round's output.
    std::ofstream out(roundOut, std::ios::binary);
    out << before;
    cleanup();
    if (!out) { if (error) *error = "Cannot write " + roundOut; return false; }
    return true;
}

}

namespace PassManager {

const std::vector<std::string>& passOrder() {
    static const std::vector<std::string> order = {
        "unreach", "cpf", "cp", "ecs", "po", "dce", "licm", "lu", "sched", "schedx" };
    return order;
}


bool run(const std::string& inputPath, const std::string& outputPath,
         const std::set<std::string>& passes, const Options& options, std::string* error) {
    auto fail = [&](const std::string& msg) { if (error) *error = msg; return false; };

    const Processor::Model* cpu = Processor::find(options.processor);
    if (!cpu) return fail("unknown processor '" + options.processor + "' (known: " + Processor::knownNames() + ")");
    if (!passes.empty() && (passes.count("sched") || passes.count("schedx")))
        std::cout << "Target processor: " << Processor::describe(*cpu) << "\n";

    // Nothing selected: plain round trip, one round.
    const int maxRounds = passes.empty() ? 1 : (options.maxRounds < 1 ? 1 : options.maxRounds);

    // Two scratch files, alternated, so a round never reads the file it is writing.
    const std::string tmp[2] = { outputPath + ".round0.tmp", outputPath + ".round1.tmp" };

    std::string current = inputPath;
    std::string text, previous;
    std::set<std::string> seen;
    int rounds = 0;
    bool converged = false;

    try {
        for (int round = 1; round <= maxRounds; round++) {
            const std::string& target = tmp[round % 2];
            if (maxRounds > 1) std::cout << "=== Round " << round << " ===\n";

            std::string err;
            const bool ok = options.afterPass && !passes.empty()
                ? runRoundStepwise(current, target, passes, round, *cpu, options.afterPass, &err)
                : runOnce(current, target, passes, *cpu, &err);
            if (!ok) { 
                std::remove(tmp[0].c_str()); std::remove(tmp[1].c_str());
                return fail(err); 
            }
            if (!readFile(target, text)) return fail("Cannot read back " + target);
            rounds = round;

            // Same as last round, or a state we were already in (oscillation): stop.
            if (round > 1 && (text == previous || seen.count(text))) { converged = true; break; }

            seen.insert(text);
            previous = text;
            current = target;
        }
    }
    catch (const std::exception& e) {
        std::remove(tmp[0].c_str()); std::remove(tmp[1].c_str());
        return fail(e.what());
    }

    std::remove(tmp[0].c_str());
    std::remove(tmp[1].c_str());

    // 'previous' is the last round that still changed something (or the only round).
    std::ofstream out(outputPath, std::ios::binary);
    if (!out) return fail("Cannot write " + outputPath);
    if (!options.header.empty()) out << options.header << '\n';
    out << previous;
    if (!out) return fail("Failed while writing " + outputPath);

    if (maxRounds > 1) {
        if (converged) std::cout << "No further change after round " << rounds
                                 << ": stopped after " << (rounds - 1) << " round(s) of changes.\n";
        else           std::cout << "Stopped at the limit of " << maxRounds << " rounds.\n";
    }
    return true;
}

}