#include "Optimizer.h"

#include <iostream>
#include <sstream>
#include <stdexcept>

#include "../src/PassManager.h"


namespace Optimizer {

const std::vector<PassInfo>& passes() {
    static const std::vector<PassInfo> list = {
        {"unreach", "Unreachable code",        "Remove code that can never be reached",                        true},
        {"cpf",     "Constant prop. & folding", "Replace values known at compile time and fold the arithmetic", true},
        {"cp",      "Copy propagation",        "Use the original register instead of a copy of it",            true},
        {"ecs",     "Common subexpressions",   "Reuse a result instead of computing the same thing again",     true},
        {"po",      "Peephole",                "Small local clean-ups (nop, mv x,x, addi x,x,0 ...)",          true},
        {"dce",     "Dead code",               "Remove instructions whose result is never used",               true},
        {"licm",    "Loop-invariant motion",   "Move loop-invariant computations out of loops",                true},
        {"lu",      "Loop unrolling",          "Unroll loops with a fixed trip count",                         true},
        {"sched",   "Scheduling",              "Reorder instructions in each basic block to hide latency on the target processor", true},
        {"schedx",  "Scheduling across branches", "sched + hoist safe instructions above a branch (not in 'all')", false},
    };
    return list;
}

std::set<std::string> allPasses() {
    std::set<std::string> s;
    for (const PassInfo& p : passes()) {
        if (p.inAll) s.insert(p.key);
    }
    return s;
}

std::set<std::string> parsePassList(const std::string& list, std::vector<std::string>* unknown) {
    std::set<std::string> result;
    if (list == "all") return allPasses();

    std::set<std::string> valid;
    for (const PassInfo& p : passes()) valid.insert(p.key);

    std::stringstream ss(list);
    std::string item;
    while (std::getline(ss, item, ',')) {
        if (item.empty()) continue;
        if (valid.count(item)) result.insert(item);
        else if (unknown) unknown->push_back(item);
    }
    return result;
}

namespace {
class CoutCapture {
    std::ostringstream buffer;
    std::streambuf* old;
public:
    CoutCapture() : old(std::cout.rdbuf(buffer.rdbuf())) {}
    ~CoutCapture() { std::cout.rdbuf(old); }
    std::string str() const { return buffer.str(); }
};
}

Result run(const std::string& inputPath,const std::string& outputPath,const std::set<std::string>& passSet,
           const std::string& processor) {
    Result result;
    CoutCapture capture;
    try {
        ::PassManager::Options options;
        options.header = "# Optimized by RISC-V Assembly Optimizer";
        options.processor = processor;

        std::string error;
        if (!::PassManager::run(inputPath, outputPath, passSet, options, &error)) {
            result.error = error;
            result.log = capture.str();
            return result;
        }
        result.ok = true;
    }
    catch (const std::exception& e) {
        result.error = e.what();
    }
    result.log = capture.str();
    return result;
}
}