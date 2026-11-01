#include <algorithm>
#include <cstdint>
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
#include "../../src/ExtendedBasicBlock.h"
#include "../../src/ExtendedBasicBlockBuilder.h"
#include "../../src/Elim_Common_SubExp.h"
#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

static int failures = 0;
static int warnings = 0;

static void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        ++failures;
    }
}

static void warn(const std::string& message) {
    std::cout << "WARNING: " << message << '\n';
    ++warnings;
}

static std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

static std::string stripComment(const std::string& s) {
    return trim(s.substr(0, s.find('#')));
}

static std::string squash(const std::string& s) {
    std::stringstream in(s);
    std::string token, out;
    while (in >> token) out += (out.empty() ? "" : " ") + token;
    return out;
}

static std::string blockName(const BasicBlock* block) {
    std::string name = "B" + std::to_string(block->getId());
    if (!block->getLabels().empty()) {
        name += " (" + block->getLabels().front()->getName() + ")";
    }
    return name;
}

// ---------------------------------------------------------------------------
// Text helpers (registers are compared by ABI name).
// ---------------------------------------------------------------------------
static const std::set<std::string>& registerNames() {
    static const std::set<std::string> names = [] {
        std::set<std::string> s = {"zero", "ra", "sp", "gp", "tp", "fp", "s0", "s1"};
        for (int i = 0; i <= 6; ++i) s.insert("t" + std::to_string(i));
        for (int i = 0; i <= 7; ++i) s.insert("a" + std::to_string(i));
        for (int i = 2; i <= 11; ++i) s.insert("s" + std::to_string(i));
        for (int i = 0; i <= 31; ++i) s.insert("x" + std::to_string(i));
        return s;
    }();
    return names;
}

static bool isReg(const std::string& token) {
    return registerNames().count(token) == 1;
}

static std::string abi(const std::string& token) {
    if (!isReg(token)) return token;
    const std::string normalised = Instruction::normalizeRegister(token);
    return normalised.empty() ? token : normalised;
}

struct Parsed {
    std::string mnemonic;
    std::vector<std::string> ops;
};

static Parsed split(const std::string& rawText) {
    Parsed p;
    const std::string text = stripComment(rawText);
    const size_t space = text.find_first_of(" \t");
    p.mnemonic = text.substr(0, space);

    if (space != std::string::npos) {
        std::stringstream rest(text.substr(space));
        std::string operand;
        while (std::getline(rest, operand, ',')) p.ops.push_back(trim(operand));
    }
    return p;
}

static bool memParts(const std::string& op, std::string& off, std::string& reg) {
    const size_t l = op.find('('), r = op.find(')');
    if (l == std::string::npos || r == std::string::npos || r < l) return false;
    off = trim(op.substr(0, l));
    reg = trim(op.substr(l + 1, r - l - 1));
    return true;
}

static std::string canon(const std::string& rawText) {
    const Parsed p = split(rawText);
    std::string out = p.mnemonic;
    for (size_t i = 0; i < p.ops.size(); ++i) {
        std::string off, reg;
        std::string operand = memParts(p.ops[i], off, reg) ? off + "(" + abi(reg) + ")" : abi(p.ops[i]);
        out += (i == 0 ? " " : ", ") + operand;
    }
    return out;
}

static bool parseInt(const std::string& s, long long& value) {
    try {
        size_t used = 0;
        value = std::stoll(trim(s), &used, 0);
        return used == trim(s).size();
    } catch (...) {
        return false;
    }
}

static bool isLoad(const std::string& m) {
    static const std::set<std::string> loads = {"lb", "lh", "lw", "ld", "lbu", "lhu", "lwu"};
    return loads.count(m) == 1;
}

static bool isStore(const std::string& m) {
    static const std::set<std::string> stores = {"sb", "sh", "sw", "sd"};
    return stores.count(m) == 1;
}

