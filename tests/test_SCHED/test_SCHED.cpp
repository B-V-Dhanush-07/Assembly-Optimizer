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
#include "../../src/Instruction_Scheduling.h"
#include "../../src/AssemblyWriter.h"
#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

// The same assembly file is scheduled for two pipeline models:
//   with forwarding    (ALU result usable by the next instruction, 1 load-use stall)
//   without forwarding (a consumer waits for the producer's write-back)
// Expected results are written in the assembly file itself:
//   # EXPECT_REORDER <label>         the block is reordered in BOTH models
//   # EXPECT_REORDER_NOFWD <label>   reordered only WITHOUT forwarding (unchanged with it)
//   # EXPECT_SAME <label>            the block is left alone in both models
//   # [HOISTX:<label>]               (crossBranch run) the instruction moves above the branch
//                                    into block <label>, in both models
//   # [HOISTX_NOFWD:<label>]         the same, but only without forwarding
//                                    (untagged instructions stay in their block)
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

// ---------------------------------------------------------------------------
// Tags
// ---------------------------------------------------------------------------
enum Expect { Same = 0, ReorderBoth = 1, ReorderNoFwdOnly = 2 };

struct Tags {
    std::map<std::string, Expect> reorder;                   // block label -> expectation
    std::map<int, std::pair<std::string, bool>> hoistx;      // source line -> block it moves into, only without forwarding?
};

static Tags loadTags(const std::string& path) {
    Tags t;
    std::ifstream in(path);
    std::string line;
    int n = 0;
    while (std::getline(in, line)) {
        ++n;
        const std::string s = trim(line);
        if (s.rfind("# EXPECT_REORDER_NOFWD ", 0) == 0) t.reorder[trim(s.substr(23))] = ReorderNoFwdOnly;
        else if (s.rfind("# EXPECT_REORDER ", 0) == 0) t.reorder[trim(s.substr(17))] = ReorderBoth;
        else if (s.rfind("# EXPECT_SAME ", 0) == 0) t.reorder[trim(s.substr(14))] = Same;
        if (s.empty() || s[0] == '#') continue;
        size_t k = line.find("[HOISTX_NOFWD:");
        if (k != std::string::npos) {
            const size_t e = line.find(']', k);
            t.hoistx[n] = {line.substr(k + 14, e - k - 14), true};
            continue;
        }
        k = line.find("[HOISTX:");
        if (k != std::string::npos) {
            const size_t e = line.find(']', k);
            t.hoistx[n] = {line.substr(k + 8, e - k - 8), false};
        }
    }
    return t;
}

