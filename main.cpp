// Usage: asmopt-cli <input.s> <output.s> [passes] [--verify] [--kites PATH] [--vm NAME] [--cycles] [--regs STYLE]
//   passes = comma list of: unreach,cpf,cp,ecs,po,dce,licm,lu,sched,schedx   (default: none = plain round trip)
//   "all" runs every pass in roadmap order, and the whole sequence repeats until the code stops changing.
//   sched  = instruction scheduling inside basic blocks
//   schedx = sched + hoisting above branches inside an EBB (opt-in, not part of "all")
//   --verify      run input and output on the Kites simulator and check they behave the same
//   --kites PATH  where kites-cli is (default: $ASMOPT_KITES, next to asmopt-cli, or $PATH)
//   --vm NAME     Kites VM: rvss (default), rv5-nh-nf, rv5-h-nf, rv5-nh-f, rv5-h-f
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <filesystem>

#include "src/PassManager.h"
#include "src/EquivalenceChecker.h"

static void usage(const char* prog) {
    std::cerr << "Usage: " << prog << " <input.s> <output.s> [unreach,cpf,cp,ecs,po,dce,licm,lu,sched,schedx | all]\n"
                 "           [--verify] [--kites PATH] [--vm NAME] [--cycles] \n";
}


int main(int argc, char* argv[]) {
    if (argc < 3) { usage(argv[0]); return 1; }

    std::string passList;
    bool verify = false, cycles = false;
    EquivalenceChecker::Options checkOptions;

    for (int i = 3; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "--verify")                       verify = true;
        else if (arg == "--cycles")                  cycles = true;
        else if (arg == "--kites" && i + 1 < argc)   checkOptions.kitesPath = argv[++i];
        else if (arg == "--vm" && i + 1 < argc)      checkOptions.vm = argv[++i];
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
    try {
        PassManager::Options options;
        options.header = "# Optimized by Assembly-Optimizer";

        std::string error;
        if (!PassManager::run(argv[1], argv[2], passes, options, &error)) {
            std::cerr << error << '\n';
            return 1;
        }
        std::cout << "Wrote " << argv[2] << '\n';
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
    int status =0;
     if (verify) {
        if (checkOptions.kitesPath.empty()) {
            const std::string here = std::filesystem::absolute(argv[0]).parent_path().string();
            checkOptions.kitesPath = EquivalenceChecker::findKites(here);
        }
        std::cout << "\n=== Equivalence check (Kites) ===\n";
        const EquivalenceChecker::Report report = EquivalenceChecker::check(argv[1], argv[2], checkOptions);
        std::cout << report.toText();
        if (!report.equivalent) status = 2;   // so scripts / CI can see the failure
    }
    return status;
}