// Atomics and fences also change or order memory.
static bool isOtherMemoryWriter(const std::string& m) {
    return m.rfind("amo", 0) == 0 || m.rfind("sc.", 0) == 0 || m.rfind("fence", 0) == 0;
}

static bool isCommutative(const std::string& m) {
    static const std::set<std::string> c = {"add", "mul", "and", "or", "xor", "addw", "mulw"};
    return c.count(m) == 1;
}

// The instructions the pass is meant to treat as computations (written from its documentation).
static bool isEligible(const std::string& m) {
    static const std::set<std::string> ops = {
        "add", "sub", "mul", "div", "divu", "rem", "remu", "and", "or", "xor", "sll", "srl", "sra", "slt", "sltu",
        "addw", "subw", "mulw", "divw", "divuw", "remw", "remuw", "sllw", "srlw", "sraw",
        "addi", "xori", "ori", "andi", "slli", "srli", "srai", "slti", "sltiu", "addiw", "slliw", "srliw", "sraiw",
        "lui", "li", "mv"};
    return ops.count(m) == 1 || isLoad(m);
}

static const std::vector<std::string>& callerSaved() {
    static const std::vector<std::string> regs = {"ra", "t0", "t1", "t2", "t3", "t4", "t5", "t6",
                                                  "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7"};
    return regs;
}

// ---------------------------------------------------------------------------
// Reference value numbering, built differently from the pass: every register maps to a
// symbolic expression text such as "add(init:t0,init:t1)", so two registers hold the same
// value exactly when their texts are equal. No counters are involved.
// ---------------------------------------------------------------------------
struct State {
    std::map<std::string, std::string> value;       // register -> expression
    std::map<std::string, std::string> holder;      // computation key -> register holding it
    int fresh = 0;
    int epoch = 0;                                  // changes whenever memory may have changed
};

static std::string exprOf(const State& s, const std::string& reg) {
    const std::string r = abi(reg);
    if (r == "zero") return "zero";
    auto it = s.value.find(r);
    return it == s.value.end() ? "init:" + r : it->second;
}

static void kill(State& s, const std::string& reg) {
    for (auto it = s.holder.begin(); it != s.holder.end();) {
        if (it->second == reg) it = s.holder.erase(it);
        else ++it;
    }
    s.value[reg] = "u" + std::to_string(s.fresh++);
}

// `numericImm` also treats 5 and 0x5 as the same constant (used for the "missed chance" warnings).
static std::string immText(const std::string& text, bool numericImm) {
    long long v = 0;
    if (numericImm && parseInt(text, v)) return std::to_string(v);
    return text;
}

