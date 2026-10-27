#include <algorithm>
#include <cctype>
#include <exception>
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
#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

using RegSet = std::set<std::string>;

static int failures = 0;

static void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        ++failures;
    }
}

static std::string blockName(const BasicBlock* block) {
    std::string name = "B" + std::to_string(block->getId());
    if (!block->getLabels().empty()) {
        name += " (" + block->getLabels().front()->getName() + ")";
    }
    return name;
}

static RegSet toSet(const std::unordered_set<std::string>& s) {
    return RegSet(s.begin(), s.end());
}

static std::string show(const RegSet& s) {
    std::string t = "{";
    bool first = true;
    for (const std::string& r : s) {
        t += (first ? " " : ", ") + r;
        first = false;
    }
    return t + (s.empty() ? "}" : " }");
}

static RegSet parseSet(const std::string& text) {
    RegSet out;
    std::istringstream in(text);
    std::string token;
    while (in >> token) {
        if (token == "-") continue;
        const size_t dash = token.find('-');
        // "a3-a6" expands to a3 a4 a5 a6
        if (dash != std::string::npos) {
            const std::string prefix = token.substr(0, 1);
            const int lo = token[1] - '0';
            const int hi = token[dash + 2] - '0';
            for (int i = lo; i <= hi; ++i) out.insert(prefix + std::to_string(i));
        } else {
            out.insert(token);
        }
    }
    return out;
}

static std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

