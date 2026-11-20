// Usage: asmopt-cli <input.s> <output.s> [passes] [--cpu fwd|nofwd] [--verify] [--kites PATH] [--vm NAME]
//                   [--regs LIST] [--timeout S]
//        asmopt-cli --cpu list          (the target processors)
//   passes = comma list of: unreach,cpf,cp,ecs,po,dce,licm,lu,sched,schedx   (default: none = plain round trip)
//   "all" runs every pass in roadmap order, and the whole sequence repeats until the code stops changing.
//   sched  = instruction scheduling inside basic blocks
//   schedx = sched + hoisting above branches inside an EBB (opt-in, not part of "all")
//   --cpu NAME    pipeline the scheduler optimizes for: fwd (with forwarding, default) or nofwd
//                 (without forwarding); "list" explains them
//   --cycles      print an estimate of cycles / CPI / run time before and after, for the --cpu processor
//   --clock MHZ   clock for the time estimate (default 100)
//   --loop-iters N  how many times the estimate assumes every loop runs (default 10)
//   --verify      run input and output on the Kites simulator and check they behave the same
//   --verify-each check on Kites after EVERY pass that changes the code; stops at the first
//                 pass that breaks equivalence and saves its code as <output>.broken-<pass>-r<N>.s
//   --kites PATH  where kites-cli is (default: $ASMOPT_KITES, next to asmopt-cli, or $PATH)
//   --vm NAME     Kites VM for --verify: single-cycle (default), fwd, nofwd
//   --regs LIST   registers that must match: ret (a0,a1 - default), all (x1..x31), or a list "a0,s0,t1"
//   --timeout S   seconds each Kites run may take (default 10)
#include <cstdlib>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <filesystem>
#include <fstream>

#include "src/PassManager.h"
#include "src/EquivalenceChecker.h"
#include "src/StepVerifier.h"
#include "src/Processor.h"
#include "src/CycleEstimator.h"

static void usage(const char* prog) {
    std::cerr << "Usage: " << prog << " <input.s> <output.s> [unreach,cpf,cp,ecs,po,dce,licm,lu,sched,schedx | all]\n"
                 "           [--cpu fwd|nofwd] [--cycles [--clock MHZ] [--loop-iters N]]\n"
                 "           [--verify | --verify-each] [--kites PATH] [--vm NAME]\n"
                 "           [--regs ret|all|a0,s0,...] [--timeout S]\n"
                 "       " << prog << " --cpu list      explains the processors\n";
}


