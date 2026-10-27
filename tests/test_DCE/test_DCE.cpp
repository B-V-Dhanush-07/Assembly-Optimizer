#include <algorithm>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/BasicBlock.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/LivenessAnalysis.h"
#include "../../src/Elim_Dead_Code.h"
#include "../../src/AssemblyWriter.h"
#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

using RegSet = std::set<std::string>;
using InsList = std::vector<Instruction*>;

static int failures = 0;
static int warnings = 0;

static void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        ++failures;
    }
}

static std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

static std::string text(Instruction* i) {
    const std::string raw = i->getRawLine();
    return trim(raw.substr(0, raw.find('#')));
}

static std::string blockName(const BasicBlock* block) {
    std::string name = "B" + std::to_string(block->getId());
    if (!block->getLabels().empty()) {
        name += " (" + block->getLabels().front()->getName() + ")";
    }
    return name;
}

// Instructions this test treats as free of side effects. Written separately from the
// pass on purpose: an allow-list of plain register computations.
static bool isPure(Instruction* i) {
    static const std::set<std::string> pure = {
        "li", "mv", "lui", "auipc", "la", "neg", "not", "seqz", "snez", "sltz", "sgtz",
        "add", "addi", "sub", "and", "andi", "or", "ori", "xor", "xori",
        "sll", "slli", "srl", "srli", "sra", "srai", "slt", "slti", "sltu", "sltiu",
        "mul", "mulh", "mulhu", "mulhsu", "div", "divu", "rem", "remu",
        "addw", "addiw", "subw", "sllw", "slliw", "srlw", "srliw", "sraw", "sraiw", "mulw"
    };
    return pure.count(i->getMnemonic()) == 1 && !i->getNormalizedDestination().empty();
}

static std::string category(Instruction* i) {
    const std::string& m = i->getMnemonic();
    if (m == "sb" || m == "sh" || m == "sw" || m == "sd") return "store";
    if (m == "lb" || m == "lh" || m == "lw" || m == "ld" || m == "lbu" || m == "lhu" || m == "lwu") return "load";
    if (i->getIsCall()) return "call";
    if (i->getIsReturn() && m != "ecall") return "return";
    if (m == "ecall" || m == "ebreak") return "system";
    if (i->getIsJump()) return "jump/branch";
    return "other";
}

