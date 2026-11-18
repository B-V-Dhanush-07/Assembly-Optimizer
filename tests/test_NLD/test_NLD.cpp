#include <algorithm>
#include <exception>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/BasicBlock.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/DominanceBuilder.h"
#include "../../src/Natural_Loopdetection.h"
#include "../../src/AssemblyLines/Label.h"

// Expected loops are written in the assembly file (blocks are named by label):
//   # EXPECT_LOOP header=<l> blocks=<l1,l2,..> backedges=<src>><header>,..
//   # EXPECT_NO_LOOP blocks=<l1,l2,..>      (these blocks belong to no loop)

using NameSet = std::set<std::string>;
using EdgeSet = std::set<std::pair<std::string, std::string>>;
using BlockPtrSet = std::set<BasicBlock*>;
using EdgePtrSet = std::set<std::pair<BasicBlock*, BasicBlock*>>;

static int failures = 0;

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

static std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    for (std::string item; std::getline(ss, item, sep);) {
        item = trim(item);
        if (!item.empty()) out.push_back(item);
    }
    return out;
}

static std::string join(const NameSet& s) {
    std::string r;
    for (const std::string& x : s) r += (r.empty() ? "" : " ") + x;
    return r.empty() ? "-" : r;
}

static std::string join(const EdgeSet& s) {
    std::string r;
    for (const auto& e : s) r += (r.empty() ? "" : ", ") + e.first + " -> " + e.second;
    return r.empty() ? "-" : r;
}

struct ExpectedLoop {
    std::string header;
    NameSet blocks;
    EdgeSet backEdges;
};

struct Expectations {
    std::vector<ExpectedLoop> loops;
    NameSet noLoopBlocks;
};

static std::string valueOf(const std::vector<std::string>& tokens, const std::string& key) {
    for (const std::string& t : tokens)
        if (t.rfind(key + "=", 0) == 0) return t.substr(key.size() + 1);
    return "";
}

static Expectations loadExpectations(const std::string& path) {
    Expectations ex;
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        line = trim(line);
        if (line.empty() || line[0] != '#') continue;
        std::istringstream ss(trim(line.substr(1)));
        std::string keyword;
        ss >> keyword;
        std::vector<std::string> tokens;
        for (std::string t; ss >> t;) tokens.push_back(t);

        if (keyword == "EXPECT_LOOP") {
            ExpectedLoop l;
            l.header = valueOf(tokens, "header");
            for (const std::string& b : split(valueOf(tokens, "blocks"), ',')) l.blocks.insert(b);
            for (const std::string& e : split(valueOf(tokens, "backedges"), ',')) {
                const size_t gt = e.find('>');
                if (gt != std::string::npos) l.backEdges.insert({e.substr(0, gt), e.substr(gt + 1)});
            }
            ex.loops.push_back(l);
        } else if (keyword == "EXPECT_NO_LOOP") {
            for (const std::string& b : split(valueOf(tokens, "blocks"), ',')) ex.noLoopBlocks.insert(b);
        }
    }
    return ex;
}

static std::string blockName(const BasicBlock* block) {
    return block->getLabels().empty() ? "B" + std::to_string(block->getId())
                                      : block->getLabels().front()->getName();
}

// ---------------------------------------------------------------------------
// Reference, written separately from the pass and without DominanceBuilder:
//   h dominates n  <=>  n is not reachable from the entry once h is removed
//   back edge      =    CFG edge n -> h where h dominates n
//   natural loop   =    h plus every reachable block that reaches a back-edge
//                       source without passing through h
// ---------------------------------------------------------------------------
static BlockPtrSet reachableFrom(BasicBlock* entry, BasicBlock* removed) {
    BlockPtrSet seen;
    if (entry == nullptr || entry == removed) return seen;
    std::vector<BasicBlock*> work{entry};
    seen.insert(entry);
    while (!work.empty()) {
        BasicBlock* b = work.back();
        work.pop_back();
        for (BasicBlock* s : b->getSuccessors()) {
            if (s != removed && seen.insert(s).second) work.push_back(s);
        }
    }
    return seen;
}

struct ReferenceLoop {
    BlockPtrSet blocks;
    EdgePtrSet backEdges;
};