int main(int argc, char* argv[]) {
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "--list-cpus" || ((arg == "--cpu" || arg == "--vm") && i + 1 < argc && std::string(argv[i + 1]) == "list")) {
            std::cout << Processor::listText();
            return 0;
        }
    }
    if (argc < 3) { usage(argv[0]); return 1; }

    std::string passList;
    bool verify = false, verifyEach = false, cycles = false;
    EquivalenceChecker::Options checkOptions;
    PassManager::Options options;
    CycleEstimator::Options cycleOptions;

    for (int i = 3; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "--verify")                       verify = true;
        else if (arg == "--verify-each")             verifyEach = true;
        else if (arg == "--cycles")                  cycles = true;
        else if (arg == "--kites" && i + 1 < argc)   checkOptions.kitesPath = argv[++i];
        else if (arg == "--vm" && i + 1 < argc) {
            checkOptions.vm = Processor::vmKey(argv[++i]);
            if (checkOptions.vm.empty()) { std::cerr << "--vm: unknown VM '" << argv[i] << "'. Known: " << Processor::vmNames() << "\n"; return 1; }
        }
        else if (arg == "--cpu" && i + 1 < argc) {
            const Processor::Model* cpu = Processor::find(argv[++i]);
            if (!cpu) { std::cerr << "--cpu: unknown processor '" << argv[i] << "'. Known: " << Processor::knownNames()
                                  << " (see --cpu list)\n"; return 1; }
            options.processor = cpu->key;
        }
        else if (arg == "--clock" && i + 1 < argc) {
            cycleOptions.clockMHz = std::atof(argv[++i]);
            if (cycleOptions.clockMHz <= 0) { std::cerr << "--clock needs a positive number of MHz\n"; return 1; }
        }
        else if (arg == "--loop-iters" && i + 1 < argc) {
            cycleOptions.loopIterations = std::atoi(argv[++i]);
            if (cycleOptions.loopIterations <= 0) { std::cerr << "--loop-iters needs a positive number\n"; return 1; }
        }
        else if (arg == "--regs" && i + 1 < argc) {
            std::string error;
            if (!EquivalenceChecker::parseRegisterList(argv[++i], &checkOptions.registers, &error)) {
                std::cerr << "--regs: " << error << '\n'; return 1;
            }
        }
        else if (arg == "--timeout" && i + 1 < argc) {
            checkOptions.timeoutSeconds = std::atoi(argv[++i]);
            if (checkOptions.timeoutSeconds <= 0) { std::cerr << "--timeout needs a positive number\n"; return 1; }
        }
        else if (!arg.empty() && arg[0] != '-' && passList.empty()) passList = arg;
        else { std::cerr << "Unknown argument: " << arg << '\n'; usage(argv[0]); return 1; }
    }

    std::set<std::string> passes;
    if (!passList.empty()) {
        if (passList == "all") {
            passList = "unreach,cpf,cp,ecs,po,dce,licm,lu,sched";
        }
        std::stringstream ss(passList);
        std::string item;
        while (std::getline(ss, item, ',')) {
            passes.insert(item);
        }
    }
    if (checkOptions.kitesPath.empty() && (verify || verifyEach)) {
        const std::string here = std::filesystem::absolute(argv[0]).parent_path().string();
        checkOptions.kitesPath = EquivalenceChecker::findKites(here);
    }

    options.header = "# Optimized by Assembly-Optimizer";
    cycleOptions.processor = options.processor;
    auto printCycles = [&] {
        if (!cycles) return;
        std::cout << '\n' << CycleEstimator::compareText(CycleEstimator::estimate(argv[1], cycleOptions),
                                                         CycleEstimator::estimate(argv[2], cycleOptions));
    };

    if (verifyEach) {
        std::cout << "Checking equivalence on Kites (" << Processor::vmLabel(checkOptions.vm) << ") after every pass\n";
        const StepVerifier::Result result =
            StepVerifier::run(argv[1], argv[2], passes, options, checkOptions);
        std::cout << "\n=== Equivalence check after every pass (Kites) ===\n" << result.toText();
        if (!result.failedCode.empty()) {
            const StepVerifier::Step& bad = result.steps.back();
            const std::string saved = std::string(argv[2]) + ".broken-" + bad.pass + "-r" +
                                      std::to_string(bad.round) + ".s";
            std::ofstream(saved, std::ios::binary) << result.failedCode;
            std::cout << (result.ran ? "Code after the non-equivalent pass saved to "
                                     : "Code from the failed verification saved to ")
                      << saved << " (" << argv[2] << " not written)\n";
            return 2;
        }
        if (!result.optimized) return 1;
        std::cout << "Wrote " << argv[2] << '\n';
        printCycles();
        return result.ran ? 0 : 2;
    }

    try {
        std::string error;
        if (!PassManager::run(argv[1], argv[2], passes, options, &error)) {
            std::cerr << error << '\n';
            return 1;
        }
        std::cout << "Wrote " << argv[2] << '\n';
        printCycles();
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
    int status = 0;
    if (verify) {
        std::cout << "\n=== Equivalence check (Kites) ===\n";
        const EquivalenceChecker::Report report = EquivalenceChecker::check(argv[1], argv[2], checkOptions);
        std::cout << report.toText();
        if (!report.equivalent) status = 2;   // so scripts / CI can see the failure
    }
    return status;
}
