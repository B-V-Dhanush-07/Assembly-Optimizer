// =====================================================================
// test_PO.cpp  -  test driver for Peephole_Optimization
//
// What it does
//   1. Parses Assembly_PO.s and builds basic blocks + CFG (same front end
//      as PassManager).
//   2. Runs Peephole_Optimization with window = 5 and records exactly which
//      source lines were deleted and why (the pass log is captured).
//   3. Compares that against the tags written in Assembly_PO.s:
//          # [REMOVE:<rule>]   must be deleted, by that rule
//          # [KEEP]            must survive
//          (untagged)          must survive
//   4. Checks pass-wide properties: log matches reality, leaders are kept,
//      order is preserved, a second run changes nothing, window = 1 only
//      applies the single-instruction rule, window = 0 is rejected, and
//      empty / null input is harmless.
//
// Build (from tests/test_PO, adjust the file list if you add sources):
//   SRC=../../src
//   g++ -std=c++17 -I$SRC test_PO.cpp \
//       $SRC/Peephole_Optimization.cpp $SRC/BasicBlock.cpp \
//       $SRC/BasicBlockBuilder.cpp $SRC/ControlFlowGraph.cpp \
//       $SRC/Parser.cpp $SRC/AssemblyLine.cpp \
//       $SRC/AssemblyLines/*.cpp $SRC/AssemblyLines/Instruction/*.cpp \
//       -o test_po
//
// Run:   ./test_po [Assembly_PO.s] > Output.txt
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
#include <vector>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/Peephole_Optimization.h"

