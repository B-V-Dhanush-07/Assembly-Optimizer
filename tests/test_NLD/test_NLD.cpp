// =====================================================================
// test_NLD.cpp  -  test driver for Natural_Loopdetection
//
// What it does
//   1. Parses Assembly_NLD.s, builds basic blocks, the CFG and the
//      dominance information (same front end as Loop_Invariant_Motion).
//   2. Runs Natural_Loopdetection::detect().
//   3. Compares the result with the "# EXPECT_LOOP" / "# EXPECT_NO_LOOP"
//      lines written in the assembly file (blocks are named by label).
//   4. Cross-checks the detector against an independent brute-force
//      oracle that does not use DominanceBuilder:
//        - u dominates v  <=>  v is unreachable from the entry once u is removed
//        - back edge      =   CFG edge n->h where h dominates n
//        - natural loop   =   h plus every reachable block that can reach a
//                             back-edge source without passing through h
//   5. Checks structural properties of every reported loop and that
//      calling detect() again gives the same answer.
//
// Build (from tests/test_NLD, adjust the file list if you add sources):
//   SRC=../../src
//   g++ -std=c++17 -I$SRC test_NLD.cpp \
//       $SRC/Natural_Loopdetection.cpp $SRC/Dominance.cpp $SRC/DominanceBuilder.cpp \
//       $SRC/DepthFirstSearch.cpp $SRC/ExtendedBasicBlock.cpp \
//       $SRC/BasicBlock.cpp $SRC/BasicBlockBuilder.cpp $SRC/ControlFlowGraph.cpp \
//       $SRC/Parser.cpp $SRC/AssemblyLine.cpp \
//       $SRC/AssemblyLines/*.cpp $SRC/AssemblyLines/Instruction/*.cpp \
//       -o test_nld
//
// Run:   ./test_nld [Assembly_NLD.s] > Output.txt
// Exit code is 0 when every check passes, 1 otherwise.
// =====================================================================

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/DominanceBuilder.h"
#include "../../src/Natural_Loopdetection.h"

namespace {

using NameSet  = std::set<std::string>;
using EdgeName = std::pair<std::string, std::string>;      // source -> header
using EdgeSet  = std::set<EdgeName>;

// ---------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------
std::string trim(const std::string& s) {
    const std::size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    const std::size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, sep)) {
        item = trim(item);
        if (!item.empty()) out.push_back(item);
    }
    return out;
}

std::string join(const NameSet& s) {
    std::string r;
    for (const std::string& x : s) r += (r.empty() ? "" : ", ") + x;
    return r.empty() ? "(none)" : r;
}

std::string join(const EdgeSet& s) {
    std::string r;
    for (const EdgeName& e : s) r += (r.empty() ? "" : ", ") + e.first + " -> " + e.second;
    return r.empty() ? "(none)" : r;
}

int g_pass = 0;
int g_fail = 0;

void check(bool ok, const std::string& name, const std::string& detail = "") {
    (ok ? g_pass : g_fail)++;
    std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << name;
    if (!detail.empty()) std::cout << "\n           " << detail;
    std::cout << '\n';
}

void heading(const std::string& title) {
    std::cout << "\n" << std::string(70, '=') << "\n" << title << "\n"
              << std::string(70, '=') << "\n";
}

// ---------------------------------------------------------------------
// Expectations written in the .s file
// ---------------------------------------------------------------------
struct ExpectedLoop {
    int      line = 0;
    std::string header;
    NameSet  blocks;
    EdgeSet  backEdges;
};

struct Expectations {
    std::vector<ExpectedLoop> loops;
    NameSet                   noLoopBlocks;
};

// Value of "key=..." in a list of "key=value" tokens.
std::string valueOf(const std::vector<std::string>& tokens, const std::string& key) {
    for (const std::string& t : tokens)
        if (t.rfind(key + "=", 0) == 0) return t.substr(key.size() + 1);
    return "";
}