static std::string step(const std::string& rawText, bool isCall, State& s, bool numericImm) {
    const Parsed p = split(rawText);
    const std::string& m = p.mnemonic;

    if (isCall || m == "call" || m == "tail") {
        ++s.epoch;
        for (const std::string& r : callerSaved()) kill(s, r);
        return canon(rawText);
    }
    if (m == "ecall") {
        ++s.epoch;
        kill(s, "a0");
        kill(s, "a1");
        return canon(rawText);
    }
    if (isStore(m) || m == "fence" || m == "fence.i") {
        ++s.epoch;
        return canon(rawText);
    }
    if (isOtherMemoryWriter(m)) {
        ++s.epoch;
        if (!p.ops.empty() && isReg(p.ops[0])) kill(s, abi(p.ops[0]));
        return canon(rawText);
    }

    // Only register-writing instructions remain; the first operand is the destination.
    static const std::set<std::string> noDest = {"beq", "bne", "blt", "bge", "bltu", "bgeu", "beqz", "bnez", "blez",
                                                 "bgez", "bltz", "bgtz", "bgt", "ble", "bgtu", "bleu", "j", "jr",
                                                 "ret", "ebreak", "nop"};
    if (noDest.count(m) || p.ops.empty() || !isReg(p.ops[0])) return canon(rawText);

    const std::string dest = abi(p.ops[0]);

    if (!isEligible(m) || dest == "zero") {
        if (dest != "zero") kill(s, dest);
        return canon(rawText);
    }

    // The key says WHAT is computed, in terms of the operand values.
    std::string key, value;

    if (m == "mv" && p.ops.size() == 2) {
        value = exprOf(s, p.ops[1]);
        key = "mv(" + value + ")";
    } else if (m == "li" && p.ops.size() == 2) {
        value = "c:" + immText(p.ops[1], numericImm);
        key = "li(" + immText(p.ops[1], numericImm) + ")";
    } else if (m == "lui" && p.ops.size() == 2) {
        key = value = "lui(" + immText(p.ops[1], numericImm) + ")";
    } else if (isLoad(m) && p.ops.size() == 2) {
        std::string off, base;
        memParts(p.ops[1], off, base);
        key = value = "LOAD#" + std::to_string(s.epoch) + "(" + m + "," + exprOf(s, base) + "," + immText(off, numericImm) + ")";
    } else if (p.ops.size() == 3) {
        std::string a = exprOf(s, p.ops[1]);
        if (isReg(p.ops[2])) {
            std::string b = exprOf(s, p.ops[2]);
            if (isCommutative(m) && b < a) std::swap(a, b);
            key = value = m + "(" + a + "," + b + ")";
        } else {
            key = value = m + "(" + a + "," + immText(p.ops[2], numericImm) + ")";
        }
    } else {
        kill(s, dest);
        return canon(rawText);
    }

    auto found = s.holder.find(key);
    if (found != s.holder.end() && found->second != dest) {
        const std::string h = found->second;
        const std::string heldValue = exprOf(s, h);
        kill(s, dest);
        s.value[dest] = heldValue;
        return "mv " + dest + ", " + h;
    }

    kill(s, dest);
    s.value[dest] = value;
    s.holder[key] = dest;
    return canon(rawText);
}