namespace {

// ---------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------
std::string trim(const std::string& s) {
    const std::size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    const std::size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Instruction text without a trailing "# comment", for display only.
std::string codeOnly(const std::string& raw) {
    const std::size_t hash = raw.find('#');
    return trim(hash == std::string::npos ? raw : raw.substr(0, hash));
}

// Rule name (as written in the tags) -> text the pass prints as "Reason".
const std::map<std::string, std::string>& reasonText() {
    static const std::map<std::string, std::string> m = {
        {"noop",      "no-op / result discarded"},
        {"deaddef",   "result overwritten before it is read"},
        {"copy",      "redundant copy (registers already equal)"},
        {"dup",       "same computation repeated with unchanged inputs"},
        {"reload",    "reload of a value still held in the register"},
        {"deadstore", "store overwritten before it is read"}
    };
    return m;
}

// ---------------------------------------------------------------------
// Expectations read from the tags in the .s file
// ---------------------------------------------------------------------
struct Expect {
    bool        remove = false;
    std::string rule;           // only for remove
    std::string note;           // text after the tag
};

std::map<int, Expect> loadExpectations(const std::string& path) {
    std::map<int, Expect> result;
    std::ifstream in(path);
    std::string line;
    int lineNo = 0;

    while (std::getline(in, line)) {
        ++lineNo;
        const std::size_t hash = line.find('#');
        if (hash == std::string::npos) continue;
        if (trim(line.substr(0, hash)).empty()) continue;      // comment-only line

        const std::string comment = line.substr(hash + 1);
        Expect e;

        const std::size_t r = comment.find("[REMOVE:");
        const std::size_t k = comment.find("[KEEP]");

        if (r != std::string::npos) {
            const std::size_t close = comment.find(']', r);
            if (close == std::string::npos) continue;
            e.remove = true;
            e.rule   = comment.substr(r + 8, close - (r + 8));
            e.note   = trim(comment.substr(close + 1));
            result[lineNo] = e;
        }
        else if (k != std::string::npos) {
            e.remove = false;
            e.note   = trim(comment.substr(k + 6));
            result[lineNo] = e;
        }
    }
    return result;
}

// ---------------------------------------------------------------------
// One run of the pass over a freshly parsed copy of the program
// ---------------------------------------------------------------------
struct InstrInfo {
    int         line;
    std::string text;
};

struct BlockInfo {
    int                    id;
    std::string            labels;
    std::vector<InstrInfo> before;
    std::vector<int>       after;           // surviving line numbers, in order
    bool                   leaderKept;      // leader pointer unchanged
    bool                   leaderFirst;     // and still the first instruction
};

struct RemovalRecord {
    int         line;
    std::string reason;
};

struct RunResult {
    bool                       parsed = false;
    std::string                error;
    std::vector<BlockInfo>     blocks;
    std::set<int>              removed;                 // actual removals
    std::string                log;                     // captured stdout of the pass
    std::string                errLog;                  // captured stderr of the pass
    std::vector<RemovalRecord> records;                 // parsed from log
    std::string                secondLog;               // log of a second run (if requested)
    std::size_t                totalInstructions = 0;
};

std::vector<RemovalRecord> parseLog(const std::string& log) {
    std::vector<RemovalRecord> out;
    std::istringstream in(log);
    std::string line;
    RemovalRecord cur{-1, ""};
    while (std::getline(in, line)) {
        if (line.rfind("  Line: ", 0) == 0) {
            cur = RemovalRecord{std::stoi(line.substr(8)), ""};
        }
        else if (line.rfind("  Reason: ", 0) == 0) {
            cur.reason = line.substr(10);
            out.push_back(cur);
        }
    }
    return out;
}

RunResult runPass(const std::string& path, std::size_t window, bool runTwice) {
    RunResult res;

    try {
        Parser parser;
        parser.parse(path);

        BasicBlockBuilder builder(parser.getLines());
        builder.build();

        ControlFlowGraph cfg(builder.getBlocks());
        cfg.build();

        const std::vector<BasicBlock*>& blocks = cfg.getBlocks();

        // Snapshot before.
        std::vector<Instruction*> leaders;
        for (BasicBlock* b : blocks) {
            BlockInfo info;
            info.id = b->getId();
            for (Label* l : b->getLabels()) {
                if (!info.labels.empty()) info.labels += ", ";
                info.labels += l->getName();
            }
            for (Instruction* in : b->getInstructions()) {
                info.before.push_back({in->getLineNumber(), codeOnly(in->getRawLine())});
                ++res.totalInstructions;
            }
            info.leaderKept = info.leaderFirst = true;
            res.blocks.push_back(info);
            leaders.push_back(b->getLeader());
        }

        // Run the pass with stdout / stderr captured.
        std::ostringstream capOut, capErr;
        std::streambuf* oldOut = std::cout.rdbuf(capOut.rdbuf());
        std::streambuf* oldErr = std::cerr.rdbuf(capErr.rdbuf());
        try {
            Peephole_Optimization().run(blocks, window);
        } catch (...) {
            std::cout.rdbuf(oldOut);
            std::cerr.rdbuf(oldErr);
            throw;
        }
        std::cout.rdbuf(oldOut);
        std::cerr.rdbuf(oldErr);
        res.log    = capOut.str();
        res.errLog = capErr.str();
        res.records = parseLog(res.log);

        // Snapshot after.
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            BlockInfo& info = res.blocks[i];
            for (Instruction* in : blocks[i]->getInstructions()) {
                info.after.push_back(in->getLineNumber());
            }
            info.leaderKept  = (blocks[i]->getLeader() == leaders[i]);
            info.leaderFirst = !blocks[i]->getInstructions().empty() &&
                               blocks[i]->getInstructions().front() == leaders[i];

            std::set<int> kept(info.after.begin(), info.after.end());
            for (const InstrInfo& ii : info.before) {
                if (!kept.count(ii.line)) res.removed.insert(ii.line);
            }
        }

        // Optional second run on the already optimized blocks.
        if (runTwice) {
            std::ostringstream cap2;
            std::streambuf* o = std::cout.rdbuf(cap2.rdbuf());
            Peephole_Optimization().run(blocks, window);
            std::cout.rdbuf(o);
            res.secondLog = cap2.str();
        }

        res.parsed = true;
    }
    catch (const std::exception& e) {
        res.error = e.what();
    }
    return res;
}

// ---------------------------------------------------------------------
// Check bookkeeping
// ---------------------------------------------------------------------
int g_pass = 0;
int g_fail = 0;

void check(bool ok, const std::string& name, const std::string& detail = "") {
    (ok ? g_pass : g_fail)++;
    std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << name;
    if (!detail.empty()) std::cout << "  --  " << detail;
    std::cout << '\n';
}

std::string setToString(const std::set<int>& s) {
    std::ostringstream o;
    bool first = true;
    for (int v : s) { o << (first ? "" : ", ") << v; first = false; }
    return s.empty() ? "(none)" : o.str();
}

void heading(const std::string& title) {
    std::cout << "\n" << std::string(70, '=') << "\n" << title << "\n"
              << std::string(70, '=') << "\n";
}

}   // namespace

