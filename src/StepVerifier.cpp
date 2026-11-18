#include "StepVerifier.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>

namespace StepVerifier {

Result run(const std::string& inputPath, const std::string& outputPath,
           const std::set<std::string>& passes,
           PassManager::Options passOptions,
           const EquivalenceChecker::Options& checkOptions) {
    Result result;
    result.vm = checkOptions.vm;

    const EquivalenceChecker::RunResult original = EquivalenceChecker::runOnKites(inputPath, checkOptions);
    result.ran = original.ok;
    if (!original.ok) {
        // Cannot check anything, but still produce the output like a normal run.
        result.error = "Could not check: the ORIGINAL program failed on Kites - " + original.error;
        std::string err;
        passOptions.afterPass = nullptr;
        result.optimized = PassManager::run(inputPath, outputPath, passes, passOptions, &err);
        if (!result.optimized) result.error += "\n" + err;
        return result;
    }

    passOptions.afterPass = [&](const std::string& pass, int round, const std::string& codePath) {
        const EquivalenceChecker::Report report = EquivalenceChecker::compare(original, codePath, checkOptions);
        Step step;
        step.round = round;
        step.pass = pass;
        step.equivalent = report.equivalent;
        step.summary = report.summary;
        result.steps.push_back(step);
        std::cout << "  [check] round " << round << ", after " << pass << ": "
                  << (!report.ran ? "could not check" :
                      (report.equivalent ? "equivalent" : "NOT equivalent")) << '\n';
        if (report.equivalent) return true;
        if (!report.ran) {
            // A simulator/assembler failure is inconclusive, not evidence of a
            // wrong optimization. Propagate the distinct status to GUI and CLI.
            result.ran = false;
            result.error = report.summary;
        }
        result.failure = report;
        std::ifstream in(codePath, std::ios::binary);
        result.failedCode.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return false;   // stop: this pass broke it
    };

    std::string err;
    result.optimized = PassManager::run(inputPath, outputPath, passes, passOptions, &err);
    result.equivalent = result.optimized &&
                        std::all_of(result.steps.begin(), result.steps.end(), [](const Step& s) { return s.equivalent; });
    if (!result.optimized && result.failedCode.empty()) result.error = err;   // a real optimizer error
    return result;
}

std::string Result::toText() const {
    std::ostringstream out;
    if (!ran) {
        out << error << '\n';
        if (!steps.empty())
            out << "  Could not verify after pass '" << steps.back().pass
                << "' in round " << steps.back().round << '\n';
        return out.str();
    }
    if (!error.empty()) {
        out << "Optimizer error: " << error << '\n';
        return out.str();
    }
    if (equivalent) {
        out << "EQUIVALENT after every pass: " << steps.size() << " step(s) that changed the code, each one "
               "matched the original on Kites (" << vm << ")\n";
    }
    for (const Step& s : steps)
        out << "  round " << s.round << "  " << s.pass << std::string(s.pass.size() < 8 ? 8 - s.pass.size() : 1, ' ')
            << (s.equivalent ? "ok" : "NOT equivalent") << '\n';
    if (steps.empty()) out << "  (no pass changed the code)\n";
    if (!failedCode.empty()) {
        const Step& bad = steps.back();
        out << "\nNOT equivalent after pass '" << bad.pass << "' in round " << bad.round << ":\n"
            << failure.toText();
    }
    return out.str();
}

}
