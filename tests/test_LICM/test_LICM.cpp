#include <algorithm>
#include <cstdint>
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
#include "../../src/DominanceBuilder.h"
#include "../../src/Natural_Loopdetection.h"
#include "../../src/Loop_Invariant_Motion.h"
#include "../../src/AssemblyWriter.h"
#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

// Expected results are written in the assembly file itself:
//   # [HOIST:<label>]      must leave its loop and end up in the block that flows into
//                          the loop whose header is <label>
//   # [STAY]               must not move (untagged lines must not move either)
//   # [LOADHOIST:<label>]  a load: stays by default, hoisted when hoistLoads is on
//   # EXPECT_NEW_PREHEADER <label>   this loop needs a NEW preheader block
// The program is executable: it is run before and after the pass with a small
// RISC-V interpreter (inputs a3 = 0 and a3 = 1) and the results must be identical.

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

static std::string blockName(const BasicBlock* block) {
    return block->getLabels().empty() ? "B" + std::to_string(block->getId())
                                      : block->getLabels().front()->getName();
}

static std::string join(const std::set<std::string>& s) {
    std::string r;
    for (const std::string& x : s) r += (r.empty() ? "" : ", ") + x;
    return r.empty() ? "-" : r;
}

// ---------------------------------------------------------------------------
// Tags
// ---------------------------------------------------------------------------
struct Tag {
    enum Kind { Stay, Hoist, LoadHoist } kind = Stay;
    std::string header;
    std::string note;
};

struct Tags {
    std::map<int, Tag> byLine;
    std::set<std::string> newPreheaders;
};

static Tags loadTags(const std::string& path) {
    Tags t;
    std::ifstream in(path);
    int lineNo = 0;
    for (std::string line; std::getline(in, line);) {
        ++lineNo;
        const size_t hash = line.find('#');
        if (hash == std::string::npos) continue;
        const std::string code = trim(line.substr(0, hash));
        const std::string comment = line.substr(hash + 1);

        if (code.empty()) {
            const std::string c = trim(comment);
            if (c.rfind("EXPECT_NEW_PREHEADER", 0) == 0) {
                std::istringstream ss(c.substr(20));
                std::string name;
                if (ss >> name) t.newPreheaders.insert(name);
            }
            continue;
        }

        Tag tag;
        const size_t h = comment.find("[HOIST:");
        const size_t l = comment.find("[LOADHOIST:");
        const size_t s = comment.find("[STAY]");
        if (h != std::string::npos) {
            const size_t close = comment.find(']', h);
            tag.kind = Tag::Hoist;
            tag.header = comment.substr(h + 7, close - (h + 7));
            tag.note = trim(comment.substr(close + 1));
        } else if (l != std::string::npos) {
            const size_t close = comment.find(']', l);
            tag.kind = Tag::LoadHoist;
            tag.header = comment.substr(l + 11, close - (l + 11));
            tag.note = trim(comment.substr(close + 1));
        } else if (s != std::string::npos) {
            tag.kind = Tag::Stay;
            tag.note = trim(comment.substr(s + 6));
        } else {
            continue;
        }
        t.byLine[lineNo] = tag;
    }
    return t;
}

// ---------------------------------------------------------------------------
// Tiny RISC-V interpreter working on the text of the instructions
// ---------------------------------------------------------------------------
struct Prog {
    std::vector<std::string> text;
    std::map<std::string, int> label;
};

static Prog linearize(const std::vector<BasicBlock*>& blocks) {
    Prog p;
    for (BasicBlock* b : blocks) {
        for (Label* l : b->getLabels()) p.label[l->getName()] = static_cast<int>(p.text.size());
        for (Instruction* i : b->getInstructions()) p.text.push_back(text(i));
    }
    return p;
}