// =====================================================================
int main(int argc, char** argv) {
    const std::string path = (argc > 1) ? argv[1] : "Assembly_PO.s";
    const std::size_t WINDOW = 5;

    std::cout << "Peephole Optimization test\n";
    std::cout << "Input file : " << path << "\n";
    std::cout << "Window size: " << WINDOW << "\n";

    {
        std::ifstream probe(path);
        if (!probe) {
            std::cerr << "Cannot open " << path << " (run from tests/test_PO or pass the path)\n";
            return 2;
        }
    }

    const std::map<int, Expect> expect = loadExpectations(path);

    std::size_t tagRemove = 0, tagKeep = 0, tagNoop = 0;
    for (const auto& kv : expect) {
        if (kv.second.remove) { ++tagRemove; if (kv.second.rule == "noop") ++tagNoop; }
        else                  { ++tagKeep; }
    }

    // ---------------- main run (window 5, plus a second run) -----------
    RunResult main5 = runPass(path, WINDOW, true);
    if (!main5.parsed) {
        std::cerr << "Parse / build failed: " << main5.error << '\n';
        return 2;
    }

    // ---------------- before / after view -----------------------------
    heading("1. Program before and after the pass");
    std::cout << "Basic blocks: " << main5.blocks.size()
              << "   instructions: " << main5.totalInstructions
              << "   removed: " << main5.removed.size() << "\n\n";

    for (const BlockInfo& b : main5.blocks) {
        std::cout << "B" << b.id << (b.labels.empty() ? "" : "  (" + b.labels + ")") << '\n';
        std::set<int> kept(b.after.begin(), b.after.end());
        for (const InstrInfo& ii : b.before) {
            const bool gone = !kept.count(ii.line);
            std::cout << "   " << (gone ? "- " : "  ")
                      << "L" << std::left << std::setw(4) << ii.line << std::right
                      << ii.text << (gone ? "      <== removed" : "") << '\n';
        }
    }

    heading("2. Removal log written by the pass (window 5)");
    std::cout << (main5.log.empty() ? "(empty)\n" : main5.log);

    // ---------------- T1: tagged lines --------------------------------
    heading("3. Every tagged line behaves as expected");
    std::set<int> instructionLines;
    for (const BlockInfo& b : main5.blocks)
        for (const InstrInfo& ii : b.before) instructionLines.insert(ii.line);

    std::map<int, std::string> reasonByLine;
    for (const RemovalRecord& r : main5.records) reasonByLine[r.line] = r.reason;

    for (const auto& kv : expect) {
        const int line = kv.first;
        const Expect& e = kv.second;
        std::ostringstream name;
        name << "line " << std::setw(3) << line << "  "
             << (e.remove ? "REMOVE:" + e.rule : std::string("KEEP")) << "  " << e.note;

        if (!instructionLines.count(line)) {
            check(false, name.str(), "tag is not on an instruction the parser kept in a block");
            continue;
        }

        const bool gone = main5.removed.count(line) != 0;
        if (e.remove) {
            const auto it = reasonText().find(e.rule);
            if (it == reasonText().end()) {
                check(false, name.str(), "unknown rule name in tag: " + e.rule);
            }
            else if (!gone) {
                check(false, name.str(), "instruction was NOT removed");
            }
            else if (reasonByLine[line] != it->second) {
                check(false, name.str(), "removed, but for reason \"" + reasonByLine[line] + "\"");
            }
            else {
                check(true, name.str());
            }
        }
        else {
            check(!gone, name.str(), gone ? "instruction was removed but must stay" : "");
        }
    }

    // untagged instructions must all survive
    {
        std::set<int> offenders;
        for (int line : main5.removed)
            if (!expect.count(line)) offenders.insert(line);
        check(offenders.empty(), "no untagged (support) instruction was removed",
              offenders.empty() ? "" : "removed lines: " + setToString(offenders));
    }

    // exact count
    check(main5.removed.size() == tagRemove, "number of removals equals number of [REMOVE] tags",
          "removed " + std::to_string(main5.removed.size()) + ", tagged " + std::to_string(tagRemove));

    // ---------------- T2: log vs reality ------------------------------
    heading("4. Pass log matches what really happened");
    {
        std::set<int> logged;
        for (const RemovalRecord& r : main5.records) logged.insert(r.line);

        check(logged == main5.removed, "lines in the log == lines actually removed",
              "log: " + setToString(logged) + " | real: " + setToString(main5.removed));
        check(main5.records.size() == main5.removed.size(),
              "each removal is logged exactly once",
              "log entries " + std::to_string(main5.records.size()) +
              ", removed " + std::to_string(main5.removed.size()));
        check(main5.errLog.empty(), "nothing written to stderr on a normal run");
    }

    // ---------------- T3: structural invariants -----------------------
    heading("5. Structural invariants");
    {
        bool leadersOk = true, orderOk = true, nonEmpty = true;
        std::string bad;
        for (const BlockInfo& b : main5.blocks) {
            if (!b.leaderKept || !b.leaderFirst) { leadersOk = false; bad += " B" + std::to_string(b.id); }
            if (b.after.empty()) nonEmpty = false;

            // after must be a subsequence of before (only deletions, same order)
            std::size_t p = 0;
            for (const InstrInfo& ii : b.before)
                if (p < b.after.size() && b.after[p] == ii.line) ++p;
            if (p != b.after.size()) { orderOk = false; bad += " B" + std::to_string(b.id); }
        }
        check(leadersOk, "every block leader survives and stays first", bad);
        check(orderOk,   "surviving instructions keep their original order", bad);
        check(nonEmpty,  "no block was emptied");
    }

    // ---------------- T4: fixed point ---------------------------------
    heading("6. Idempotence");
    check(main5.secondLog.empty(), "a second run on the optimized code removes nothing",
          main5.secondLog.empty() ? "" : "second run still removed code:\n" + main5.secondLog);

    // ---------------- T5: window = 1 ----------------------------------
    heading("7. Window size 1 (only single-instruction rules)");
    {
        RunResult w1 = runPass(path, 1, false);
        std::set<int> expectedNoop;
        for (const auto& kv : expect)
            if (kv.second.remove && kv.second.rule == "noop") expectedNoop.insert(kv.first);

        check(w1.parsed, "program parses and runs with window 1");
        check(w1.removed == expectedNoop, "only [REMOVE:noop] lines are removed",
              "removed: " + setToString(w1.removed) + " | expected: " + setToString(expectedNoop));
        check(w1.removed.size() == tagNoop, "count equals number of noop tags",
              std::to_string(w1.removed.size()) + " vs " + std::to_string(tagNoop));
    }

    // ---------------- T6: window = 0 ----------------------------------
    heading("8. Window size 0 is rejected");
    {
        RunResult w0 = runPass(path, 0, false);
        check(w0.parsed, "run with window 0 does not crash");
        check(w0.removed.empty(), "nothing is removed");
        check(w0.errLog.find("Window size must be greater than zero") != std::string::npos,
              "error message printed to stderr", "stderr: " + trim(w0.errLog));
    }

    // ---------------- T7: larger window -------------------------------
    heading("9. Window size 10 still keeps the semantic [KEEP] cases");
    {
        RunResult w10 = runPass(path, 10, false);
        check(w10.parsed, "program parses and runs with window 10");

        // The two window-boundary cases (C8 and C10) are allowed to change with a wider window;
        // every other [KEEP] line is protected by dependencies, not by distance.
        const std::set<std::string> distanceOnly = {"C8", "C10"};
        std::set<int> wrong;
        for (const auto& kv : expect) {
            if (kv.second.remove) continue;
            bool boundary = false;
            for (const std::string& c : distanceOnly)
                if (kv.second.note.rfind(c + " ", 0) == 0) boundary = true;
            if (!boundary && w10.removed.count(kv.first)) wrong.insert(kv.first);
        }
        check(wrong.empty(), "dependency-protected [KEEP] lines survive a wider window",
              wrong.empty() ? "" : "wrongly removed: " + setToString(wrong));

        std::set<int> missing;
        for (const auto& kv : expect)
            if (kv.second.remove && !w10.removed.count(kv.first)) missing.insert(kv.first);
        check(missing.empty(), "everything removed with window 5 is also removed with window 10",
              missing.empty() ? "" : "missing: " + setToString(missing));
    }

    // ---------------- T8: robustness ----------------------------------
    heading("10. Robustness");
    {
        std::ostringstream capOut, capErr;
        std::streambuf* o = std::cout.rdbuf(capOut.rdbuf());
        std::streambuf* e = std::cerr.rdbuf(capErr.rdbuf());
        bool crashed = false;
        try {
            Peephole_Optimization po;
            po.run({}, WINDOW);
            po.run({nullptr}, WINDOW);
        } catch (...) {
            crashed = true;
        }
        std::cout.rdbuf(o);
        std::cerr.rdbuf(e);

        check(!crashed, "empty block list and nullptr block are handled");
        check(capOut.str().empty() && capErr.str().empty(), "...and print nothing");
    }

    // ---------------- Summary -----------------------------------------
    heading("11. Summary");
    std::map<std::string, int> perReason;
    for (const RemovalRecord& r : main5.records) perReason[r.reason]++;

    std::cout << "Removals by rule (window 5):\n";
    for (const auto& kv : reasonText()) {
        std::cout << "  " << std::left << std::setw(10) << kv.first << std::right
                  << std::setw(3) << perReason[kv.second] << "   " << kv.second << '\n';
    }
    std::cout << "\nTagged lines : " << expect.size()
              << "  (" << tagRemove << " REMOVE, " << tagKeep << " KEEP)\n";
    std::cout << "Instructions : " << main5.totalInstructions << " -> "
              << (main5.totalInstructions - main5.removed.size()) << '\n';
    std::cout << "Checks passed: " << g_pass << "\n";
    std::cout << "Checks failed: " << g_fail << "\n";
    std::cout << (g_fail == 0 ? "\nRESULT: ALL TESTS PASSED\n" : "\nRESULT: SOME TESTS FAILED\n");

    return g_fail == 0 ? 0 : 1;
}