// ---------------------------------------------------------------------------
// A tiny RISC-V interpreter (same as in the LICM test, plus amoadd.w)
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
    const std::set<std::string> rtype = {"add", "sub", "mul", "div", "rem", "and", "or", "xor", "sll", "srl", "sra", "slt", "sltu"};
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
            else if (m == "div") v = R[c] == 0 ? -1 : R[b] / R[c];
            else if (m == "rem") v = R[c] == 0 ? R[b] : R[b] % R[c];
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
        } else if (m == "amoadd.w" && o.size() == 3 && reg(o[0], a) && reg(o[1], b)) {
            uint32_t addr;
            if (!address(o[2], addr)) return fail("bad address: " + p.text[pc]);
            const int32_t old = ex.mem.count(addr) ? ex.mem[addr] : 0;
            ex.mem[addr] = old + R[b];
            if (a) R[a] = old;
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
// Independent reference model: registers, memory, latencies
// ---------------------------------------------------------------------------
struct Info {
    std::vector<int> defs, uses;
    bool barrier = false, terminator = false;
    bool load = false, store = false;
    int base = -1, off = 0, width = 4;
    int latency = 1;
};

// Result latency of each instruction kind: the same table the pipeline model of the pass uses.
static Info analyse(const std::string& t, bool fw) {
    Info f;
    const size_t sp = t.find_first_of(" \t");
    const std::string m = sp == std::string::npos ? t : t.substr(0, sp);
    std::vector<std::string> o;
    if (sp != std::string::npos) {
        std::stringstream ss(trim(t.substr(sp)));
        for (std::string item; std::getline(ss, item, ',');) o.push_back(trim(item));
    }
    auto reg = [&](const std::string& n) { return regIndex(n); };
    auto addr = [&](const std::string& s) {
        const size_t l = s.find('('), r = s.find(')');
        if (l == std::string::npos || r == std::string::npos) return;
        f.base = reg(trim(s.substr(l + 1, r - l - 1)));
        f.off = l == 0 ? 0 : static_cast<int>(std::stol(trim(s.substr(0, l)), nullptr, 0));
        if (f.base > 0) f.uses.push_back(f.base);
    };
    if (m == "sw" || m == "sh" || m == "sb") {
        f.store = true;
        f.width = m == "sw" ? 4 : (m == "sh" ? 2 : 1);
        if (o.size() == 2) {
            if (reg(o[0]) > 0) f.uses.push_back(reg(o[0]));
            addr(o[1]);
        }
    } else if (m == "lw" || m == "lh" || m == "lb" || m == "lhu" || m == "lbu") {
        f.load = true;
        f.width = m == "lw" ? 4 : ((m == "lh" || m == "lhu") ? 2 : 1);
        f.latency = fw ? 2 : 3;
        if (o.size() == 2) {
            if (reg(o[0]) > 0) f.defs.push_back(reg(o[0]));
            addr(o[1]);
        }
    } else if (m == "j") {
        f.terminator = true;
    } else if (m == "ret") {
        f.terminator = true;
        f.uses.push_back(1);
    } else if (m == "beq" || m == "bne" || m == "blt" || m == "bge" || m == "bltu" || m == "bgeu" || m == "beqz" || m == "bnez") {
        f.terminator = true;
        for (size_t k = 0; k + 1 < o.size(); ++k)
            if (reg(o[k]) > 0) f.uses.push_back(reg(o[k]));
    } else if (m == "call" || m == "ecall" || m == "ebreak" || m == "fence" || m.rfind("amo", 0) == 0) {
        f.barrier = true;
        f.terminator = (m == "ecall" || m == "ebreak");
    } else {
        if (!o.empty() && reg(o[0]) > 0) f.defs.push_back(reg(o[0]));
        for (size_t k = 1; k < o.size(); ++k)
            if (reg(o[k]) > 0) f.uses.push_back(reg(o[k]));
        f.latency = fw ? 1 : 3;                                  // ALU
        if (m == "mul" || m == "mulh" || m == "mulhu" || m == "mulhsu") f.latency = fw ? 3 : 5;
        if (m == "div" || m == "divu" || m == "rem" || m == "remu") f.latency = fw ? 20 : 22;
    }
    return f;
}

static bool contains(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// In-order single-issue cycles: an instruction issues one cycle after the previous
// one, but not before the results it reads are ready (and a second write to the
// same register may not complete before the first one).
static int cycles(const std::vector<Instruction*>& order, bool fw) {
    std::vector<Info> inf;
    for (Instruction* i : order) inf.push_back(analyse(text(i), fw));
    std::vector<int> issue(order.size(), 0);
    int last = -1;
    for (size_t j = 0; j < order.size(); ++j) {
        int t = last + 1;
        for (size_t i = 0; i < j; ++i) {
            for (int d : inf[i].defs) {
                if (contains(inf[j].uses, d)) t = std::max(t, issue[i] + inf[i].latency);                       // RAW
                if (contains(inf[j].defs, d)) t = std::max(t, issue[i] + std::max(1, inf[i].latency - inf[j].latency + 1));   // WAW
            }
        }
        issue[j] = t;
        last = t;
    }
    return last + 1;
}

// Pairs (a before b in the original order) that may not be swapped.
static bool dependent(const std::vector<Instruction*>& ord, size_t a, size_t b, const std::vector<Info>& inf) {
    const Info& x = inf[a];
    const Info& y = inf[b];
    if (x.barrier || y.barrier || y.terminator) return true;
    for (int d : x.defs) if (contains(y.uses, d) || contains(y.defs, d)) return true;      // RAW, WAW
    for (int d : y.defs) if (contains(x.uses, d)) return true;                             // WAR
    if ((x.load || x.store) && (y.load || y.store) && (x.store || y.store)) {
        if (x.base != y.base || x.base < 0) return true;
        for (size_t k = a + 1; k < b; ++k)
            if (contains(inf[k].defs, x.base)) return true;                                // base changed between
        if (x.off < y.off + y.width && y.off < x.off + x.width) return true;               // overlap
    }
    (void)ord;
    return false;
}

// ---------------------------------------------------------------------------
// One run of the pass on a fresh copy of the program
// ---------------------------------------------------------------------------
struct BlockLog { int before = 0, after = 0; };

struct Run {
    int blocks = 0, instructions = 0, written = 0;
    int reordered = 0, hoisted = 0, saved = 0;
    int secondReordered = 0, secondHoisted = 0;
    std::string log;
    std::set<std::string> issues;
    std::map<std::string, BlockLog> changed;                 // block -> modelled cycles
    std::vector<std::string> moves;                          // printed lines
    std::map<int, std::pair<std::string, std::string>> crossed;   // line -> from, to
    std::map<int, bool> crossedAboveBranch;
    Exec before[2], after[2];
};

static Run runPass(const std::string& path, bool fw, bool crossBranch, bool writeBack) {
    Run run;
    Parser parser;
    parser.parse(path);
    BasicBlockBuilder builder(parser.getLines());
    builder.build();
    ControlFlowGraph cfg(builder.getBlocks());
    cfg.build();

    const Prog beforeProg = linearize(cfg.getBlocks());
    run.blocks = static_cast<int>(cfg.getBlocks().size());

    std::vector<std::pair<BasicBlock*, std::vector<Instruction*>>> snap;
    std::map<Instruction*, BasicBlock*> home;
    std::map<Instruction*, std::string> textOf;
    for (BasicBlock* b : cfg.getBlocks()) {
        snap.push_back({b, b->getInstructions()});
        for (Instruction* i : b->getInstructions()) {
            home[i] = b;
            textOf[i] = text(i);
            ++run.instructions;
        }
    }

    Instruction_Scheduling::Options options;
    options.forwarding = fw;
    options.crossBranch = crossBranch;
    options.verbose = true;

    {
        Instruction_Scheduling pass(cfg, parser, options);
        std::ostringstream captured;
        std::streambuf* old = std::cout.rdbuf(captured.rdbuf());
        pass.run();
        std::cout.rdbuf(old);
        run.log = captured.str();
        run.reordered = pass.getReorderedBlocks();
        run.hoisted = pass.getHoistedCount();
        run.saved = pass.getCyclesSaved();
    }
    {   // a second run must find nothing left to do
        Instruction_Scheduling again(cfg, parser, options);
        std::ostringstream captured;
        std::streambuf* old = std::cout.rdbuf(captured.rdbuf());
        again.run();
        std::cout.rdbuf(old);
        run.secondReordered = again.getReorderedBlocks();
        run.secondHoisted = again.getHoistedCount();
    }

    const Prog afterProg = linearize(cfg.getBlocks());

    // What the pass printed: "[Scheduling] block N (label): X -> Y cycles"
    std::map<std::string, BlockLog> logged;
    {
        std::istringstream in(run.log);
        for (std::string line; std::getline(in, line);) {
            if (line.rfind("[Scheduling", 0) != 0 || line.find("] block") == std::string::npos) continue;
            const size_t a = line.find('('), b = line.find(')'), c = line.find(':', b);
            if (a == std::string::npos || b == std::string::npos || c == std::string::npos) continue;
            BlockLog bl;
            int x = 0, y = 0;
            if (std::sscanf(line.c_str() + c + 1, " %d -> %d", &x, &y) == 2) {
                bl.before = x;
                bl.after = y;
                logged[line.substr(a + 1, b - a - 1)] = bl;
            }
        }
    }

    std::map<Instruction*, int> seen;
    for (auto& entry : snap) {
        BasicBlock* b = entry.first;
        const std::vector<Instruction*>& bef = entry.second;
        const std::vector<Instruction*>& aft = b->getInstructions();
        const std::string name = blockName(b);
        for (Instruction* i : aft) ++seen[i];

        if (!crossBranch) {
            // same instructions, terminator last, every dependence kept
            std::vector<Instruction*> s1 = bef, s2 = aft;
            std::sort(s1.begin(), s1.end());
            std::sort(s2.begin(), s2.end());
            if (s1 != s2) {
                run.issues.insert(name + ": the block lost or gained instructions");
                continue;
            }
            if (!aft.empty() && !bef.empty() && analyse(textOf[bef.back()], fw).terminator && aft.back() != bef.back())
                run.issues.insert(name + ": the terminator is no longer last");
            if (!aft.empty() && b->getLeader() != aft.front())
                run.issues.insert(name + ": the leader is not the first instruction");

            std::vector<Info> inf;
            for (Instruction* i : bef) inf.push_back(analyse(textOf[i], fw));
            std::map<Instruction*, size_t> pos;
            for (size_t k = 0; k < aft.size(); ++k) pos[aft[k]] = k;
            for (size_t i = 0; i < bef.size(); ++i)
                for (size_t j = i + 1; j < bef.size(); ++j)
                    if (dependent(bef, i, j, inf) && pos[bef[i]] > pos[bef[j]])
                        run.issues.insert(name + ": `" + textOf[bef[j]] + "` was moved above `" + textOf[bef[i]] +
                                          "` which it depends on");
        }

        if (bef != aft && !crossBranch) {
            BlockLog bl;
            bl.before = cycles(bef, fw);
            bl.after = cycles(aft, fw);
            run.changed[name] = bl;
            const BlockLog lg = logged.count(name) ? logged[name] : BlockLog();
            if (!logged.count(name)) run.issues.insert(name + ": changed but the pass did not report it");
            else if (lg.before - lg.after != bl.before - bl.after)
                run.issues.insert(name + ": reported " + std::to_string(lg.before - lg.after) + " cycles saved, the independent model counts " +
                                  std::to_string(bl.before - bl.after));
            if (bl.after >= bl.before) run.issues.insert(name + ": the new order is not faster (" + std::to_string(bl.before) + " -> " + std::to_string(bl.after) + ")");
            for (size_t k = 0; k < aft.size(); ++k) {
                size_t old = std::find(bef.begin(), bef.end(), aft[k]) - bef.begin();
                if (old != k) run.moves.push_back(name + "|" + textOf[aft[k]] + "|" + std::to_string(old + 1) + "|" + std::to_string(k + 1));
            }
        } else if (bef == aft && !crossBranch && logged.count(name)) {
            run.issues.insert(name + ": reported as changed but the order is the same");
        }
    }
    for (const auto& kv : seen)
        if (kv.second != 1) run.issues.insert("an instruction appears twice in the program");
    int total = 0;
    for (BasicBlock* b : cfg.getBlocks()) total += static_cast<int>(b->getInstructions().size());
    if (total != run.instructions) run.issues.insert("the instruction count changed: " + std::to_string(run.instructions) + " -> " + std::to_string(total));

    // instructions that changed block (cross-branch hoists)
    for (BasicBlock* b : cfg.getBlocks()) {
        const std::vector<Instruction*>& ins = b->getInstructions();
        for (size_t k = 0; k < ins.size(); ++k) {
            if (home[ins[k]] != b) {
                run.crossed[ins[k]->getLineNumber()] = {blockName(home[ins[k]]), blockName(b)};
                run.crossedAboveBranch[ins[k]->getLineNumber()] = (k + 1 != ins.size());
                run.moves.push_back(blockName(home[ins[k]]) + "|" + textOf[ins[k]] + "|" + blockName(b));
            }
        }
    }
    if (!crossBranch && !run.crossed.empty()) run.issues.insert("an instruction changed block although crossBranch is off");

    for (int k = 0; k < 2; ++k) {
        run.before[k] = execute(beforeProg, k);
        run.after[k] = execute(afterProg, k);
    }

    if (writeBack) {
        const std::filesystem::path outPath = std::filesystem::temp_directory_path() / "sched_test_output.s";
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

static void report(const std::string& title, const Run& a, const Run& b) {
    std::cout << "\n--- " << title << " ---\n";
    std::cout << "Reordered blocks: " << a.reordered << "   modelled cycles saved: " << a.saved
              << "   hoisted above a branch (crossBranch): " << b.hoisted << '\n';
    for (const auto& kv : a.changed)
        std::cout << "  " << kv.first << ": " << kv.second.before << " -> " << kv.second.after << " cycles\n";
    if (a.changed.empty()) std::cout << "  -\n";
    if (!b.crossed.empty()) {
        std::cout << "Hoisted above a branch:\n";
        for (const auto& kv : b.crossed)
            std::cout << "  line " << kv.first << "   " << kv.second.first << " -> " << kv.second.second << '\n';
    }
    std::cout << "Instructions executed (a3=0): " << a.before[0].steps << " -> " << a.after[0].steps
              << "   (a3=1): " << a.before[1].steps << " -> " << a.after[1].steps << '\n';
}

// All checks for one pipeline model.
static void verify(const std::string& model, const Tags& tags, const Run& a, const Run& b, bool fw, bool usingDefault) {
    const std::string tag = "[" + model + "] ";

    // 1. Block expectations
    for (const auto& kv : tags.reorder) {
        const bool changed = a.changed.count(kv.first) == 1;
        const bool shouldChange = kv.second == ReorderBoth || (kv.second == ReorderNoFwdOnly && !fw);
        if (usingDefault)
            check(changed == shouldChange, tag + "block " + kv.first + (shouldChange ? " should be reordered but was not" : " must stay as it is but was reordered"));
    }
    check(a.reordered == static_cast<int>(a.changed.size()),
          tag + "getReorderedBlocks() = " + std::to_string(a.reordered) + " but " + std::to_string(a.changed.size()) + " blocks changed");
    int expectedSaved = 0;
    for (const auto& kv : a.changed) expectedSaved += kv.second.before - kv.second.after;
    check(a.saved == expectedSaved, tag + "getCyclesSaved() = " + std::to_string(a.saved) + ", the blocks add up to " + std::to_string(expectedSaved));
    check(a.hoisted == 0, tag + "crossBranch is off but " + std::to_string(a.hoisted) + " instructions were hoisted");

    // 2. Every block is still correct, a second run changes nothing, the written file is complete
    for (const std::string& s : a.issues) check(false, tag + s);
    for (const std::string& s : b.issues) check(false, tag + "crossBranch: " + s);
    check(a.secondReordered == 0 && a.secondHoisted == 0, tag + "a second run still changed something");
    check(b.secondReordered == 0 && b.secondHoisted == 0, tag + "crossBranch: a second run still changed something");
    check(a.written == a.instructions, tag + "the written file has " + std::to_string(a.written) + " instructions, expected " + std::to_string(a.instructions));

    // 3. Cross-branch hoists
    std::set<int> expected;
    for (const auto& kv : tags.hoistx) {
        const bool shouldHoist = !kv.second.second || !fw;
        if (!shouldHoist) continue;
        expected.insert(kv.first);
        auto it = b.crossed.find(kv.first);
        check(it != b.crossed.end(), tag + "line " + std::to_string(kv.first) + " should be hoisted into " + kv.second.first + " but stayed");
        if (it != b.crossed.end()) {
            check(it->second.second == kv.second.first, tag + "line " + std::to_string(kv.first) + " went to " + it->second.second + ", expected " + kv.second.first);
            check(b.crossedAboveBranch.at(kv.first), tag + "line " + std::to_string(kv.first) + " was placed after the branch");
        }
    }
    for (const auto& kv : b.crossed)
        check(expected.count(kv.first) == 1, tag + "line " + std::to_string(kv.first) + " moved from " + kv.second.first + " to " + kv.second.second + " but must stay");
    check(b.hoisted == static_cast<int>(b.crossed.size()), tag + "getHoistedCount() = " + std::to_string(b.hoisted) + " but " + std::to_string(b.crossed.size()) + " instructions moved");

    // 4. Behaviour: identical results
    for (int k = 0; k < 2; ++k) {
        std::string why;
        const bool okA = sameResult(a.before[k], a.after[k], why);
        check(okA, tag + "a3=" + std::to_string(k) + ": the scheduled program computes something else (" + why + ")");
        why.clear();
        const bool okB = sameResult(b.before[k], b.after[k], why);
        check(okB, tag + "crossBranch, a3=" + std::to_string(k) + ": the scheduled program computes something else (" + why + ")");
        check(a.after[k].steps == a.before[k].steps, tag + "a3=" + std::to_string(k) + ": the number of executed instructions changed");
    }
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_SCHED/Assembly_SCHED.s";
    const bool usingDefault = (argc <= 1);
    const std::string filePath = usingDefault ? defaultPath : argv[1];

    try {
        std::cout << "Input assembly: " << filePath << '\n';

        const Tags tags = loadTags(filePath);
        const Run fa = runPass(filePath, true, false, true);     // with forwarding
        const Run fb = runPass(filePath, true, true, false);     //   + crossBranch
        const Run na = runPass(filePath, false, false, true);    // without forwarding
        const Run nb = runPass(filePath, false, true, false);    //   + crossBranch

        std::cout << "\n========== INSTRUCTION SCHEDULING TEST ==========\n";
        std::cout << "Basic blocks: " << fa.blocks << "   instructions: " << fa.instructions << " (unchanged by scheduling)\n";
        report("with forwarding", fa, fb);
        report("without forwarding", na, nb);

        // Blocks that behave differently in the two models
        std::cout << "\nOnly without forwarding:";
        bool any = false;
        for (const auto& kv : na.changed)
            if (!fa.changed.count(kv.first)) { std::cout << ' ' << kv.first; any = true; }
        std::cout << (any ? "" : " -") << '\n';

        verify("with forwarding", tags, fa, fb, true, usingDefault);
        verify("without forwarding", tags, na, nb, false, usingDefault);
        check(fa.instructions == na.instructions, "the two models see a different program");

        if (usingDefault)
            std::cout << "Expected reorder list checked for both models (" << tags.reorder.size() << " blocks, "
                      << tags.hoistx.size() << " cross-branch hoists).\n";

        std::cout << '\n';
        if (failures == 0) std::cout << "All instruction-scheduling checks passed.\n";
        else std::cerr << failures << " instruction-scheduling check(s) failed.\n";
        std::cout << "\n====== INSTRUCTION SCHEDULING TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "Instruction scheduling test failed: " << e.what() << '\n';
        return 1;
    }
    return failures == 0 ? 0 : 1;
}