// ---------------------------------------------------------------------------
// Reference: dead-code elimination computed from scratch on COPIES of the blocks.
//   liveness = round-robin fixed point (no worklist), scanning instructions backwards;
//   then repeatedly drop the pure instructions whose result is dead, until none is left.
// ---------------------------------------------------------------------------
static std::map<const BasicBlock*, std::set<Instruction*>>
referenceDeadSet(const std::vector<BasicBlock*>& blocks, const LivenessAnalysis& helper) {
    std::map<const BasicBlock*, InsList> code;
    std::set<std::string> definedAnywhere;

    for (BasicBlock* b : blocks) {
        code[b] = b->getInstructions();
    }

    static const char* const exitLive[] = {"a0", "a1", "fa0", "fa1", "sp", "gp", "tp", "s0", "s1", "s2", "s3",
                                           "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11"};

    std::map<const BasicBlock*, std::set<Instruction*>> removed;

    bool changed = true;
    while (changed) {
        changed = false;

        definedAnywhere.clear();
        for (BasicBlock* b : blocks) {
            for (Instruction* i : code[b]) {
                const std::string d = i->getNormalizedDestination();
                if (!d.empty()) definedAnywhere.insert(d);
            }
        }

        // Liveness of the current copy.
        std::map<const BasicBlock*, RegSet> in, out;
        bool moving = true;
        while (moving) {
            moving = false;
            for (auto it = blocks.rbegin(); it != blocks.rend(); ++it) {
                BasicBlock* b = *it;
                RegSet o;
                for (const BasicBlock* s : b->getSuccessors()) o.insert(in[s].begin(), in[s].end());
                if (b->getSuccessors().empty()) {
                    for (const char* r : exitLive) {
                        if (definedAnywhere.count(r)) o.insert(r);
                    }
                }
                RegSet live = o;
                for (auto i = code[b].rbegin(); i != code[b].rend(); ++i) {
                    const std::string d = (*i)->getNormalizedDestination();
                    if (!d.empty()) live.erase(d);
                    for (const std::string& s : helper.effectiveSources(b, *i)) {
                        if (!s.empty()) live.insert(s);
                    }
                }
                if (live != in[b] || o != out[b]) {
                    in[b] = live;
                    out[b] = o;
                    moving = true;
                }
            }
        }

        // Drop every pure instruction whose result is dead (one backward sweep per block).
        for (BasicBlock* b : blocks) {
            RegSet live = out[b];
            InsList kept;
            for (auto i = code[b].rbegin(); i != code[b].rend(); ++i) {
                const std::string d = (*i)->getNormalizedDestination();
                if (!d.empty() && !live.count(d) && isPure(*i)) {
                    removed[b].insert(*i);
                    changed = true;
                    continue;
                }
                kept.push_back(*i);
                if (!d.empty()) live.erase(d);
                for (const std::string& s : helper.effectiveSources(b, *i)) {
                    if (!s.empty()) live.insert(s);
                }
            }
            std::reverse(kept.begin(), kept.end());
            code[b] = kept;
        }
    }

    return removed;
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_DCE/Assembly_DCE.s";
    const bool usingDefault = (argc <= 1);
    const std::string filePath = usingDefault ? defaultPath : argv[1];

    try {
        std::cout << "Input assembly: " << filePath << '\n';

        Parser parser;
        parser.parse(filePath);

        BasicBlockBuilder blockBuilder(parser.getLines());
        blockBuilder.build();

        ControlFlowGraph cfg(blockBuilder.getBlocks());
        cfg.build();

        const std::vector<BasicBlock*> blocks = cfg.getBlocks();

        // ---- snapshot before the pass ----
        std::map<const BasicBlock*, InsList> before;
        std::map<Instruction*, std::string> lineText;
        std::map<std::string, int> categoriesBefore;
        std::map<const BasicBlock*, std::vector<BasicBlock*>> succBefore, predBefore;
        std::map<const BasicBlock*, std::vector<Label*>> labelsBefore;
        size_t totalBefore = 0;

        for (BasicBlock* b : blocks) {
            before[b] = b->getInstructions();
            succBefore[b] = b->getSuccessors();
            predBefore[b] = b->getPredecessors();
            labelsBefore[b] = b->getLabels();
            for (Instruction* i : b->getInstructions()) {
                lineText[i] = text(i);
                ++categoriesBefore[category(i)];
                ++totalBefore;
            }
        }

        LivenessAnalysis liveness(cfg);
        liveness.run();

        std::map<const BasicBlock*, RegSet> inBefore, outBefore;
        for (BasicBlock* b : blocks) {
            inBefore[b] = RegSet(liveness.getIN(b).begin(), liveness.getIN(b).end());
            outBefore[b] = RegSet(liveness.getOUT(b).begin(), liveness.getOUT(b).end());
        }

        // ---- what a correct pass must remove ----
        const std::map<const BasicBlock*, std::set<Instruction*>> expected = referenceDeadSet(blocks, liveness);

        // ---- run the pass, capturing what it prints ----
        std::ostringstream captured;
        std::streambuf* oldBuffer = std::cout.rdbuf(captured.rdbuf());
        DeadCodeElimination(cfg, liveness).run();
        std::cout.rdbuf(oldBuffer);

        int printedRemovals = 0;
        {
            std::istringstream in(captured.str());
            std::string line;
            while (std::getline(in, line)) {
                if (line.find("[DCE] Removing dead instruction") != std::string::npos) ++printedRemovals;
            }
        }

        // ---- what it actually removed ----
        std::vector<std::string> removedText;
        size_t totalAfter = 0;
        std::map<std::string, int> categoriesAfter;

        std::cout << "\n========== DEAD CODE ELIMINATION TEST ==========\n";
        std::cout << "Basic blocks: " << blocks.size() << '\n';
        std::cout << "\nRemoved instructions:\n";

        for (BasicBlock* b : blocks) {
            const InsList& now = b->getInstructions();
            const std::set<Instruction*> nowSet(now.begin(), now.end());

            for (Instruction* i : before[b]) {
                if (!nowSet.count(i)) {
                    removedText.push_back("B" + std::to_string(b->getId()) + ": " + lineText[i]);
                    std::cout << "  B" << b->getId() << ": " << lineText[i] << '\n';
                }
            }

            totalAfter += now.size();
            for (Instruction* i : now) ++categoriesAfter[category(i)];
        }
        if (removedText.empty()) std::cout << "  -\n";

        std::cout << "\nInstructions: " << totalBefore << " -> " << totalAfter << '\n';

        // 1. Exactly the instructions the reference says are dead.
        size_t expectedCount = 0;
        for (BasicBlock* b : blocks) {
            const InsList& now = b->getInstructions();
            const std::set<Instruction*> nowSet(now.begin(), now.end());
            auto exp = expected.find(b);

            for (Instruction* i : before[b]) {
                const bool shouldGo = exp != expected.end() && exp->second.count(i) == 1;
                if (shouldGo) ++expectedCount;

                if (shouldGo && nowSet.count(i)) {
                    // A faint (self-feeding) value is the one thing liveness cannot find; anything else is a bug.
                    check(false, blockName(b) + ": `" + lineText[i] + "` is dead but was kept");
                }
                if (!shouldGo && !nowSet.count(i)) {
                    check(false, blockName(b) + ": `" + lineText[i] + "` was removed but is needed");
                }
            }
        }
        check(totalBefore - totalAfter == expectedCount, "removed " + std::to_string(totalBefore - totalAfter) +
              " instructions, the reference removes " + std::to_string(expectedCount));
        check(printedRemovals == static_cast<int>(totalBefore - totalAfter),
              "the pass printed " + std::to_string(printedRemovals) + " removals but removed " +
              std::to_string(totalBefore - totalAfter));

        // 2. Everything removed was side-effect free; nothing else about the program changed.
        for (BasicBlock* b : blocks) {
            const InsList& now = b->getInstructions();
            const std::set<Instruction*> nowSet(now.begin(), now.end());

            for (Instruction* i : before[b]) {
                if (!nowSet.count(i)) {
                    check(isPure(i), blockName(b) + ": removed `" + lineText[i] + "`, which may have a side effect");
                }
            }

            // The survivors keep their relative order.
            InsList expectedOrder;
            for (Instruction* i : before[b]) {
                if (nowSet.count(i)) expectedOrder.push_back(i);
            }
            check(now == expectedOrder, blockName(b) + ": remaining instructions changed order");

            check(b->getLabels() == labelsBefore[b], blockName(b) + ": labels changed");
            check(b->getSuccessors() == succBefore[b], blockName(b) + ": successors changed");
            check(b->getPredecessors() == predBefore[b], blockName(b) + ": predecessors changed");
        }
        check(cfg.getBlocks().size() == blocks.size(), "the number of basic blocks must not change");

        for (const char* cat : {"store", "load", "call", "return", "system", "jump/branch"}) {
            check(categoriesBefore[cat] == categoriesAfter[cat],
                  std::string("the number of ") + cat + " instructions changed");
        }

        // 3. Fixed point: nothing pure with a dead result is left, and liveness only shrank.
        liveness.run();

        for (BasicBlock* b : blocks) {
            RegSet live(liveness.getOUT(b).begin(), liveness.getOUT(b).end());
            const InsList& now = b->getInstructions();

            for (auto i = now.rbegin(); i != now.rend(); ++i) {
                const std::string d = (*i)->getNormalizedDestination();
                if (!d.empty() && !live.count(d) && isPure(*i)) {
                    // Faint variables are reported as a warning, see below.
                    std::cout << "WARNING: " << blockName(b) << ": `" << text(*i)
                              << "` has a dead result but was kept\n";
                    ++warnings;
                }
                if (!d.empty()) live.erase(d);
                for (const std::string& s : liveness.effectiveSources(b, *i)) {
                    if (!s.empty()) live.insert(s);
                }
            }

            const RegSet inNow(liveness.getIN(b).begin(), liveness.getIN(b).end());
            const RegSet outNow(liveness.getOUT(b).begin(), liveness.getOUT(b).end());
            check(std::includes(inBefore[b].begin(), inBefore[b].end(), inNow.begin(), inNow.end()),
                  blockName(b) + ": removing dead code made a register live-in that was not before");
            check(std::includes(outBefore[b].begin(), outBefore[b].end(), outNow.begin(), outNow.end()),
                  blockName(b) + ": removing dead code made a register live-out that was not before");
        }

        // 4. A second run removes nothing.
        {
            std::ostringstream sink;
            std::streambuf* saved = std::cout.rdbuf(sink.rdbuf());
            DeadCodeElimination(cfg, liveness).run();
            std::cout.rdbuf(saved);

            size_t again = 0;
            for (BasicBlock* b : blocks) again += b->getInstructions().size();
            check(again == totalAfter, "a second run removed more instructions");
        }

        // 5. End to end: write the program and read it back.
        {
            const std::filesystem::path outPath = std::filesystem::temp_directory_path() / "dce_test_output.s";

            AssemblyWriter::Options options;
            options.header = "# Optimized by Assembly-Optimizer";
            AssemblyWriter writer(parser, cfg, options);

            std::string error;
            check(writer.writeToFile(outPath.string(), &error), "could not write the output: " + error);

            Parser outParser;
            outParser.parse(outPath.string());

            size_t written = 0;
            for (const AssemblyLine* line : outParser.getLines()) {
                if (dynamic_cast<const Instruction*>(line) != nullptr) ++written;
            }

            std::cout << "Instructions in the written file: " << written << '\n';
            check(written == totalAfter, "the written file has " + std::to_string(written) +
                  " instructions, expected " + std::to_string(totalAfter));

            std::error_code ignored;
            std::filesystem::remove(outPath, ignored);
        }

        // 6. Fixed expected result for the default input.
        if (usingDefault) {
            std::vector<std::string> wanted = {
                "B0: li   t0, 5", "B0: addi t1, t0, 1", "B0: slli t2, t1, 2", "B0: li   t3, 1",
                "B3: mul  t6, t0, t0", "B1: li   t1, 3", "B5: li   t0, 1"
            };
            std::sort(wanted.begin(), wanted.end());
            std::vector<std::string> got = removedText;
            std::sort(got.begin(), got.end());

            check(got == wanted, "default input: expected exactly the 7 instructions listed in the file header to be removed");

            // These must survive.
            std::set<std::string> survivors;
            for (BasicBlock* b : blocks) {
                for (Instruction* i : b->getInstructions()) survivors.insert(text(i));
            }
            for (const char* keep : {"li   s1, 10", "li   t3, 2", "li   t4, 7", "sw   t4, 0(sp)", "lw   t5, 0(sp)",
                                     "li   t1, 8", "sw   t1, 4(sp)", "li   a0, 3", "call double", "li   a7, 93",
                                     "ecall", "slli a0, a0, 1", "ret"}) {
                check(survivors.count(keep) == 1, std::string("default input: `") + keep + "` must be kept");
            }

            std::cout << "Expected removal list checked for the default input.\n";
        }

        std::cout << '\n';
        if (failures == 0) {
            std::cout << "All dead-code-elimination checks passed";
            if (warnings > 0) std::cout << " (" << warnings << " warning(s))";
            std::cout << ".\n";
        } else {
            std::cerr << failures << " dead-code-elimination check(s) failed.\n";
        }
        std::cout << "\n====== DEAD CODE ELIMINATION TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "Dead code elimination test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
