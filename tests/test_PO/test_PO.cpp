#include <algorithm>
#include <exception>
#include <filesystem>
#include <fstream>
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
#include "../../src/Peephole_Optimization.h"
#include "../../src/AssemblyWriter.h"
#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

// Expected results are written in the assembly file itself:
//   # [REMOVE:<rule>]   this line must be removed, by that rule
//   # [KEEP]            this line must stay (untagged lines must stay too)
//   # [OPTIONAL]        removing it is fine, keeping it is fine (a missed optimization, same meaning)
// rules: noop deaddef copy dup reload deadstore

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

static std::string text(Instruction* i) {
    const std::string raw = i->getRawLine();
    return trim(raw.substr(0, raw.find('#')));
}

static const std::map<std::string, std::string>& reasonOf() {
    static const std::map<std::string, std::string> m = {
        {"noop", "no-op / result discarded"},
        {"deaddef", "result overwritten before it is read"},
        {"copy", "redundant copy (registers already equal)"},
        {"dup", "same computation repeated with unchanged inputs"},
        {"reload", "reload of a value still held in the register"},
        {"deadstore", "store overwritten before it is read"}};
    return m;
}

struct Expect {
    bool remove = false;
    bool optional = false;
    std::string rule;
    std::string note;
};

static std::map<int, Expect> loadExpectations(const std::string& path) {
    std::map<int, Expect> result;
    std::ifstream in(path);
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const size_t hash = line.find('#');
        if (hash == std::string::npos || trim(line.substr(0, hash)).empty()) continue;
        const std::string comment = line.substr(hash + 1);
        Expect e;
        const size_t r = comment.find("[REMOVE:");
        const size_t k = comment.find("[KEEP]");
        const size_t o = comment.find("[OPTIONAL]");
        if (o != std::string::npos) {
            e.optional = true;
            e.note = trim(comment.substr(o + 10));
            result[lineNo] = e;
        } else if (r != std::string::npos) {
            const size_t close = comment.find(']', r);
            e.remove = true;
            e.rule = comment.substr(r + 8, close - (r + 8));
            e.note = trim(comment.substr(close + 1));
            result[lineNo] = e;
        } else if (k != std::string::npos) {
            e.note = trim(comment.substr(k + 6));
            result[lineNo] = e;
        }
    }
    return result;
}

struct RunResult {
    std::set<int> removed;                    // source lines
    std::map<int, std::string> reason;        // source line -> reason printed by the pass
    std::map<int, std::string> where;         // source line -> "B<id>: <text>"
    std::string log, err;
    size_t before = 0, after = 0;
    size_t blocks = 0;
    bool leadersOk = true, orderOk = true, nonEmpty = true;
};

