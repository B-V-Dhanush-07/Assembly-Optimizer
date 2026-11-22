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
//   --json FILE   also write every result (code, cycle estimates, Kites report) as JSON (web/API.md)
//        asmopt-cli --kites-run <file.s> [--vm NAME] [--kites PATH] [--timeout S] [--json FILE]
//                 run one program on Kites (no optimizing) and print its output and registers
#include <algorithm>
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
#include "src/JsonReport.h"

static void usage(const char* prog) {
    std::cerr << "Usage: " << prog << " <input.s> <output.s> [unreach,cpf,cp,ecs,po,dce,licm,lu,sched,schedx | all]\n"
                 "           [--cpu fwd|nofwd] [--cycles [--clock MHZ] [--loop-iters N]]\n"
                 "           [--verify | --verify-each] [--kites PATH] [--vm NAME]\n"
                 "           [--regs ret|all|a0,s0,...] [--timeout S]\n"
                 "           [--json FILE]\n"
                 "       " << prog << " --kites-run <file.s> [--vm NAME] [--kites PATH] [--timeout S] [--json FILE]\n"
                 "       " << prog << " --cpu list      explains the processors\n";
}

static std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static bool writeFile(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    return static_cast<bool>(out);
}

// asmopt-cli --kites-run file.s ...: one program on Kites, prepared exactly like --verify does.
static int kitesRun(int argc, char* argv[]) {
    std::string file, json;
    EquivalenceChecker::Options options;
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "--kites-run" && i + 1 < argc)      file = argv[++i];
        else if (arg == "--kites" && i + 1 < argc)     options.kitesPath = argv[++i];
        else if (arg == "--json" && i + 1 < argc)      json = argv[++i];
        else if (arg == "--timeout" && i + 1 < argc)   options.timeoutSeconds = std::max(1, std::atoi(argv[++i]));
        else if (arg == "--vm" && i + 1 < argc) {
            options.vm = Processor::vmKey(argv[++i]);
            if (options.vm.empty()) { std::cerr << "--vm: unknown VM '" << argv[i] << "'. Known: " << Processor::vmNames() << "\n"; return 1; }
        }
        else { std::cerr << "Unknown argument: " << arg << '\n'; usage(argv[0]); return 1; }
    }
    if (file.empty()) { usage(argv[0]); return 1; }
    if (options.kitesPath.empty())
        options.kitesPath = EquivalenceChecker::findKites(std::filesystem::absolute(argv[0]).parent_path().string());

    const EquivalenceChecker::RunResult result = EquivalenceChecker::runOnKites(file, options);
    std::cout << "Kites (" << Processor::vmLabel(options.vm) << "): " << (result.ok ? "ran" : "failed: " + result.error) << '\n';
    if (!result.output.empty()) std::cout << "Output:\n" << result.output << '\n';
    for (int i = 0; i < 32; i++) {
        const auto it = result.registers.find("x" + std::to_string(i));
        if (it != result.registers.end() && it->second.find_first_not_of("0x") != std::string::npos)
            std::cout << "  " << EquivalenceChecker::abiName(it->first) << " (" << it->first << ") = " << it->second << '\n';
    }
    if (!json.empty()) {
        std::string body = JsonReport::run(result);
        body.insert(body.size() - 1, ",\"vm\":" + JsonReport::quote(options.vm));
        if (!writeFile(json, body + "\n")) { std::cerr << "Could not write " << json << '\n'; return 1; }
    }
    return result.ok ? 0 : 2;
}


int main(int argc, char* argv[]) {
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "--list-cpus" || ((arg == "--cpu" || arg == "--vm") && i + 1 < argc && std::string(argv[i + 1]) == "list")) {
            std::cout << Processor::listText();
            return 0;
        }
    }
    for (int i = 1; i < argc; i++)
        if (std::string(argv[i]) == "--kites-run") return kitesRun(argc, argv);
    if (argc < 3) { usage(argv[0]); return 1; }
    std::string jsonPath;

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
        else if (arg == "--json" && i + 1 < argc)    jsonPath = argv[++i];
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

    // --json: everything the run produced, written once at the end whatever happened.
    std::string jsonError, jsonEquivalence = "null", jsonSteps = "null", failedPass, failedCode;
    auto finish = [&](int status) {
        if (jsonPath.empty()) return status;
        const bool wrote = std::filesystem::exists(argv[2]) && status != 1 && failedPass.empty();
        std::string cyclesJson = "null";
        if (wrote) {
            const CycleEstimator::Estimate before = CycleEstimator::estimate(argv[1], cycleOptions);
            const CycleEstimator::Estimate after  = CycleEstimator::estimate(argv[2], cycleOptions);
            cyclesJson = "{\"before\":" + JsonReport::estimate(before) + ",\"after\":" + JsonReport::estimate(after) +
                         ",\"speedup\":" + std::to_string(CycleEstimator::speedup(before, after)) + "}";
        }
        const std::string body =
            "{\"ok\":" + std::string(status == 1 ? "false" : "true") + ",\"error\":" + JsonReport::quote(jsonError) +
            ",\"exitCode\":" + std::to_string(status) + ",\"cpu\":" + JsonReport::quote(options.processor) +
            ",\"input\":" + JsonReport::quote(readFile(argv[1])) +
            ",\"output\":" + JsonReport::quote(wrote ? readFile(argv[2]) : "") +
            ",\"cycles\":" + cyclesJson + ",\"equivalence\":" + jsonEquivalence + ",\"steps\":" + jsonSteps +
            ",\"failedPass\":" + JsonReport::quote(failedPass) + ",\"failedCode\":" + JsonReport::quote(failedCode) + "}\n";
        if (!writeFile(jsonPath, body)) { std::cerr << "Could not write " << jsonPath << '\n'; return 1; }
        return status;
    };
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
        jsonSteps = JsonReport::steps(result);
        jsonError = result.error;
        if (!result.failedCode.empty()) {
            const StepVerifier::Step& bad = result.steps.back();
            const std::string saved = std::string(argv[2]) + ".broken-" + bad.pass + "-r" +
                                      std::to_string(bad.round) + ".s";
            std::ofstream(saved, std::ios::binary) << result.failedCode;
            std::cout << (result.ran ? "Code after the non-equivalent pass saved to "
                                     : "Code from the failed verification saved to ")
                      << saved << " (" << argv[2] << " not written)\n";
            failedPass = bad.pass;
            failedCode = result.failedCode;
            jsonEquivalence = JsonReport::report(result.failure, checkOptions.vm);
            return finish(2);
        }
        if (!result.optimized) return finish(1);
        std::cout << "Wrote " << argv[2] << '\n';
        printCycles();
        return finish(result.ran ? 0 : 2);
    }

    try {
        std::string error;
        if (!PassManager::run(argv[1], argv[2], passes, options, &error)) {
            std::cerr << error << '\n';
            jsonError = error;
            return finish(1);
        }
        std::cout << "Wrote " << argv[2] << '\n';
        printCycles();
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        jsonError = e.what();
        return finish(1);
    }
    int status = 0;
    if (verify) {
        std::cout << "\n=== Equivalence check (Kites) ===\n";
        const EquivalenceChecker::Report report = EquivalenceChecker::check(argv[1], argv[2], checkOptions);
        std::cout << report.toText();
        jsonEquivalence = JsonReport::report(report, checkOptions.vm);
        if (!report.equivalent) status = 2;   // so scripts / CI can see the failure
    }
    return finish(status);
}