static int regIndex(const std::string& n) {
    static std::map<std::string, int> m;
    if (m.empty()) {
        for (int i = 0; i < 32; ++i) m["x" + std::to_string(i)] = i;
        const char* abi[32] = {"zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2", "s0", "s1", "a0", "a1", "a2", "a3", "a4", "a5",
                               "a6", "a7", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"};
        for (int i = 0; i < 32; ++i) m[abi[i]] = i;
    }
    auto it = m.find(n);
    return it == m.end() ? -1 : it->second;
}

struct Exec {
    bool ok = false;
    std::string error;
    long steps = 0;
    int32_t reg[32] = {0};
    std::map<uint32_t, int32_t> mem;
};

static Exec execute(const Prog& p, int32_t a3) {
    Exec ex;
    auto fail = [&](const std::string& msg) {
        ex.error = msg;
        return ex;
    };
    if (!p.label.count("main")) return fail("no main label");

    struct Op {
        std::string m;
        std::vector<std::string> o;
    };
    std::vector<Op> ops;
    for (const std::string& t : p.text) {
        Op op;
        const size_t sp = t.find_first_of(" \t");
        op.m = sp == std::string::npos ? t : t.substr(0, sp);
        if (sp != std::string::npos) {
            std::stringstream ss(trim(t.substr(sp)));
            for (std::string item; std::getline(ss, item, ',');) op.o.push_back(trim(item));
        }
        ops.push_back(op);
    }

    int32_t* R = ex.reg;
    R[2] = 4096;
    R[13] = a3;
    int pc = p.label.at("main");
    const std::set<std::string> rtype = {"add", "sub", "mul", "and", "or", "xor", "sll", "srl", "sra", "slt", "sltu"};
    const std::set<std::string> itype = {"addi", "andi", "ori", "xori", "slli", "srli", "srai", "slti"};
    const std::set<std::string> btype = {"beq", "bne", "blt", "bge", "bltu", "bgeu"};

    while (true) {
        if (pc < 0 || pc >= static_cast<int>(ops.size())) return fail("pc left the program");
        if (++ex.steps > 200000) return fail("step limit exceeded");

        const Op& op = ops[pc];
        const std::string& m = op.m;
        const auto& o = op.o;
        int a = 0, b = 0, c = 0, next = pc + 1;

        auto label = [&](const std::string& l, int& dst) {
            auto it = p.label.find(l);
            if (it == p.label.end()) return false;
            dst = it->second;
            return true;
        };
        auto imm = [&](const std::string& s) { return static_cast<int32_t>(std::stol(s, nullptr, 0)); };
        auto address = [&](const std::string& s, uint32_t& addr) {
            const size_t l = s.find('('), r = s.find(')');
            if (l == std::string::npos || r == std::string::npos) return false;
            const int base = regIndex(trim(s.substr(l + 1, r - l - 1)));
            if (base < 0) return false;
            addr = static_cast<uint32_t>(R[base] + (l == 0 ? 0 : imm(trim(s.substr(0, l)))));
            return true;
        };
        auto reg = [&](const std::string& n, int& idx) {
            idx = regIndex(n);
            return idx >= 0;
        };

        if (m == "nop") {
        } else if (m == "li" && o.size() == 2 && reg(o[0], a)) {
            if (a) R[a] = imm(o[1]);
        } else if (m == "mv" && o.size() == 2 && reg(o[0], a) && reg(o[1], b)) {
            if (a) R[a] = R[b];
        } else if (rtype.count(m) && o.size() == 3 && reg(o[0], a) && reg(o[1], b) && reg(o[2], c)) {
            const uint32_t x = R[b], y = R[c];
            int32_t v = 0;
            if (m == "add") v = static_cast<int32_t>(x + y);
            else if (m == "sub") v = static_cast<int32_t>(x - y);
            else if (m == "mul") v = static_cast<int32_t>(x * y);
            else if (m == "and") v = R[b] & R[c];
            else if (m == "or") v = R[b] | R[c];
            else if (m == "xor") v = R[b] ^ R[c];
            else if (m == "sll") v = static_cast<int32_t>(x << (y & 31));
            else if (m == "srl") v = static_cast<int32_t>(x >> (y & 31));
            else if (m == "sra") v = R[b] >> (y & 31);
            else if (m == "slt") v = R[b] < R[c];
            else if (m == "sltu") v = x < y;
            if (a) R[a] = v;
        } else if (itype.count(m) && o.size() == 3 && reg(o[0], a) && reg(o[1], b)) {
            const int32_t k = imm(o[2]);
            const uint32_t x = R[b];
            int32_t v = 0;
            if (m == "addi") v = static_cast<int32_t>(x + static_cast<uint32_t>(k));
            else if (m == "andi") v = R[b] & k;
            else if (m == "ori") v = R[b] | k;
            else if (m == "xori") v = R[b] ^ k;
            else if (m == "slli") v = static_cast<int32_t>(x << (k & 31));
            else if (m == "srli") v = static_cast<int32_t>(x >> (k & 31));
            else if (m == "srai") v = R[b] >> (k & 31);
            else if (m == "slti") v = R[b] < k;
            if (a) R[a] = v;
        } else if (m == "lw" && o.size() == 2 && reg(o[0], a)) {
            uint32_t addr;
            if (!address(o[1], addr)) return fail("bad address: " + p.text[pc]);
            auto it = ex.mem.find(addr);
            if (a) R[a] = it == ex.mem.end() ? 0 : it->second;
        } else if (m == "sw" && o.size() == 2 && reg(o[0], a)) {
            uint32_t addr;
            if (!address(o[1], addr)) return fail("bad address: " + p.text[pc]);
            ex.mem[addr] = R[a];
        } else if (btype.count(m) && o.size() == 3 && reg(o[0], a) && reg(o[1], b)) {
            bool taken = false;
            if (m == "beq") taken = R[a] == R[b];
            else if (m == "bne") taken = R[a] != R[b];
            else if (m == "blt") taken = R[a] < R[b];
            else if (m == "bge") taken = R[a] >= R[b];
            else if (m == "bltu") taken = static_cast<uint32_t>(R[a]) < static_cast<uint32_t>(R[b]);
            else if (m == "bgeu") taken = static_cast<uint32_t>(R[a]) >= static_cast<uint32_t>(R[b]);
            if (taken && !label(o[2], next)) return fail("unknown label: " + p.text[pc]);
        } else if ((m == "beqz" || m == "bnez") && o.size() == 2 && reg(o[0], a)) {
            const bool taken = (m == "beqz") ? R[a] == 0 : R[a] != 0;
            if (taken && !label(o[1], next)) return fail("unknown label: " + p.text[pc]);
        } else if (m == "j" && o.size() == 1) {
            if (!label(o[0], next)) return fail("unknown label: " + p.text[pc]);
        } else if (m == "call" && o.size() == 1) {
            R[1] = pc + 1;
            if (!label(o[0], next)) return fail("unknown label: " + p.text[pc]);
        } else if (m == "ret") {
            next = R[1];
        } else if (m == "ecall") {
            if (R[17] == 93) {
                ex.ok = true;
                return ex;
            }
            return fail("unsupported ecall");
        } else {
            return fail("the interpreter cannot run: " + p.text[pc]);
        }
        R[0] = 0;
        pc = next;
    }
}

// Same memory and same return registers (a0, s0-s11).
static bool sameResult(const Exec& x, const Exec& y, std::string& why) {
    if (!x.ok || !y.ok) {
        why = "execution failed: " + x.error + " / " + y.error;
        return false;
    }
    for (const auto& kv : x.mem) {
        auto it = y.mem.find(kv.first);
        if (it == y.mem.end() || it->second != kv.second) {
            why = "memory[" + std::to_string(kv.first - 4096) + "+sp] was " + std::to_string(kv.second) + ", now " +
                  (it == y.mem.end() ? std::string("unwritten") : std::to_string(it->second));
            return false;
        }
    }
    if (x.mem.size() != y.mem.size()) {
        why = "different number of memory words written";
        return false;
    }
    for (int r : {10, 8, 9, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27}) {
        if (x.reg[r] != y.reg[r]) {
            why = "register x" + std::to_string(r) + " differs";
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// One run of the pass on a fresh copy of the program
// ---------------------------------------------------------------------------
struct Move {
    std::string text, from, to;
    std::set<std::string> toSuccessors;
};

struct Run {
    int returned = 0;
    std::string log;
    std::map<int, Move> moved;                       // source line -> where it went
    std::set<int> present;                           // source lines of all instructions
    size_t blocksBefore = 0, blocksAfter = 0;
    size_t instructionsBefore = 0, instructionsAfter = 0;
    std::map<std::string, std::vector<std::string>> outsidePreds;   // loop header -> blocks entering it from outside
    std::set<std::string> structural;
    Exec before[2], after[2];
    size_t written = 0;
};

static Run runLICM(const std::string& path, bool hoistLoads, bool writeBack) {
    Run run;
    Parser parser;
    parser.parse(path);
    BasicBlockBuilder builder(parser.getLines());
    builder.build();
    ControlFlowGraph cfg(builder.getBlocks());
    cfg.build();

    const Prog before = linearize(cfg.getBlocks());
    run.blocksBefore = cfg.getBlocks().size();

    std::map<Instruction*, BasicBlock*> blockBefore;
    std::map<Instruction*, int> lineOf;
    std::map<Instruction*, std::string> textOf;
    for (BasicBlock* b : cfg.getBlocks()) {
        for (Instruction* i : b->getInstructions()) {
            blockBefore[i] = b;
            lineOf[i] = i->getLineNumber();
            textOf[i] = text(i);
            run.present.insert(i->getLineNumber());
            ++run.instructionsBefore;
        }
    }

    Loop_Invariant_Motion::Options options;
    options.hoistLoads = hoistLoads;
    options.verbose = true;
    Loop_Invariant_Motion licm(cfg, options);   // owns the new blocks: keep it alive

    std::ostringstream captured;
    std::streambuf* old = std::cout.rdbuf(captured.rdbuf());
    run.returned = licm.run();
    std::cout.rdbuf(old);
    run.log = captured.str();

    const Prog after = linearize(cfg.getBlocks());
    run.blocksAfter = cfg.getBlocks().size();

    std::set<std::string> labels;
    for (BasicBlock* b : cfg.getBlocks())
        for (Label* l : b->getLabels()) labels.insert(l->getName());

    std::map<Instruction*, BasicBlock*> blockAfter;
    std::map<Instruction*, int> times;
    for (BasicBlock* b : cfg.getBlocks()) {
        const std::vector<Instruction*>& ins = b->getInstructions();
        if (ins.empty()) {
            run.structural.insert(blockName(b) + " is empty");
            continue;
        }
        if (b->getLeader() != ins.front()) run.structural.insert("the leader of " + blockName(b) + " is not its first instruction");
        for (size_t k = 0; k < ins.size(); ++k) {
            blockAfter[ins[k]] = b;
            ++times[ins[k]];
            ++run.instructionsAfter;
            if (ins[k]->getIsJump() && k + 1 != ins.size()) run.structural.insert("a jump/branch is not last in " + blockName(b));
        }
        const std::string target = ins.back()->getJumpTarget();
        if (!target.empty() && !labels.count(target)) run.structural.insert("dangling jump target " + target + " in " + blockName(b));
    }
    for (const auto& kv : times)
        if (kv.second != 1) run.structural.insert("an instruction appears twice in the program");

    for (const auto& kv : blockBefore) {
        auto it = blockAfter.find(kv.first);
        if (it == blockAfter.end()) {
            // only a jump that was replaced by a redirected copy may disappear
            if (!kv.first->getIsJump()) run.structural.insert("instruction lost: " + textOf[kv.first]);
            continue;
        }
        if (it->second != kv.second) {
            Move m;
            m.text = textOf[kv.first];
            m.from = blockName(kv.second);
            m.to = blockName(it->second);
            for (BasicBlock* s : it->second->getSuccessors()) m.toSuccessors.insert(blockName(s));
            run.moved[lineOf[kv.first]] = m;
        }
    }

    {
        DominanceBuilder db(cfg);
        db.build();
        Natural_Loopdetection nld(cfg, db.getDominances());
        nld.detect();
        for (const NaturalLoop& l : nld.getLoops()) {
            std::vector<std::string> outside;
            for (BasicBlock* p : l.header->getPredecessors())
                if (!l.blocks.count(p)) outside.push_back(blockName(p));
            run.outsidePreds[blockName(l.header)] = outside;
        }
    }

    for (int k = 0; k < 2; ++k) {
        run.before[k] = execute(before, k);
        run.after[k] = execute(after, k);
    }

    if (writeBack) {
        const std::filesystem::path outPath = std::filesystem::temp_directory_path() / "licm_test_output.s";
        AssemblyWriter::Options wo;
        wo.header = "# Optimized by Assembly-Optimizer";
        AssemblyWriter writer(parser, cfg, wo);
        std::string error;
        check(writer.writeToFile(outPath.string(), &error), "could not write the output: " + error);

        Parser outParser;
        outParser.parse(outPath.string());
        for (const AssemblyLine* line : outParser.getLines())
            if (dynamic_cast<const Instruction*>(line) != nullptr) ++run.written;
        std::error_code ignored;
        std::filesystem::remove(outPath, ignored);
    }
    return run;
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_LICM/Assembly_LICM.s";
    const bool usingDefault = (argc <= 1);
    const std::string filePath = usingDefault ? defaultPath : argv[1];

    try {
        std::cout << "Input assembly: " << filePath << '\n';

        const Tags tags = loadTags(filePath);
        const Run a = runLICM(filePath, false, true);    // default options
        const Run b = runLICM(filePath, true, false);    // hoistLoads = true

        std::cout << "\n========== LOOP-INVARIANT CODE MOTION TEST ==========\n";
        std::cout << "Basic blocks: " << a.blocksBefore << " -> " << a.blocksAfter << "   new preheaders: "
                  << (a.blocksAfter - a.blocksBefore) << '\n';

        std::cout << "\nHoisted instructions:\n";
        for (const auto& kv : a.moved) {
            std::cout << "  " << kv.second.text << "   " << kv.second.from << " -> " << kv.second.to << '\n';
        }
        if (a.moved.empty()) std::cout << "  -\n";
        for (const auto& kv : b.moved) {
            if (!a.moved.count(kv.first)) {
                std::cout << "  " << kv.second.text << "   " << kv.second.from << " -> " << kv.second.to
                          << "   (only with hoistLoads)\n";
            }
        }

        std::cout << "\nInstructions: " << a.instructionsBefore << " -> " << a.instructionsAfter << '\n';
        std::cout << "Instructions in the written file: " << a.written << '\n';
        std::cout << "Instructions executed (a3=0): " << a.before[0].steps << " -> " << a.after[0].steps
                  << "   (a3=1): " << a.before[1].steps << " -> " << a.after[1].steps << '\n';

        // 1. Every tagged line, default options.
        size_t tagHoist = 0, tagLoad = 0;
        for (const auto& kv : tags.byLine) {
            const int line = kv.first;
            const Tag& t = kv.second;
            if (!a.present.count(line)) {
                check(false, "line " + std::to_string(line) + ": the tag is not on an instruction");
                continue;
            }
            const bool moved = a.moved.count(line) == 1;
            const std::string name = "line " + std::to_string(line);

            if (t.kind == Tag::Hoist) {
                ++tagHoist;
                check(moved, name + " `" + (moved ? a.moved.at(line).text : "") + "` should be hoisted (" + t.note + ") but did not move");
                if (moved) {
                    const Move& m = a.moved.at(line);
                    check(m.toSuccessors == std::set<std::string>{t.header},
                          name + " `" + m.text + "` went to " + m.to + " (flows into {" + join(m.toSuccessors) +
                              "}), expected a block flowing only into " + t.header);
                }
            } else {
                if (t.kind == Tag::LoadHoist) ++tagLoad;
                check(!moved, name + " `" + (moved ? a.moved.at(line).text : "") + "` must stay (" + t.note + ") but moved to " +
                                  (moved ? a.moved.at(line).to : ""));
            }
        }
        for (const auto& kv : a.moved)
            check(tags.byLine.count(kv.first) == 1 && tags.byLine.at(kv.first).kind != Tag::Stay,
                  "line " + std::to_string(kv.first) + " `" + kv.second.text + "` moved but is not tagged [HOIST]");
        check(a.moved.size() == tagHoist, "moved " + std::to_string(a.moved.size()) + " instructions, the file tags " +
                                              std::to_string(tagHoist));

        // 2. hoistLoads = true: the loads tagged [LOADHOIST] move as well, nothing else changes.
        for (const auto& kv : tags.byLine) {
            if (kv.second.kind != Tag::LoadHoist) continue;
            const bool moved = b.moved.count(kv.first) == 1;
            check(moved, "hoistLoads: line " + std::to_string(kv.first) + " (" + kv.second.note + ") was not hoisted");
            if (moved)
                check(b.moved.at(kv.first).toSuccessors == std::set<std::string>{kv.second.header},
                      "hoistLoads: line " + std::to_string(kv.first) + " went to the wrong block");
        }
        check(b.moved.size() == tagHoist + tagLoad, "hoistLoads: moved " + std::to_string(b.moved.size()) +
                                                         " instructions, expected " + std::to_string(tagHoist + tagLoad));

        // 3. The log agrees with what moved.
        {
            size_t events = 0;
            std::set<int> lines;
            std::istringstream in(a.log);
            bool next = false;
            for (std::string s; std::getline(in, s);) {
                if (s.find("[Loop Invariant Code Motion] Instruction hoisted") != std::string::npos) {
                    ++events;
                    next = true;
                } else if (next && s.rfind("  Line: ", 0) == 0) {
                    lines.insert(std::stoi(s.substr(8)));
                    next = false;
                }
            }
            std::set<int> movedLines;
            for (const auto& kv : a.moved) movedLines.insert(kv.first);
            check(static_cast<int>(events) == a.returned, "run() returned " + std::to_string(a.returned) + " but printed " +
                                                              std::to_string(events) + " hoists");
            check(lines == movedLines, "the lines printed by the pass differ from the lines that moved");
        }

        // 4. Preheaders.
        check(a.blocksAfter - a.blocksBefore == tags.newPreheaders.size(),
              "created " + std::to_string(a.blocksAfter - a.blocksBefore) + " new blocks, the file expects " +
                  std::to_string(tags.newPreheaders.size()));
        std::set<std::string> headers;
        for (const auto& kv : tags.byLine)
            if (kv.second.kind == Tag::Hoist) headers.insert(kv.second.header);
        for (const std::string& h : headers) {
            auto it = a.outsidePreds.find(h);
            if (it == a.outsidePreds.end()) {
                check(false, "loop " + h + " no longer exists after the pass");
                continue;
            }
            check(it->second.size() == 1, "loop " + h + " is entered from " + std::to_string(it->second.size()) +
                                              " blocks, it must be exactly one (the preheader)");
            if (it->second.size() == 1 && tags.newPreheaders.count(h))
                check(it->second[0].rfind(".L_preheader", 0) == 0,
                      "loop " + h + " should be entered through a new .L_preheader block, not " + it->second[0]);
        }

        // 5. Structure.
        for (const std::string& s : a.structural) check(false, s);
        for (const std::string& s : b.structural) check(false, "hoistLoads: " + s);
        check(a.written == a.instructionsAfter, "the written file has " + std::to_string(a.written) +
                                                    " instructions, expected " + std::to_string(a.instructionsAfter));

        // 6. Behaviour: same results, fewer instructions executed.
        for (int k = 0; k < 2; ++k) {
            std::string why;
            check(sameResult(a.before[k], a.after[k], why), "a3=" + std::to_string(k) + ": the optimized program computes something else (" + why + ")");
            check(sameResult(b.before[k], b.after[k], why), "hoistLoads, a3=" + std::to_string(k) + ": the optimized program computes something else (" + why + ")");
            check(a.after[k].steps < a.before[k].steps, "a3=" + std::to_string(k) + ": no instruction was saved at run time");
        }
        check(b.after[0].steps < a.after[0].steps, "hoisting the load saved no further instruction at run time");

        if (usingDefault)
            std::cout << "Expected hoist list checked for the default input (" << tagHoist << " hoists, " << tagLoad
                      << " load only with hoistLoads, " << tags.newPreheaders.size() << " new preheaders).\n";

        std::cout << '\n';
        if (failures == 0) {
            std::cout << "All loop-invariant-code-motion checks passed.\n";
        } else {
            std::cerr << failures << " loop-invariant-code-motion check(s) failed.\n";
        }
        std::cout << "\n====== LOOP-INVARIANT CODE MOTION TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "Loop-invariant code motion test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