// Runs the pass on a fresh copy of the program.
static RunResult runPass(const std::string& path, size_t window) {
    RunResult r;
    Parser parser;
    parser.parse(path);
    BasicBlockBuilder builder(parser.getLines());
    builder.build();
    ControlFlowGraph cfg(builder.getBlocks());
    cfg.build();
    const std::vector<BasicBlock*> blocks = cfg.getBlocks();
    r.blocks = blocks.size();

    std::map<BasicBlock*, std::vector<Instruction*>> before;
    std::map<BasicBlock*, Instruction*> leader;
    for (BasicBlock* b : blocks) {
        before[b] = b->getInstructions();
        leader[b] = b->getLeader();
        for (Instruction* i : b->getInstructions()) {
            r.where[i->getLineNumber()] = "B" + std::to_string(b->getId()) + ": " + text(i);
            ++r.before;
        }
    }

    std::ostringstream out, err;
    std::streambuf* oldOut = std::cout.rdbuf(out.rdbuf());
    std::streambuf* oldErr = std::cerr.rdbuf(err.rdbuf());
    Peephole_Optimization().run(blocks, window);
    std::cout.rdbuf(oldOut);
    std::cerr.rdbuf(oldErr);
    r.log = out.str();
    r.err = err.str();

    int line = -1;
    std::istringstream in(r.log);
    for (std::string s; std::getline(in, s);) {
        if (s.rfind("  Line: ", 0) == 0) line = std::stoi(s.substr(8));
        else if (s.rfind("  Reason: ", 0) == 0) r.reason[line] = s.substr(10);
    }

    for (BasicBlock* b : blocks) {
        const std::vector<Instruction*>& now = b->getInstructions();
        const std::set<Instruction*> nowSet(now.begin(), now.end());
        std::vector<Instruction*> expectedOrder;
        for (Instruction* i : before[b]) {
            if (nowSet.count(i)) expectedOrder.push_back(i);
            else r.removed.insert(i->getLineNumber());
        }
        r.after += now.size();
        if (now.empty()) r.nonEmpty = false;
        if (now != expectedOrder) r.orderOk = false;
        if (b->getLeader() != leader[b] || now.empty() || now.front() != leader[b]) r.leadersOk = false;
    }
    return r;
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_PO/Assembly_PO.s";
    const std::string filePath = (argc <= 1) ? defaultPath : argv[1];

    try {
        std::cout << "Input assembly: " << filePath << '\n';

        const std::map<int, Expect> expect = loadExpectations(filePath);
        const RunResult w5 = runPass(filePath, 5);

        std::cout << "\n========== PEEPHOLE OPTIMIZATION TEST ==========\n";
        std::cout << "Basic blocks: " << w5.blocks << "   window size: 5\n";
        std::cout << "\nRemoved instructions:\n";
        std::map<std::string, int> perReason;
        for (int line : w5.removed) {
            const std::string why = w5.reason.count(line) ? w5.reason.at(line) : "?";
            std::cout << "  " << w5.where.at(line) << "   (" << why << ")\n";
            ++perReason[why];
        }
        if (w5.removed.empty()) std::cout << "  -\n";
        std::cout << "\nInstructions: " << w5.before << " -> " << w5.after << '\n';

        // 1. Every tagged line.
        size_t tagRemove = 0, tagNoop = 0;
        for (const auto& kv : expect) {
            const int line = kv.first;
            const Expect& e = kv.second;
            if (!w5.where.count(line)) {
                check(false, "line " + std::to_string(line) + ": the tag is not on an instruction");
                continue;
            }
            const bool gone = w5.removed.count(line) == 1;
            const std::string name = "line " + std::to_string(line) + " `" + w5.where.at(line) + "`";
            if (e.optional) {
                continue;
            }
            if (e.remove) {
                ++tagRemove;
                if (e.rule == "noop") ++tagNoop;
                const auto expectedReason = reasonOf().find(e.rule);
                check(expectedReason != reasonOf().end(), name + ": unknown rule " + e.rule);
                check(gone, name + " should be removed (" + e.note + ") but was kept");
                if (gone && expectedReason != reasonOf().end() && w5.reason.count(line)) {
                    check(w5.reason.at(line) == expectedReason->second,
                          name + " removed for the wrong reason: " + w5.reason.at(line));
                }
            } else {
                check(!gone, name + " must be kept (" + e.note + ") but was removed");
            }
        }
        size_t removedRequired = 0;
        for (int line : w5.removed) {
            const bool optional = expect.count(line) == 1 && expect.at(line).optional;
            check(optional || expect.count(line) == 1, "line " + std::to_string(line) + " `" + w5.where.at(line) +
                                                           "` was removed but is not tagged [REMOVE]");
            if (!optional) ++removedRequired;
        }
        check(removedRequired == tagRemove, "removed " + std::to_string(removedRequired) +
                                                " instructions, the file tags " + std::to_string(tagRemove));

        // 2. The log agrees with what happened.
        {
            std::set<int> logged;
            for (const auto& kv : w5.reason) logged.insert(kv.first);
            check(logged == w5.removed, "the lines printed by the pass differ from the lines removed");
            check(w5.err.empty(), "the pass wrote to stderr on a normal run: " + trim(w5.err));
        }

        // 3. Structure.
        check(w5.leadersOk, "a block leader was removed or is no longer first");
        check(w5.orderOk, "surviving instructions changed order");
        check(w5.nonEmpty, "a block was emptied");

        // 4. A second run removes nothing (checked on the same blocks).
        {
            Parser parser;
            parser.parse(filePath);
            BasicBlockBuilder builder(parser.getLines());
            builder.build();
            ControlFlowGraph cfg(builder.getBlocks());
            cfg.build();

            std::ostringstream sink;
            std::streambuf* saved = std::cout.rdbuf(sink.rdbuf());
            Peephole_Optimization().run(cfg.getBlocks(), 5);
            const std::string first = sink.str();
            sink.str("");
            Peephole_Optimization().run(cfg.getBlocks(), 5);
            std::cout.rdbuf(saved);
            check(sink.str().empty(), "a second run removed more instructions");

            // 5. End to end: write the program and read it back.
            const std::filesystem::path outPath = std::filesystem::temp_directory_path() / "po_test_output.s";
            AssemblyWriter::Options options;
            options.header = "# Optimized by Assembly-Optimizer";
            AssemblyWriter writer(parser, cfg, options);
            std::string error;
            check(writer.writeToFile(outPath.string(), &error), "could not write the output: " + error);

            Parser outParser;
            outParser.parse(outPath.string());
            size_t written = 0;
            for (const AssemblyLine* line : outParser.getLines())
                if (dynamic_cast<const Instruction*>(line) != nullptr) ++written;
            std::cout << "Instructions in the written file: " << written << '\n';
            check(written == w5.after, "the written file has " + std::to_string(written) +
                                           " instructions, expected " + std::to_string(w5.after));
            std::error_code ignored;
            std::filesystem::remove(outPath, ignored);
        }

        // 6. Window size.
        {
            const RunResult w1 = runPass(filePath, 1);
            std::set<int> noop;
            for (const auto& kv : expect)
                if (kv.second.remove && kv.second.rule == "noop") noop.insert(kv.first);
            std::set<int> w1Required;
            for (int line : w1.removed)
                if (!(expect.count(line) == 1 && expect.at(line).optional)) w1Required.insert(line);
            check(w1Required == noop, "window 1 must remove only the single-instruction no-ops (removed " +
                                          std::to_string(w1Required.size()) + ", expected " +
                                          std::to_string(noop.size()) + ")");

            const RunResult w0 = runPass(filePath, 0);
            check(w0.removed.empty(), "window 0 must remove nothing");
            check(w0.err.find("Window size must be greater than zero") != std::string::npos,
                  "window 0 must print the 'Window size must be greater than zero' error");

            std::ostringstream sink;
            std::streambuf* saved = std::cout.rdbuf(sink.rdbuf());
            Peephole_Optimization().run({}, 5);
            Peephole_Optimization().run({nullptr}, 5);
            std::cout.rdbuf(saved);
            check(sink.str().empty(), "an empty block list / null block must be ignored silently");
            std::cout << "Window 1 removes " << w1.removed.size() << " of " << w5.removed.size()
                      << " (single-instruction rules only); window 0 is rejected.\n";
        }

        std::cout << "Expected removal list checked for the default input (" << tagRemove << " removals, "
                  << (expect.size() - tagRemove) << " tagged keeps/optional).\n";

        std::cout << '\n';
        if (failures == 0) {
            std::cout << "All peephole-optimization checks passed.\n";
        } else {
            std::cerr << failures << " peephole-optimization check(s) failed.\n";
        }
        std::cout << "\n====== PEEPHOLE OPTIMIZATION TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "Peephole optimization test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