static bool isNumericName(const std::string& r) {
    return r.size() > 1 && (r[0] == 'x' || r[0] == 'f') &&
           std::all_of(r.begin() + 1, r.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
}

// ---------------------------------------------------------------------------
// Oracle: liveness computed a different way from the code under test.
//   * per INSTRUCTION, scanning each block backwards:  live = (live - def) + uses
//   * plain round-robin iteration until nothing changes (no worklist, no DFS order)
// ---------------------------------------------------------------------------
struct Oracle {
    std::map<const BasicBlock*, RegSet> use, def, in, out;
    std::set<std::string> definedAnywhere;
};

static Oracle runOracle(const std::vector<BasicBlock*>& blocks, const LivenessAnalysis& liveness) {
    Oracle o;

    for (BasicBlock* block : blocks) {
        for (Instruction* instruction : block->getInstructions()) {
            const std::string d = instruction->getNormalizedDestination();
            if (!d.empty()) {
                o.definedAnywhere.insert(d);
            }
        }
    }

    // USE = read before written in the block; DEF = written anywhere in the block.
    for (BasicBlock* block : blocks) {
        o.use[block];
        o.def[block];
        for (Instruction* instruction : block->getInstructions()) {
            for (const std::string& s : liveness.effectiveSources(block, instruction)) {
                if (!s.empty() && !o.def[block].count(s)) {
                    o.use[block].insert(s);
                }
            }
            const std::string d = instruction->getNormalizedDestination();
            if (!d.empty()) {
                o.def[block].insert(d);
            }
        }
        o.in[block];
        o.out[block];
    }

    static const char* const exitLive[] = {"a0", "a1", "fa0", "fa1", "sp", "gp", "tp", "s0", "s1", "s2", "s3",
                                           "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11"};

    bool changed = true;
    while (changed) {
        changed = false;

        for (auto it = blocks.rbegin(); it != blocks.rend(); ++it) {
            BasicBlock* block = *it;

            RegSet out;
            for (const BasicBlock* s : block->getSuccessors()) {
                out.insert(o.in[s].begin(), o.in[s].end());
            }
            if (block->getSuccessors().empty()) {
                for (const char* r : exitLive) {
                    if (o.definedAnywhere.count(r)) out.insert(r);
                }
            }

            // Walk the instructions backwards.
            RegSet live = out;
            const std::vector<Instruction*>& ins = block->getInstructions();
            for (auto i = ins.rbegin(); i != ins.rend(); ++i) {
                const std::string d = (*i)->getNormalizedDestination();
                if (!d.empty()) live.erase(d);
                for (const std::string& s : liveness.effectiveSources(block, *i)) {
                    if (!s.empty()) live.insert(s);
                }
            }

            if (live != o.in[block] || out != o.out[block]) {
                o.in[block] = live;
                o.out[block] = out;
                changed = true;
            }
        }
    }

    return o;
}

static std::set<const BasicBlock*> reachableFrom(const BasicBlock* entry) {
    std::set<const BasicBlock*> seen{entry};
    std::vector<const BasicBlock*> work{entry};
    while (!work.empty()) {
        const BasicBlock* b = work.back();
        work.pop_back();
        for (const BasicBlock* s : b->getSuccessors()) {
            if (seen.insert(s).second) work.push_back(s);
        }
    }
    return seen;
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_LA/Assembly_LA.s";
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

        const std::vector<BasicBlock*>& blocks = cfg.getBlocks();
        const std::set<const BasicBlock*> reachable = reachableFrom(cfg.getEntry());

        LivenessAnalysis liveness(cfg);
        liveness.run();

        const Oracle oracle = runOracle(blocks, liveness);

        std::cout << "\n========== LIVENESS TEST ==========\n";
        std::cout << "Basic blocks: " << blocks.size() << "   reachable: " << reachable.size() << '\n';

        // 1. Print every block.
        for (BasicBlock* block : blocks) {
            std::cout << '\n' << blockName(block) << (reachable.count(block) ? "" : "   (unreachable)") << '\n';
            std::cout << "  USE " << show(toSet(liveness.getUSE(block))) << '\n';
            std::cout << "  DEF " << show(toSet(liveness.getDEF(block))) << '\n';
            std::cout << "  IN  " << show(toSet(liveness.getIN(block))) << '\n';
            std::cout << "  OUT " << show(toSet(liveness.getOUT(block))) << '\n';
        }

        // 2. Compare with the oracle and check the data-flow equations.
        for (BasicBlock* block : blocks) {
            const std::string name = blockName(block);
            const RegSet use = toSet(liveness.getUSE(block));
            const RegSet def = toSet(liveness.getDEF(block));
            const RegSet in = toSet(liveness.getIN(block));
            const RegSet out = toSet(liveness.getOUT(block));

            check(use == oracle.use.at(block), name + ": USE is " + show(use) + " but should be " + show(oracle.use.at(block)));
            check(def == oracle.def.at(block), name + ": DEF is " + show(def) + " but should be " + show(oracle.def.at(block)));
            check(in == oracle.in.at(block), name + ": IN is " + show(in) + " but should be " + show(oracle.in.at(block)));
            check(out == oracle.out.at(block), name + ": OUT is " + show(out) + " but should be " + show(oracle.out.at(block)));

            // IN = USE + (OUT - DEF)
            RegSet equation = use;
            for (const std::string& r : out) {
                if (!def.count(r)) equation.insert(r);
            }
            check(in == equation, name + ": IN must equal USE + (OUT - DEF)");

            // OUT = union of IN of the successors (exit blocks get the exit-live registers instead).
            if (!block->getSuccessors().empty()) {
                RegSet unionIn;
                for (BasicBlock* s : block->getSuccessors()) {
                    const RegSet sin = toSet(liveness.getIN(s));
                    unionIn.insert(sin.begin(), sin.end());
                }
                check(out == unionIn, name + ": OUT must be the union of the successors' IN");
            }

            // Sets hold ABI names only, never the zero register.
            for (const RegSet* s : {&use, &def, &in, &out}) {
                check(s->count("zero") == 0, name + ": the zero register must never appear");
                for (const std::string& r : *s) {
                    check(!isNumericName(r), name + ": register " + r + " is not normalised to its ABI name");
                }
            }
        }

        // 3. Running the analysis twice gives the same answer.
        {
            LivenessAnalysis again(cfg);
            again.run();
            again.run();
            for (BasicBlock* block : blocks) {
                check(toSet(again.getIN(block)) == toSet(liveness.getIN(block)) &&
                      toSet(again.getOUT(block)) == toSet(liveness.getOUT(block)),
                      blockName(block) + ": a second run gave different sets");
            }
        }

        // 4. Dead definitions found with the analysis: written, but not live afterwards.
        std::vector<std::string> deadDefs;
        for (BasicBlock* block : blocks) {
            RegSet live = toSet(liveness.getOUT(block));
            const std::vector<Instruction*>& ins = block->getInstructions();

            for (auto i = ins.rbegin(); i != ins.rend(); ++i) {
                const std::string d = (*i)->getNormalizedDestination();
                if (!d.empty() && !live.count(d)) {
                    deadDefs.push_back("B" + std::to_string(block->getId()) + ": " + trim((*i)->getRawLine().substr(0, (*i)->getRawLine().find('#'))));
                }
                if (!d.empty()) live.erase(d);
                for (const std::string& s : liveness.effectiveSources(block, *i)) {
                    if (!s.empty()) live.insert(s);
                }
            }
        }
        std::sort(deadDefs.begin(), deadDefs.end());

        std::cout << "\nDead definitions:\n";
        for (const std::string& d : deadDefs) std::cout << "  " << d << '\n';
        if (deadDefs.empty()) std::cout << "  -\n";

        // 5. A CFG problem that silently breaks liveness: a block after an external call has no way in.
        for (size_t i = 0; i + 1 < blocks.size(); ++i) {
            const std::vector<Instruction*>& ins = blocks[i]->getInstructions();
            if (!ins.empty() && ins.back()->getIsCall() && blocks[i]->getSuccessors().empty() &&
                blocks[i + 1]->getPredecessors().empty()) {
                check(false, blockName(blocks[i]) + " ends in `" + trim(ins.back()->getRawLine()) +
                             "` whose callee is not in the file: the CFG gives it no successor, so " +
                             blockName(blocks[i + 1]) + " looks unreachable and liveness stops at the call "
                             "(CFG defect, not a liveness defect)");
            }
        }

        // 6. Hand-derived table for the default input.
        if (usingDefault) {
            struct Row { int id; const char* use; const char* def; const char* in; const char* out; };
            const std::vector<Row> table = {
                {0, "-",               "s1 t0 t1 t2 t3", "a3-a6",                      "a3-a6 s1 t0 t1 t3"},
                {1, "t0 t1",           "t0 t1",          "a3-a6 s1 t0 t1 t3",          "a3-a6 s1 t0 t1 t3"},
                {2, "t0",              "a0 ra",          "a3-a6 s1 t0 t3",             "a0 a3-a6 ra s1 t3"},
                {3, "a0",              "-",              "a0 a3-a6 s1 t3",             "a0 a3-a6 s1 t3"},
                {4, "-",               "a1 t3",          "a0 a3-a6 s1",                "a0 a1 a3-a6 s1 t3"},
                {5, "-",               "a1",             "a0 a3-a6 s1 t3",             "a0 a1 a3-a6 s1 t3"},
                {6, "a0 a1 a3-a6 t3",  "a0 a2 a7 t4",    "a0 a1 a3-a6 s1 t3",          "a0 a1 s1"},
                {7, "s2 t6",           "t5",             "a0 a1 a3-a6 s1 s2 t3 t6",    "a0 a1 a3-a6 s1 t3"},
                {8, "a0 ra",           "a0",             "a0 a3-a6 ra s1 t3",          "a0 a3-a6 s1 t3"},
            };

            check(blocks.size() == table.size(), "default input: expected 9 basic blocks");

            for (const Row& row : table) {
                BasicBlock* block = nullptr;
                for (BasicBlock* b : blocks) {
                    if (b->getId() == row.id) block = b;
                }
                if (block == nullptr) {
                    check(false, "default input: B" + std::to_string(row.id) + " not found");
                    continue;
                }

                const std::string name = "B" + std::to_string(row.id);
                check(toSet(liveness.getUSE(block)) == parseSet(row.use), name + ": USE differs from the hand-derived table");
                check(toSet(liveness.getDEF(block)) == parseSet(row.def), name + ": DEF differs from the hand-derived table");
                check(toSet(liveness.getIN(block)) == parseSet(row.in), name + ": IN differs from the hand-derived table");
                check(toSet(liveness.getOUT(block)) == parseSet(row.out), name + ": OUT differs from the hand-derived table");
            }

            const std::vector<std::string> expectedDead = {
                "B0: li   t2, 99", "B6: li   t4, 1", "B7: add  t5, t6, s2"
            };
            check(deadDefs == expectedDead, "default input: dead definitions should be t2, t4 and t5");

            check(reachable.size() == 8, "default input: expected 8 reachable blocks (B7 is unreachable)");

            std::cout << "\nHand-derived table checked for the default input.\n";
        }

        std::cout << '\n';
        if (failures == 0) {
            std::cout << "All liveness checks passed.\n";
        } else {
            std::cerr << failures << " liveness check(s) failed.\n";
        }
        std::cout << "\n====== LIVENESS TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "Liveness test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