static std::map<const Instruction*, std::string>
reference(const std::vector<ExtendedBasicBlock>& ebbs, bool numericImm) {
    std::map<const Instruction*, std::string> result;

    for (const ExtendedBasicBlock& ebb : ebbs) {
        const BlockSet& members = ebb.getBlocks();
        std::map<const BasicBlock*, State> out;
        std::set<const BasicBlock*> done;

        std::vector<BasicBlock*> work = {ebb.getLeader()};
        while (!work.empty()) {
            BasicBlock* block = work.back();
            work.pop_back();
            if (!done.insert(block).second) continue;

            State state;
            if (block != ebb.getLeader()) {
                const std::vector<BasicBlock*>& preds = block->getPredecessors();
                if (preds.size() == 1 && out.count(preds[0])) state = out[preds[0]];
            }

            for (Instruction* instruction : block->getInstructions()) {
                result[instruction] = step(instruction->getRawLine(), instruction->getIsCall(), state, numericImm);
            }
            out[block] = state;

            const std::vector<BasicBlock*>& succs = block->getSuccessors();
            for (auto it = succs.rbegin(); it != succs.rend(); ++it) {
                if (members.count(*it) && *it != ebb.getLeader()) work.push_back(*it);
            }
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// A tiny interpreter. mv and li are exact; every other operation is an opaque function of
// its mnemonic and the VALUES it reads (symmetric for commutative operations), so two
// equal expressions always give equal results. Memory is modelled, including atomics.
// ---------------------------------------------------------------------------
static uint64_t mix(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

static uint64_t hashText(uint64_t h, const std::string& s) {
    for (char c : s) h = mix(h ^ static_cast<unsigned char>(c));
    return h;
}

struct Machine {
    std::map<std::string, uint64_t> regs;
    std::map<uint64_t, uint64_t> memory;
    std::vector<uint64_t> observed;
    uint64_t seed = 0;
    uint64_t epoch = 0;

    uint64_t get(const std::string& name) const {
        const std::string r = abi(name);
        if (r == "zero") return 0;
        auto it = regs.find(r);
        return it == regs.end() ? mix(seed ^ hashText(7, r)) : it->second;
    }
    void put(const std::string& name, uint64_t v) {
        const std::string r = abi(name);
        if (r != "zero") regs[r] = v;
    }
    uint64_t readMemory(uint64_t addr, const std::string& how) const {
        auto it = memory.find(addr);
        return it != memory.end() ? it->second : mix(addr ^ hashText(epoch + seed, how));
    }
};

static uint64_t effectiveAddress(const Machine& m, const std::string& operand) {
    std::string off, base;
    long long o = 0;
    memParts(operand, off, base);
    if (!off.empty()) parseInt(off, o);
    return m.get(base) + static_cast<uint64_t>(o);
}

static void runPath(const std::vector<std::pair<int, std::vector<std::string>>>& path, Machine& m) {
    static const std::set<std::string> branches = {"beq", "bne", "blt", "bge", "bltu", "bgeu", "bgt", "ble", "bgtu", "bleu"};
    static const std::set<std::string> branches1 = {"beqz", "bnez", "blez", "bgez", "bltz", "bgtz"};

    for (const auto& part : path) {
        for (size_t index = 0; index < part.second.size(); ++index) {
            const Parsed p = split(part.second[index]);
            const std::string& mn = p.mnemonic;
            const uint64_t where = mix(static_cast<uint64_t>(part.first) * 131 + index * 7 + m.seed);

            if (mn == "call" || mn == "tail") {
                for (int i = 0; i < 8; ++i) m.observed.push_back(m.get("a" + std::to_string(i)));
                for (const std::string& r : callerSaved()) m.put(r, mix(where ^ hashText(3, r)));
                m.memory.clear();
                ++m.epoch;
                continue;
            }
            if (mn == "ecall") {
                for (int i = 0; i < 8; ++i) m.observed.push_back(m.get("a" + std::to_string(i)));
                m.put("a0", mix(where ^ 11));
                m.put("a1", mix(where ^ 12));
                m.memory.clear();
                ++m.epoch;
                continue;
            }
            if (mn == "ret") {
                m.observed.push_back(m.get("ra"));
                m.observed.push_back(m.get("a0"));
                continue;
            }
            if (mn == "j" || mn == "nop" || mn == "fence") continue;

            if (branches.count(mn) && p.ops.size() >= 2) {
                m.observed.push_back(hashText(1, mn));
                m.observed.push_back(m.get(p.ops[0]));
                m.observed.push_back(m.get(p.ops[1]));
                continue;
            }
            if (branches1.count(mn) && !p.ops.empty()) {
                m.observed.push_back(hashText(1, mn));
                m.observed.push_back(m.get(p.ops[0]));
                continue;
            }
            if (isStore(mn) && p.ops.size() == 2) {
                m.memory[effectiveAddress(m, p.ops[1])] = m.get(p.ops[0]);
                continue;
            }
            if (mn.rfind("amo", 0) == 0 && p.ops.size() == 3) {
                const uint64_t addr = effectiveAddress(m, p.ops[2]);
                const uint64_t old = m.readMemory(addr, "amo");
                m.memory[addr] = mix(old ^ m.get(p.ops[1]) ^ hashText(9, mn));
                m.put(p.ops[0], old);
                continue;
            }
            if (p.ops.empty() || !isReg(p.ops[0])) continue;

            uint64_t value = 0;
            if (isLoad(mn) && p.ops.size() == 2) {
                value = m.readMemory(effectiveAddress(m, p.ops[1]), mn);
            } else if (mn == "li" && p.ops.size() == 2) {
                long long imm = 0;
                parseInt(p.ops[1], imm);
                value = static_cast<uint64_t>(imm);
            } else if (mn == "mv" && p.ops.size() == 2) {
                value = m.get(p.ops[1]);
            } else {
                std::vector<uint64_t> inputs;
                std::string imm;
                for (size_t k = 1; k < p.ops.size(); ++k) {
                    if (isReg(p.ops[k])) {
                        inputs.push_back(m.get(p.ops[k]));
                    } else {
                        long long v = 0;
                        imm += parseInt(p.ops[k], v) ? std::to_string(v) : p.ops[k];
                        imm += ";";
                    }
                }
                if (isCommutative(mn)) std::sort(inputs.begin(), inputs.end());
                value = hashText(5, mn);
                for (uint64_t in : inputs) value = mix(value ^ in);
                value = hashText(value, imm);
            }
            m.put(p.ops[0], value);
        }
    }
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_CSE/Assembly_CSE.s";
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

        ExtendedBasicBlockBuilder ebbBuilder;
        ebbBuilder.build(cfg);
        const std::vector<ExtendedBasicBlock>& ebbs = ebbBuilder.getEBBs();

        const std::vector<BasicBlock*> blocks = cfg.getBlocks();

        // ---- snapshot ----
        std::map<const BasicBlock*, std::vector<std::string>> textBefore;
        std::map<const BasicBlock*, std::vector<Label*>> labelsBefore;
        std::map<const BasicBlock*, std::vector<BasicBlock*>> succBefore, predBefore;
        std::map<const BasicBlock*, std::vector<const Instruction*>> instructionsBefore;

        for (BasicBlock* b : blocks) {
            labelsBefore[b] = b->getLabels();
            succBefore[b] = b->getSuccessors();
            predBefore[b] = b->getPredecessors();
            for (Instruction* i : b->getInstructions()) {
                textBefore[b].push_back(stripComment(i->getRawLine()));
                instructionsBefore[b].push_back(i);
            }
        }

        const std::map<const Instruction*, std::string> strict = reference(ebbs, false);
        const std::map<const Instruction*, std::string> broad = reference(ebbs, true);

        // ---- run the pass, capturing its output ----
        std::ostringstream captured;
        std::streambuf* oldBuffer = std::cout.rdbuf(captured.rdbuf());
        Elim_Commom_SubExp().run(ebbs);
        std::cout.rdbuf(oldBuffer);

        int printedChanges = 0;
        {
            std::istringstream in(captured.str());
            std::string line;
            while (std::getline(in, line)) {
                if (line.find("[Common Subexpression Elimination] Instruction changed") != std::string::npos) ++printedChanges;
            }
        }

        std::cout << "\n========== COMMON SUBEXPRESSION ELIMINATION TEST ==========\n";
        std::cout << "Basic blocks: " << blocks.size() << "   EBBs: " << ebbs.size() << '\n';

        for (size_t e = 0; e < ebbs.size(); ++e) {
            std::cout << "  EBB " << e << ": leader " << blockName(ebbs[e].getLeader()) << ", blocks";
            std::vector<int> ids;
            for (const BasicBlock* b : ebbs[e].getBlocks()) ids.push_back(b->getId());
            std::sort(ids.begin(), ids.end());
            for (int id : ids) std::cout << " B" << id;
            std::cout << '\n';
        }

        // ---- what changed ----
        std::cout << "\nReplaced instructions:\n";
        size_t changedCount = 0;
        std::vector<std::pair<std::string, std::string>> changes;

        for (BasicBlock* b : blocks) {
            const std::vector<Instruction*>& now = b->getInstructions();
            check(now.size() == textBefore[b].size(), blockName(b) + ": the number of instructions must not change");
            if (now.size() != textBefore[b].size()) continue;

            for (size_t i = 0; i < now.size(); ++i) {
                if (canon(now[i]->getRawLine()) != canon(textBefore[b][i])) {
                    ++changedCount;
                    changes.push_back({squash(textBefore[b][i]), squash(stripComment(now[i]->getRawLine()))});
                    std::cout << "  B" << b->getId() << ": " << squash(textBefore[b][i]) << "   ->   "
                              << squash(stripComment(now[i]->getRawLine())) << '\n';
                }
            }
        }
        if (changes.empty()) std::cout << "  -\n";

        // 1. Each instruction became exactly what the reference predicts.
        for (BasicBlock* b : blocks) {
            const std::vector<Instruction*>& now = b->getInstructions();
            if (now.size() != instructionsBefore[b].size()) continue;

            for (size_t i = 0; i < now.size(); ++i) {
                const Instruction* original = instructionsBefore[b][i];
                const std::string after = canon(now[i]->getRawLine());

                check(after == strict.at(original),
                      blockName(b) + ": `" + squash(textBefore[b][i]) + "` became `" + squash(stripComment(now[i]->getRawLine())) +
                      "` but should " + (strict.at(original) == canon(textBefore[b][i]) ? "stay as it is"
                                                                                       : "become `" + strict.at(original) + "`"));

                if (broad.at(original) != strict.at(original)) {
                    warn(blockName(b) + ": `" + squash(textBefore[b][i]) + "` could become `" + broad.at(original) +
                         "` (the same constant is spelled differently)");
                }
            }
        }

        check(printedChanges == static_cast<int>(changedCount),
              "the pass printed " + std::to_string(printedChanges) + " changes but changed " +
              std::to_string(changedCount) + " instructions");

        // 2. The program's shape is untouched, and every change is a plain `mv`.
        check(cfg.getBlocks() == blocks, "the list of basic blocks changed");
        for (BasicBlock* b : blocks) {
            check(b->getLabels() == labelsBefore[b], blockName(b) + ": labels changed");
            check(b->getSuccessors() == succBefore[b], blockName(b) + ": successors changed");
            check(b->getPredecessors() == predBefore[b], blockName(b) + ": predecessors changed");

            for (size_t i = 0; i < b->getInstructions().size() && i < textBefore[b].size(); ++i) {
                const std::string before = canon(textBefore[b][i]);
                const std::string after = canon(b->getInstructions()[i]->getRawLine());
                if (before == after) continue;

                const Parsed was = split(before), now = split(after);
                check(isEligible(was.mnemonic), blockName(b) + ": `" + squash(textBefore[b][i]) + "` is not a computation but was rewritten");
                check(now.mnemonic == "mv" && now.ops.size() == 2 && !was.ops.empty() && now.ops[0] == was.ops[0],
                      blockName(b) + ": `" + squash(textBefore[b][i]) + "` must become a `mv` into the same register");
            }
        }

        // 3. Meaning is preserved: run every path through every EBB before and after.
        {
            int pathsChecked = 0;

            for (const ExtendedBasicBlock& ebb : ebbs) {
                for (const BasicBlock* last : ebb.getBlocks()) {
                    std::vector<const BasicBlock*> chain;
                    const BasicBlock* cur = last;
                    while (cur != nullptr) {
                        chain.push_back(cur);
                        if (cur == ebb.getLeader() || cur->getPredecessors().size() != 1) break;
                        cur = cur->getPredecessors()[0];
                    }
                    std::reverse(chain.begin(), chain.end());

                    std::vector<std::pair<int, std::vector<std::string>>> pathBefore, pathAfter;
                    for (const BasicBlock* b : chain) {
                        pathBefore.push_back({b->getId(), textBefore[b]});
                        std::vector<std::string> now;
                        for (Instruction* i : b->getInstructions()) now.push_back(stripComment(i->getRawLine()));
                        pathAfter.push_back({b->getId(), now});
                    }

                    for (uint64_t seed = 1; seed <= 3; ++seed) {
                        Machine a, b;
                        a.seed = b.seed = seed;
                        runPath(pathBefore, a);
                        runPath(pathAfter, b);

                        for (const std::string& r : registerNames()) {
                            if (r[0] != 'x' && a.get(r) != b.get(r)) {
                                check(false, "path to " + blockName(last) + ": register " + r + " differs after the pass");
                                break;
                            }
                        }
                        check(a.memory == b.memory, "path to " + blockName(last) + ": memory differs after the pass");
                        check(a.observed == b.observed,
                              "path to " + blockName(last) + ": a branch, call or ecall sees different values after the pass");
                    }
                    ++pathsChecked;
                }
            }
            std::cout << "\nExecution paths compared before/after: " << pathsChecked << '\n';
        }

        // 4. A second run may turn `mv` into another `mv` (a copy of a copy) but nothing else.
        {
            std::map<const BasicBlock*, std::vector<std::string>> afterFirst;
            for (BasicBlock* b : blocks) {
                for (Instruction* i : b->getInstructions()) afterFirst[b].push_back(canon(i->getRawLine()));
            }

            std::ostringstream sink;
            std::streambuf* saved = std::cout.rdbuf(sink.rdbuf());
            Elim_Commom_SubExp().run(ebbs);
            std::cout.rdbuf(saved);

            for (BasicBlock* b : blocks) {
                for (size_t i = 0; i < b->getInstructions().size(); ++i) {
                    const std::string now = canon(b->getInstructions()[i]->getRawLine());
                    if (now != afterFirst[b][i]) {
                        check(split(afterFirst[b][i]).mnemonic == "mv" && split(now).mnemonic == "mv",
                              blockName(b) + ": a second run changed `" + afterFirst[b][i] + "` into `" + now + "`");
                    }
                }
            }
        }

        // 5. Expected rewrites for the default input.
        if (usingDefault) {
            const std::vector<std::pair<std::string, std::string>> wanted = {
                {"add t3, t0, t1", "mv t3, t2"},   {"add t4, t1, t0", "mv t4, t2"},
                {"sub a2, t0, t1", "mv a2, t5"},   {"addi a4, t0, 5", "mv a4, a3"},
                {"li s3, 100", "mv s3, s2"},       {"add s5, s3, s3", "mv s5, s4"},
                {"lw s7, 0(a0)", "mv s7, s6"},     {"add s10, t0, t1", "mv s10, t3"},
                {"add a6, t0, t1", "mv a6, t3"},   {"add a1, s2, s4", "mv a1, s0"},
                {"add a5, t0, t1", "mv a5, t3"},   {"lw a3, 0(sp)", "mv a3, a2"}};

            check(changes.size() == wanted.size(), "default input: expected " + std::to_string(wanted.size()) +
                  " replacements, got " + std::to_string(changes.size()));

            for (const auto& w : wanted) {
                const auto it = std::find_if(changes.begin(), changes.end(), [&](const auto& c) { return c.first == w.first; });
                check(it != changes.end() && canon(it->second) == canon(w.second),
                      "default input: `" + w.first + "` should become `" + w.second + "`");
            }

            for (const char* keep : {"sub t6, t1, t0", "addi a5, t0, 0x5", "lw s8, 4(a0)", "lw s9, 0(a0)", "add t3, t1, t0",
                                     "mul s11, t0, t1", "add a7, t0, t1", "or a4, s2, s4", "lw a2, 16(s2)", "xor a3, s2, s4",
                                     "add a0, t0, t1", "lw a4, 0(sp)", "add t6, t0, t1", "sub t4, t0, t1"}) {
                bool unchanged = true;
                for (const auto& c : changes) {
                    if (c.first == keep) unchanged = false;
                }
                check(unchanged, std::string("default input: `") + keep + "` must not be changed");
            }

            check(warnings == 1, "default input: expected 1 missed-chance warning, got " + std::to_string(warnings));
            std::cout << "Expected replacement table checked for the default input.\n";
        }

        std::cout << '\n';
        if (failures == 0) {
            std::cout << "All common-subexpression checks passed";
            if (warnings > 0) std::cout << " (" << warnings << " warning(s))";
            std::cout << ".\n";
        } else {
            std::cerr << failures << " common-subexpression check(s) failed.\n";
        }
        std::cout << "\n====== COMMON SUBEXPRESSION ELIMINATION TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "Common subexpression test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