Expectations loadExpectations(const std::string& path) {
    Expectations ex;
    std::ifstream in(path);
    std::string line;
    int lineNo = 0;

    while (std::getline(in, line)) {
        ++lineNo;
        line = trim(line);
        if (line.empty() || line[0] != '#') continue;

        const std::string body = trim(line.substr(1));
        std::istringstream ss(body);
        std::string keyword;
        ss >> keyword;

        std::vector<std::string> tokens;
        std::string tok;
        while (ss >> tok) tokens.push_back(tok);

        if (keyword == "EXPECT_LOOP") {
            ExpectedLoop l;
            l.line   = lineNo;
            l.header = valueOf(tokens, "header");
            for (const std::string& b : split(valueOf(tokens, "blocks"), ',')) l.blocks.insert(b);
            for (const std::string& e : split(valueOf(tokens, "backedges"), ',')) {
                const std::size_t gt = e.find('>');
                if (gt != std::string::npos) l.backEdges.insert({e.substr(0, gt), e.substr(gt + 1)});
            }
            ex.loops.push_back(l);
        }
        else if (keyword == "EXPECT_NO_LOOP") {
            for (const std::string& b : split(valueOf(tokens, "blocks"), ',')) ex.noLoopBlocks.insert(b);
        }
    }
    return ex;
}

// ---------------------------------------------------------------------
// Brute-force oracle (independent of DominanceBuilder)
// ---------------------------------------------------------------------
using BlockPtrSet = std::set<BasicBlock*>;

BlockPtrSet reachableFrom(BasicBlock* entry, BasicBlock* removed) {
    BlockPtrSet seen;
    if (entry == nullptr || entry == removed) return seen;
    std::vector<BasicBlock*> work{entry};
    seen.insert(entry);
    while (!work.empty()) {
        BasicBlock* b = work.back();
        work.pop_back();
        for (BasicBlock* s : b->getSuccessors()) {
            if (s == removed) continue;
            if (seen.insert(s).second) work.push_back(s);
        }
    }
    return seen;
}

struct OracleLoop {
    BlockPtrSet blocks;
    std::set<std::pair<BasicBlock*, BasicBlock*>> backEdges;
};

struct Oracle {
    BlockPtrSet reachable;
    std::map<BasicBlock*, BlockPtrSet> dominatedBy;               // n -> every block dominating n
    std::set<std::pair<BasicBlock*, BasicBlock*>> backEdges;
    std::map<BasicBlock*, OracleLoop> loops;                      // header -> loop
};

Oracle buildOracle(const std::vector<BasicBlock*>& blocks, BasicBlock* entry) {
    Oracle o;
    o.reachable = reachableFrom(entry, nullptr);

    for (BasicBlock* v : o.reachable) {                           // candidate dominator
        const BlockPtrSet without = reachableFrom(entry, v);
        for (BasicBlock* n : o.reachable) {
            if (n == v || without.count(n) == 0) o.dominatedBy[n].insert(v);
        }
    }

    for (BasicBlock* n : blocks) {
        if (!o.reachable.count(n)) continue;
        for (BasicBlock* s : n->getSuccessors()) {
            if (o.reachable.count(s) && o.dominatedBy[n].count(s)) o.backEdges.insert({n, s});
        }
    }

    for (const auto& e : o.backEdges) {
        BasicBlock* source = e.first;
        BasicBlock* header = e.second;
        OracleLoop& loop = o.loops[header];
        loop.backEdges.insert(e);
        loop.blocks.insert(header);
        loop.blocks.insert(source);

        std::vector<BasicBlock*> work{source};
        while (!work.empty()) {
            BasicBlock* cur = work.back();
            work.pop_back();
            if (cur == header) continue;
            for (BasicBlock* p : cur->getPredecessors()) {
                if (!o.reachable.count(p)) continue;              // dead code is not part of a loop
                if (loop.blocks.insert(p).second) work.push_back(p);
            }
        }
    }
    return o;
}

}   // namespace