struct Reference {
    BlockPtrSet reachable;
    std::map<BasicBlock*, BlockPtrSet> dominatedBy;      // n -> blocks dominating n
    EdgePtrSet backEdges;
    std::map<BasicBlock*, ReferenceLoop> loops;          // header -> loop
};

static Reference buildReference(const std::vector<BasicBlock*>& blocks, BasicBlock* entry) {
    Reference r;
    r.reachable = reachableFrom(entry, nullptr);

    for (BasicBlock* v : r.reachable) {
        const BlockPtrSet without = reachableFrom(entry, v);
        for (BasicBlock* n : r.reachable) {
            if (n == v || without.count(n) == 0) r.dominatedBy[n].insert(v);
        }
    }

    for (BasicBlock* n : blocks) {
        if (!r.reachable.count(n)) continue;
        for (BasicBlock* s : n->getSuccessors()) {
            if (r.reachable.count(s) && r.dominatedBy[n].count(s)) r.backEdges.insert({n, s});
        }
    }

    for (const auto& e : r.backEdges) {
        ReferenceLoop& loop = r.loops[e.second];
        loop.backEdges.insert(e);
        loop.blocks.insert(e.second);
        loop.blocks.insert(e.first);

        std::vector<BasicBlock*> work{e.first};
        while (!work.empty()) {
            BasicBlock* cur = work.back();
            work.pop_back();
            if (cur == e.second) continue;
            for (BasicBlock* p : cur->getPredecessors()) {
                if (r.reachable.count(p) && loop.blocks.insert(p).second) work.push_back(p);
            }
        }
    }
    return r;
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_NLD/Assembly_NLD.s";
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

        DominanceBuilder dominanceBuilder(cfg);
        dominanceBuilder.build();

        Natural_Loopdetection detector(cfg, dominanceBuilder.getDominances());
        detector.detect();

        const std::vector<BasicBlock*> blocks = cfg.getBlocks();
        BasicBlock* entry = cfg.getEntry();

        auto names = [&](const BlockSet& s) {
            NameSet r;
            for (BasicBlock* b : s) r.insert(blockName(b));
            return r;
        };
        auto edgeNames = [&](const std::vector<BackEdge>& v) {
            EdgeSet r;
            for (const BackEdge& e : v) r.insert({blockName(e.source), blockName(e.header)});
            return r;
        };

        std::cout << "\n========== NATURAL LOOP DETECTION TEST ==========\n";
        std::cout << "Basic blocks: " << blocks.size() << "   back edges: " << detector.getBackEdges().size()
                  << "   natural loops: " << detector.getLoops().size() << '\n';
        std::cout << "\nNatural loops:\n";
        for (const NaturalLoop& l : detector.getLoops()) {
            std::cout << "  " << blockName(l.header) << ": " << join(names(l.blocks)) << "   (back edge: "
                      << join(edgeNames(l.backEdges)) << ")\n";
        }
        if (detector.getLoops().empty()) std::cout << "  -\n";

        // 1. Exactly the loops listed in the file.
        const Expectations expect = loadExpectations(filePath);
        std::map<std::string, const NaturalLoop*> byHeader;
        for (const NaturalLoop& l : detector.getLoops()) byHeader[blockName(l.header)] = &l;

        for (const ExpectedLoop& e : expect.loops) {
            auto it = byHeader.find(e.header);
            if (it == byHeader.end()) {
                check(false, "loop " + e.header + " was not found");
                continue;
            }
            const NaturalLoop& l = *it->second;
            check(names(l.blocks) == e.blocks, "loop " + e.header + " has blocks {" + join(names(l.blocks)) +
                                                   "}, expected {" + join(e.blocks) + "}");
            check(edgeNames(l.backEdges) == e.backEdges, "loop " + e.header + " has back edges {" +
                                                             join(edgeNames(l.backEdges)) + "}, expected {" +
                                                             join(e.backEdges) + "}");
        }
        {
            std::set<std::string> expectedHeaders;
            for (const ExpectedLoop& e : expect.loops) expectedHeaders.insert(e.header);
            for (const NaturalLoop& l : detector.getLoops()) {
                check(expectedHeaders.count(blockName(l.header)) == 1,
                      "unexpected loop with header " + blockName(l.header));
            }
            NameSet inLoop;
            for (const NaturalLoop& l : detector.getLoops())
                for (BasicBlock* b : l.blocks) inLoop.insert(blockName(b));
            for (const std::string& n : expect.noLoopBlocks)
                check(inLoop.count(n) == 0, "block " + n + " must not belong to any loop");
        }

        // 2. Against the reference.
        const Reference ref = buildReference(blocks, entry);
        {
            EdgePtrSet got;
            for (const BackEdge& e : detector.getBackEdges()) got.insert({e.source, e.header});
            check(got == ref.backEdges, "back edges differ from 'edge n -> h where h dominates n'");
            check(detector.getLoops().size() == ref.loops.size(), "the number of loops differs from the reference");

            for (const NaturalLoop& l : detector.getLoops()) {
                auto it = ref.loops.find(l.header);
                if (it == ref.loops.end()) {
                    check(false, "loop " + blockName(l.header) + " is not in the reference");
                    continue;
                }
                const BlockPtrSet got2(l.blocks.begin(), l.blocks.end());
                if (got2 != it->second.blocks) {
                    NameSet extra, missing;
                    for (BasicBlock* b : got2) if (!it->second.blocks.count(b)) extra.insert(blockName(b));
                    for (BasicBlock* b : it->second.blocks) if (!got2.count(b)) missing.insert(blockName(b));
                    check(false, "loop " + blockName(l.header) + ": extra blocks {" + join(extra) +
                                     "}, missing blocks {" + join(missing) + "}");
                }
            }
        }

        // 3. Properties of every loop.
        {
            std::set<BasicBlock*> headers;
            size_t edgeSum = 0;
            for (const NaturalLoop& l : detector.getLoops()) {
                const std::string h = blockName(l.header);
                check(headers.insert(l.header).second, "header " + h + " appears in two loops (must be merged)");
                check(l.blocks.count(l.header) == 1, "loop " + h + " does not contain its header");
                edgeSum += l.backEdges.size();

                for (const BackEdge& e : l.backEdges) {
                    check(e.header == l.header, "loop " + h + " lists a back edge to another header");
                    check(l.blocks.count(e.source) == 1, "loop " + h + ": back-edge source " + blockName(e.source) + " is outside");
                    const auto& succ = e.source->getSuccessors();
                    check(std::find(succ.begin(), succ.end(), e.header) != succ.end(),
                          "loop " + h + ": back edge from " + blockName(e.source) + " is not a CFG edge");
                }
                for (BasicBlock* b : l.blocks) {
                    check(ref.reachable.count(b) == 1, "loop " + h + " contains unreachable block " + blockName(b));
                    auto d = ref.dominatedBy.find(b);
                    check(d != ref.dominatedBy.end() && d->second.count(l.header) == 1,
                          "loop " + h + ": the header does not dominate " + blockName(b));
                    if (b == l.header) continue;
                    for (BasicBlock* p : b->getPredecessors()) {
                        check(!ref.reachable.count(p) || l.blocks.count(p) == 1,
                              "loop " + h + ": " + blockName(b) + " can be entered from outside (" + blockName(p) + ")");
                    }
                }
            }
            check(edgeSum == detector.getBackEdges().size(), "the loops' back edges do not add up to getBackEdges()");
        }

        // 4. Calling detect() again gives the same answer.
        {
            const size_t loops = detector.getLoops().size();
            const size_t edges = detector.getBackEdges().size();
            std::map<std::string, NameSet> first;
            for (const NaturalLoop& l : detector.getLoops()) first[blockName(l.header)] = names(l.blocks);
            detector.detect();
            std::map<std::string, NameSet> second;
            for (const NaturalLoop& l : detector.getLoops()) second[blockName(l.header)] = names(l.blocks);
            check(detector.getLoops().size() == loops && detector.getBackEdges().size() == edges && first == second,
                  "a second detect() call gave a different result");
        }

        if (usingDefault) std::cout << "\nExpected loops checked for the default input (" << expect.loops.size() << " loops).\n";

        std::cout << '\n';
        if (failures == 0) {
            std::cout << "All natural-loop-detection checks passed.\n";
        } else {
            std::cerr << failures << " natural-loop-detection check(s) failed.\n";
        }
        std::cout << "\n====== NATURAL LOOP DETECTION TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "Natural loop detection test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
