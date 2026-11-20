#include "CycleEstimator.h"

#include "AssemblyLines/Label.h"
#include "BasicBlockBuilder.h"
#include "ControlFlowGraph.h"
#include "DominanceBuilder.h"
#include "Loop_Unrolling.h"
#include "Natural_Loopdetection.h"
#include "Instruction_Scheduling.h"
#include "Parser.h"
#include "Processor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <exception>
#include <map>
#include <set>
#include <sstream>

namespace CycleEstimator {

namespace {

constexpr int    kBranchPenalty = 2;      // flush of a taken branch / jump in a 5-stage pipeline
constexpr int    kPipelineFill  = 4;      // cycles before the first instruction completes
constexpr double kMaxRuns       = 1e12;   // cap for deep nesting / recursion

bool isConditional(const Instruction* in) {
    static const std::set<std::string> branches = {
        "beq", "bne", "blt", "bge", "bltu", "bgeu", "beqz", "bnez", "blez", "bgez", "bltz", "bgtz",
        "bgt", "ble", "bgtu", "bleu", "c.beqz", "c.bnez"};
    return branches.count(in->getMnemonic()) != 0;
}

bool isCall(const Instruction* in) {
    const std::string& m = in->getMnemonic();
    return in->getIsCall() || m == "call";
}

bool endsInReturn(const BasicBlock* b) {
    return !b->getInstructions().empty() && b->getInstructions().back()->getIsReturn();
}

const Instruction* terminator(const BasicBlock* b) {
    if (b->getInstructions().empty()) return nullptr;
    const Instruction* last = b->getInstructions().back();
    return (last->getIsJump() || last->getIsReturn() || isConditional(last)) ? last : nullptr;
}

}

Estimate estimate(const std::string& asmPath, const Options& options) {
    Estimate e;
    e.loopIterations = std::max(1, options.loopIterations);
    e.clockMHz = options.clockMHz > 0 ? options.clockMHz : 100.0;

    const Processor::Model* cpu = Processor::find(options.processor);
    if (!cpu) { e.error = "unknown processor '" + options.processor + "'"; return e; }
    e.processor  = Processor::describe(*cpu);
    const Instruction_Scheduling::Latencies latencies = Processor::latencies(*cpu);

    try {
        Parser parser;
        parser.parse(asmPath);
        BasicBlockBuilder builder(parser.getLines());
        builder.build();
        ControlFlowGraph cfg(builder.getBlocks());
        cfg.build();

        const std::vector<BasicBlock*>& blocks = cfg.getBlocks();
        const int n = static_cast<int>(blocks.size());
        std::map<const BasicBlock*, int> index;
        for (int i = 0; i < n; ++i) index[blocks[i]] = i;

        // ---- loops: a branch / jump back to an earlier (or the same) block
        std::map<int, int> loopEnd;   // header index -> last index of the loop body
        for (int i = 0; i < n; ++i) {
            const Instruction* t = terminator(blocks[i]);
            if (!t || isCall(t) || t->getIsReturn()) continue;
            for (BasicBlock* s : blocks[i]->getSuccessors()) {
                const int h = index[s];
                if (h <= i) loopEnd[h] = std::max(loopEnd.count(h) ? loopEnd[h] : h, i);
            }
        }
        e.loops = static_cast<int>(loopEnd.size());

        // exact trip counts where the unroller can work them out (li a0, N ... addi a0, a0, -1; bnez)
        std::map<int, double> trips;   // header index -> runs per entry
        {
            DominanceBuilder dominance(cfg);
            dominance.build();
            Natural_Loopdetection detector(cfg, dominance.getDominances());
            detector.detect();
            const Loop_Unrolling unroller(cfg);
            for (const NaturalLoop& loop : detector.getLoops()) {
                const long long count = unroller.tripCount(loop);
                if (count > 0 && index.count(loop.header)) trips[index[loop.header]] = static_cast<double>(count);
            }
        }
        e.knownTripCounts = static_cast<int>(trips.size());

        // runs factor of every block: product over the loops it sits in
        std::vector<int> depth(n, 0);
        std::vector<double> factor(n, 1.0);
        for (const auto& loop : loopEnd) {
            const double times = trips.count(loop.first) ? trips[loop.first] : static_cast<double>(e.loopIterations);
            for (int i = loop.first; i <= loop.second; ++i) {
                ++depth[i];
                factor[i] = std::min(kMaxRuns, factor[i] * times);
            }
        }
        auto tripsOf = [&](int header) {
            return trips.count(header) ? trips[header] : static_cast<double>(e.loopIterations);
        };

        // ---- functions: entry + every call target, walked without call / return edges
        std::map<std::string, int> labelBlock;
        for (int i = 0; i < n; ++i)
            for (const Label* l : blocks[i]->getLabels()) labelBlock[l->getName()] = i;
        std::vector<int> entries;
        if (cfg.getEntry()) entries.push_back(index[cfg.getEntry()]);
        for (BasicBlock* b : blocks)
            for (Instruction* in : b->getInstructions())
                if (isCall(in) && labelBlock.count(in->getJumpTarget())) {
                    const int target = labelBlock[in->getJumpTarget()];
                    if (std::find(entries.begin(), entries.end(), target) == entries.end()) entries.push_back(target);
                }
        std::vector<int> function(n, -1);   // index into 'entries'
        for (int f = 0; f < static_cast<int>(entries.size()); ++f) {
            std::deque<int> work{entries[f]};
            while (!work.empty()) {
                const int i = work.front();
                work.pop_front();
                if (function[i] != -1) continue;
                function[i] = f;
                if (endsInReturn(blocks[i])) continue;
                const Instruction* t = terminator(blocks[i]);
                if (t && isCall(t)) { if (i + 1 < n) work.push_back(i + 1); continue; }
                for (BasicBlock* s : blocks[i]->getSuccessors()) work.push_back(index[s]);
            }
        }

        // ---- how often each function runs: the sum over its call sites (a few rounds for chains)
        auto loopFactor = [&](int i) { return factor[static_cast<size_t>(i)]; };
        std::vector<double> calls(entries.size(), 0.0);
        if (!entries.empty()) calls[0] = 1.0;
        for (int round = 0; round < 12; ++round) {
            std::vector<double> next(entries.size(), 0.0);
            if (!entries.empty()) next[0] = 1.0;
            for (int i = 0; i < n; ++i) {
                if (function[i] < 0) continue;
                for (Instruction* in : blocks[i]->getInstructions()) {
                    if (!isCall(in) || !labelBlock.count(in->getJumpTarget())) continue;
                    const auto it = std::find(entries.begin(), entries.end(), labelBlock[in->getJumpTarget()]);
                    const size_t f = static_cast<size_t>(it - entries.begin());
                    if (f == 0) continue;   // a call back into the entry function: ignore
                    next[f] = std::min(kMaxRuns, next[f] + calls[static_cast<size_t>(function[i])] * loopFactor(i));
                }
            }
            if (next == calls) break;
            calls = next;
        }

        // ---- time every block
        for (int i = 0; i < n; ++i) {
            const BasicBlock* b = blocks[i];
            Block row;
            row.id = b->getId();
            row.name = b->getLabels().empty() ? "block " + std::to_string(b->getId()) : b->getLabels().front()->getName();
            row.instructions = static_cast<int>(b->getInstructions().size());
            row.loopDepth = depth[i];
            row.runs = function[i] < 0 ? 0.0 : std::min(kMaxRuns, calls[static_cast<size_t>(function[i])] * loopFactor(i));

            const Instruction_Scheduling::SequenceTiming t =
                Instruction_Scheduling::timeSequence(b->getInstructions(), latencies);
            row.stalls = t.stalls;
            for (Instruction* in : b->getInstructions()) if (in->getMnemonic() == "nop" || in->getMnemonic() == "c.nop") ++e.nops;

            row.cycles = row.runs * (row.instructions + row.stalls);
            e.staticInstructions += row.instructions;
            e.executed += row.runs * row.instructions;
            e.stallCycles += row.runs * row.stalls;

            // taken branches / jumps
            const Instruction* term = terminator(b);
            if (term && row.runs > 0) {
                double taken = 0;
                if (!isConditional(term)) {
                    taken = row.runs;                                  // j, jal, call, ret, jr ...
                } else {
                    int header = -1;
                    for (BasicBlock* s : b->getSuccessors()) if (index[s] <= i) header = index[s];
                    // a back branch is taken every iteration except the last
                    taken = header >= 0 ? row.runs * (tripsOf(header) - 1) / tripsOf(header) : row.runs * 0.5;
                }
                e.branchPenalty += taken * kBranchPenalty;
            }
            e.blocks.push_back(row);
        }
        e.fill = e.executed > 0 ? kPipelineFill : 0;
        e.cycles = e.executed + e.stallCycles + e.branchPenalty + e.fill;
        e.cpi = e.executed > 0 ? e.cycles / e.executed : 0;
        e.microseconds = e.cycles / e.clockMHz;
        e.ok = true;
    }
    catch (const std::exception& ex) {
        e.error = ex.what();
    }
    return e;
}

std::string formatCount(double value) {
    const long long v = std::llround(value);
    std::string digits = std::to_string(v < 0 ? -v : v), out;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return (v < 0 ? "-" : "") + out;
}

std::string formatTime(double us) {
    char buf[64];
    if (us < 1.0)         std::snprintf(buf, sizeof buf, "%.1f ns", us * 1000.0);
    else if (us < 1000.0) std::snprintf(buf, sizeof buf, "%.2f us", us);
    else if (us < 1e6)    std::snprintf(buf, sizeof buf, "%.2f ms", us / 1000.0);
    else                  std::snprintf(buf, sizeof buf, "%.2f s", us / 1e6);
    return buf;
}

double speedup(const Estimate& before, const Estimate& after) {
    return after.cycles > 0 ? before.cycles / after.cycles : 0.0;
}

std::string compareText(const Estimate& b, const Estimate& a) {
    std::ostringstream out;
    if (!b.ok || !a.ok) {
        out << "Cycle estimate failed: " << (!b.ok ? b.error : a.error) << '\n';
        return out.str();
    }
    char line[160];
    auto row = [&](const char* name, double before, double after, bool percent) {
        const double diff = after - before;
        std::string change = (diff > 0 ? "+" : "") + formatCount(diff);
        if (percent && before > 0 && std::llround(diff) != 0) {
            char p[32];
            std::snprintf(p, sizeof p, "  (%+.1f%%)", 100.0 * diff / before);
            change += p;
        }
        std::snprintf(line, sizeof line, "  %-26s %12s %12s   %s\n", name, formatCount(before).c_str(),
                      formatCount(after).c_str(), std::llround(diff) == 0 ? "-" : change.c_str());
        out << line;
    };

    out << "=== Cycle estimate: " << a.processor << " ===\n";
    std::snprintf(line, sizeof line, "  %-26s %12s %12s   %s\n", "", "before", "after", "change");
    out << line;
    row("Instructions (in file)", b.staticInstructions, a.staticInstructions, true);
    row("Executed instructions", b.executed, a.executed, true);
    row("Stall cycles", b.stallCycles, a.stallCycles, true);
    row("Branch/jump penalty", b.branchPenalty, a.branchPenalty, true);
    row("Pipeline fill", b.fill, a.fill, false);
    row("Total cycles", b.cycles, a.cycles, true);
    std::snprintf(line, sizeof line, "  %-26s %12.2f %12.2f\n", "CPI (cycles/instruction)", b.cpi, a.cpi);
    out << line;
    char clock[48];
    std::snprintf(clock, sizeof clock, "Time @ %g MHz", a.clockMHz);
    std::snprintf(line, sizeof line, "  %-26s %12s %12s   %.2fx %s\n", clock, formatTime(b.microseconds).c_str(),
                  formatTime(a.microseconds).c_str(), speedup(b, a) >= 1 ? speedup(b, a) : 1.0 / speedup(b, a),
                  speedup(b, a) >= 1 ? "faster" : "slower");
    out << line;
    out << "  How: blocks timed on an in-order pipeline with the scheduler's latencies; loops x their trip count "
           "(exact for " << b.knownTripCounts << "/" << b.loops << " loops before, " << a.knownTripCounts << "/" << a.loops
        << " after, else x" << a.loopIterations << "); functions x their call sites; other branches taken 50%; "
           "taken branch/jump = " << kBranchPenalty << "-cycle flush. A static estimate, not a simulation.\n";
    return out.str();
}

}