// =====================================================================
int main(int argc, char** argv) {
    const std::string path = (argc > 1) ? argv[1] : "Assembly_NLD.s";

    std::cout << "Natural Loop Detection test\n";
    std::cout << "Input file: " << path << "\n";

    {
        std::ifstream probe(path);
        if (!probe) {
            std::cerr << "Cannot open " << path << " (run from tests/test_NLD or pass the path)\n";
            return 2;
        }
    }

    const Expectations expect = loadExpectations(path);

    // ---------------- front end ---------------------------------------
    Parser parser;
    try {
        parser.parse(path);
    } catch (const std::exception& e) {
        std::cerr << "Parse failed: " << e.what() << '\n';
        return 2;
    }

    BasicBlockBuilder builder(parser.getLines());
    builder.build();

    ControlFlowGraph cfg(builder.getBlocks());
    cfg.build();

    DominanceBuilder domBuilder(cfg);
    domBuilder.build();

    Natural_Loopdetection detector(cfg, domBuilder.getDominances());
    detector.detect();

    const std::vector<BasicBlock*>& blocks = cfg.getBlocks();
    BasicBlock* entry = cfg.getEntry();

    // block -> name (first label, else B<id>)
    std::map<BasicBlock*, std::string> nameOf;
    for (BasicBlock* b : blocks) {
        nameOf[b] = b->getLabels().empty() ? "B" + std::to_string(b->getId())
                                           : b->getLabels().front()->getName();
    }
    auto N = [&](BasicBlock* b) { return b == nullptr ? std::string("(null)") : nameOf[b]; };

    auto namesOf = [&](const BlockSet& s) { NameSet r; for (BasicBlock* b : s) r.insert(N(b)); return r; };
    auto namesOfP = [&](const BlockPtrSet& s) { NameSet r; for (BasicBlock* b : s) r.insert(N(b)); return r; };

    std::map<BasicBlock*, Dominance*> domOf;
    for (Dominance* d : domBuilder.getDominances()) domOf[d->getBlock()] = d;

    // ---------------- 1. CFG ------------------------------------------
    heading("1. CFG and dominators");
    std::cout << "Blocks: " << blocks.size() << "   entry: " << N(entry) << "\n\n";
    for (BasicBlock* b : blocks) {
        NameSet succ, pred;
        for (BasicBlock* s : b->getSuccessors())   succ.insert(N(s));
        for (BasicBlock* p : b->getPredecessors()) pred.insert(N(p));
        std::cout << std::left << std::setw(14) << N(b) << std::right
                  << " succ: " << join(succ) << '\n'
                  << std::setw(15) << "" << "pred: " << join(pred) << '\n';
        Dominance* d = domOf.count(b) ? domOf[b] : nullptr;
        if (d == nullptr || d->getDominators().empty()) {
            std::cout << std::setw(15) << "" << "(unreachable: no dominators)\n";
        } else {
            std::cout << std::setw(15) << "" << "idom: " << (d->getIdom() ? N(d->getIdom()) : "-")
                      << "   dom: " << join(namesOf(d->getDominators())) << '\n';
        }
    }

    // ---------------- 2. detector output ------------------------------
    heading("2. Detector output");
    std::cout << "Back edges (" << detector.getBackEdges().size() << "):\n";
    for (const BackEdge& e : detector.getBackEdges())
        std::cout << "  " << N(e.source) << " -> " << N(e.header) << '\n';

    std::cout << "\nNatural loops (" << detector.getLoops().size() << "):\n";
    for (const NaturalLoop& l : detector.getLoops()) {
        EdgeSet es;
        for (const BackEdge& e : l.backEdges) es.insert({N(e.source), N(e.header)});
        std::cout << "  header " << N(l.header) << "  (" << l.blocks.size() << " blocks)\n"
                  << "    blocks   : " << join(namesOf(l.blocks)) << '\n'
                  << "    backedges: " << join(es) << '\n';
    }

    // ---------------- 3. tags in the .s file --------------------------
    heading("3. Loops expected by the tags in the .s file");

    std::map<std::string, const NaturalLoop*> byHeader;
    for (const NaturalLoop& l : detector.getLoops()) byHeader[N(l.header)] = &l;

    for (const ExpectedLoop& e : expect.loops) {
        const std::string title = "loop at " + e.header + " (line " + std::to_string(e.line) + ")";
        auto it = byHeader.find(e.header);
        if (it == byHeader.end()) {
            check(false, title, "no loop with this header was reported");
            continue;
        }
        const NaturalLoop& l = *it->second;
        EdgeSet gotEdges;
        for (const BackEdge& be : l.backEdges) gotEdges.insert({N(be.source), N(be.header)});
        const NameSet gotBlocks = namesOf(l.blocks);

        std::string detail;
        if (gotBlocks != e.blocks)
            detail += "blocks:    expected {" + join(e.blocks) + "}\n           got      {" + join(gotBlocks) + "}\n           ";
        if (gotEdges != e.backEdges)
            detail += "backedges: expected {" + join(e.backEdges) + "}\n           got      {" + join(gotEdges) + "}";
        check(detail.empty(), title, trim(detail));
    }

    {
        NameSet extra;
        std::set<std::string> expectedHeaders;
        for (const ExpectedLoop& e : expect.loops) expectedHeaders.insert(e.header);
        for (const NaturalLoop& l : detector.getLoops())
            if (!expectedHeaders.count(N(l.header))) extra.insert(N(l.header));

        check(extra.empty(), "no loop was reported that the file does not expect",
              extra.empty() ? "" : "unexpected headers: " + join(extra));
        check(detector.getLoops().size() == expect.loops.size(),
              "number of loops equals number of EXPECT_LOOP lines",
              "reported " + std::to_string(detector.getLoops().size()) +
              ", expected " + std::to_string(expect.loops.size()));

        std::size_t expectedEdges = 0;
        for (const ExpectedLoop& e : expect.loops) expectedEdges += e.backEdges.size();
        check(detector.getBackEdges().size() == expectedEdges, "total number of back edges",
              "reported " + std::to_string(detector.getBackEdges().size()) +
              ", expected " + std::to_string(expectedEdges));
    }

    {
        NameSet inLoop;
        for (const NaturalLoop& l : detector.getLoops())
            for (BasicBlock* b : l.blocks) inLoop.insert(N(b));

        NameSet bad, unknown;
        for (const std::string& n : expect.noLoopBlocks) {
            if (inLoop.count(n)) bad.insert(n);
            bool exists = false;
            for (BasicBlock* b : blocks) if (N(b) == n) exists = true;
            if (!exists) unknown.insert(n);
        }
        check(unknown.empty(), "EXPECT_NO_LOOP names refer to real blocks",
              unknown.empty() ? "" : "unknown: " + join(unknown));
        check(bad.empty(), "blocks marked EXPECT_NO_LOOP belong to no loop",
              bad.empty() ? "" : "wrongly inside a loop: " + join(bad));
    }

    // ---------------- 4. oracle ---------------------------------------
    heading("4. Cross-check against a brute-force oracle");
    {
        const Oracle o = buildOracle(blocks, entry);

        std::set<std::pair<BasicBlock*, BasicBlock*>> gotEdges;
        for (const BackEdge& e : detector.getBackEdges()) gotEdges.insert({e.source, e.header});

        auto edgeNames = [&](const std::set<std::pair<BasicBlock*, BasicBlock*>>& s) {
            EdgeSet r;
            for (const auto& e : s) r.insert({N(e.first), N(e.second)});
            return r;
        };

        check(gotEdges == o.backEdges, "back edges == edges n->h where h dominates n",
              gotEdges == o.backEdges ? "" : "detector: " + join(edgeNames(gotEdges)) +
                                             "\n           oracle  : " + join(edgeNames(o.backEdges)));

        check(detector.getLoops().size() == o.loops.size(), "one loop per distinct header",
              "detector " + std::to_string(detector.getLoops().size()) +
              ", oracle " + std::to_string(o.loops.size()));

        for (const NaturalLoop& l : detector.getLoops()) {
            auto it = o.loops.find(l.header);
            if (it == o.loops.end()) {
                check(false, "loop " + N(l.header) + " matches the oracle", "oracle has no loop for this header");
                continue;
            }
            BlockPtrSet got(l.blocks.begin(), l.blocks.end());
            const bool same = (got == it->second.blocks);
            std::string detail;
            if (!same) {
                NameSet missing, extra;
                for (BasicBlock* b : it->second.blocks) if (!got.count(b)) missing.insert(N(b));
                for (BasicBlock* b : got) if (!it->second.blocks.count(b)) extra.insert(N(b));
                detail = "missing from detector: {" + join(missing) + "}   extra in detector: {" + join(extra) + "}";
            }
            check(same, "loop " + N(l.header) + " has exactly the oracle's blocks", detail);
        }
    }

    // ---------------- 5. structural properties -------------------------
    heading("5. Properties of every reported loop");
    {
        const Oracle o = buildOracle(blocks, entry);
        bool headerIn = true, srcIn = true, domAll = true, closed = true, reachableOnly = true;
        bool edgesReal = true, edgeDom = true, distinct = true, sumOk = true;
        std::string why;

        std::set<BasicBlock*> headers;
        std::size_t edgeSum = 0;

        for (const NaturalLoop& l : detector.getLoops()) {
            if (!headers.insert(l.header).second) { distinct = false; why += " dup-header:" + N(l.header); }
            if (!l.blocks.count(l.header)) { headerIn = false; why += " header-missing:" + N(l.header); }
            edgeSum += l.backEdges.size();

            for (const BackEdge& e : l.backEdges) {
                if (e.header != l.header) { edgeDom = false; why += " wrong-header-edge:" + N(e.source); }
                if (!l.blocks.count(e.source)) { srcIn = false; why += " source-outside:" + N(e.source); }
                const auto& succ = e.source->getSuccessors();
                if (std::find(succ.begin(), succ.end(), e.header) == succ.end()) {
                    edgesReal = false; why += " no-cfg-edge:" + N(e.source);
                }
                auto d = o.dominatedBy.find(e.source);
                if (d == o.dominatedBy.end() || !d->second.count(e.header)) {
                    edgeDom = false; why += " header-not-dominating-source:" + N(e.source);
                }
            }

            for (BasicBlock* b : l.blocks) {
                if (!o.reachable.count(b)) { reachableOnly = false; why += " unreachable-in-loop:" + N(b); continue; }
                auto d = o.dominatedBy.find(b);
                if (d == o.dominatedBy.end() || !d->second.count(l.header)) {
                    domAll = false; why += " not-dominated:" + N(b) + "@" + N(l.header);
                }
                if (b == l.header) continue;
                for (BasicBlock* p : b->getPredecessors()) {
                    if (o.reachable.count(p) && !l.blocks.count(p)) {
                        closed = false; why += " pred-outside:" + N(p) + "->" + N(b);
                    }
                }
            }
        }
        if (edgeSum != detector.getBackEdges().size()) { sumOk = false; why += " edge-count-mismatch"; }

        check(distinct,       "each header appears in exactly one loop (shared headers merged)");
        check(headerIn,       "every loop contains its header");
        check(srcIn,          "every back-edge source is inside its loop");
        check(edgesReal,      "every back edge is a real CFG edge");
        check(edgeDom,        "every back edge target dominates its source");
        check(domAll,         "the header dominates every block of its loop");
        check(closed,         "every non-header block has all its (reachable) predecessors inside the loop");
        check(reachableOnly,  "no unreachable block is part of a loop");
        check(sumOk,          "loops' back edges add up to getBackEdges()");
        if (!why.empty()) std::cout << "           details:" << why << '\n';
    }

    // ---------------- 6. idempotence -----------------------------------
    heading("6. detect() can be called again");
    {
        auto snapshot = [&]() {
            std::map<std::string, std::pair<NameSet, EdgeSet>> s;
            for (const NaturalLoop& l : detector.getLoops()) {
                EdgeSet es;
                for (const BackEdge& e : l.backEdges) es.insert({N(e.source), N(e.header)});
                s[N(l.header)] = {namesOf(l.blocks), es};
            }
            return s;
        };
        const auto first = snapshot();
        const std::size_t firstEdges = detector.getBackEdges().size();
        detector.detect();
        check(snapshot() == first, "second detect() gives the same loops");
        check(detector.getBackEdges().size() == firstEdges, "second detect() gives the same back edges (no duplicates)");
    }

    // ---------------- 7. summary ---------------------------------------
    heading("7. Summary");
    std::size_t maxBlocks = 0, nested = 0;
    for (const NaturalLoop& l : detector.getLoops()) {
        maxBlocks = std::max(maxBlocks, l.blocks.size());
        for (const NaturalLoop& o : detector.getLoops())
            if (&o != &l && o.blocks.size() < l.blocks.size() &&
                std::includes(l.blocks.begin(), l.blocks.end(), o.blocks.begin(), o.blocks.end(), BlockIdLess()))
                { ++nested; break; }
    }
    std::cout << "Basic blocks     : " << blocks.size() << '\n';
    std::cout << "Back edges       : " << detector.getBackEdges().size() << '\n';
    std::cout << "Natural loops    : " << detector.getLoops().size() << '\n';
    std::cout << "Loops with an inner loop: " << nested << '\n';
    std::cout << "Largest loop     : " << maxBlocks << " blocks\n";
    std::cout << "Checks passed    : " << g_pass << '\n';
    std::cout << "Checks failed    : " << g_fail << '\n';
    std::cout << (g_fail == 0 ? "\nRESULT: ALL TESTS PASSED\n" : "\nRESULT: SOME TESTS FAILED\n");

    return g_fail == 0 ? 0 : 1;
}
