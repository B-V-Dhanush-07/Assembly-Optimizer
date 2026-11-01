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
#include "../../src/Copy_Prop.h"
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

static std::string squash(const std::string& s) {      // collapse runs of blanks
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
// Text helpers. Registers are compared by ABI name, so x5 and t0 are the same register.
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

// "off(reg)" -> register inside the parentheses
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

// Which operands an instruction reads and which register it writes (written for this test).
struct Roles {
    int dest = -1;                  // operand index written, or -1
    std::vector<int> sources;       // operand indices read (a register or "off(reg)")
};

static Roles rolesOf(const Parsed& p) {
    static const std::set<std::string> loads = {"lb", "lh", "lw", "ld", "lbu", "lhu", "lwu"};
    static const std::set<std::string> stores = {"sb", "sh", "sw", "sd"};
    static const std::set<std::string> branch2 = {"beq", "bne", "blt", "bge", "bltu", "bgeu", "bgt", "ble", "bgtu", "bleu"};
    static const std::set<std::string> branch1 = {"beqz", "bnez", "blez", "bgez", "bltz", "bgtz"};
    static const std::set<std::string> none = {"j", "jr", "ret", "call", "tail", "ecall", "ebreak", "nop", "fence"};
    static const std::set<std::string> destOnly = {"li", "lui", "auipc", "la"};

    Roles r;
    const size_t n = p.ops.size();

    if (none.count(p.mnemonic) || n == 0) return r;
    if (branch2.count(p.mnemonic)) { r.sources = {0, 1}; return r; }
    if (branch1.count(p.mnemonic)) { r.sources = {0}; return r; }
    if (stores.count(p.mnemonic)) { r.sources = {0, 1}; return r; }
    if (loads.count(p.mnemonic)) { r.dest = 0; r.sources = {1}; return r; }
    if (destOnly.count(p.mnemonic)) { r.dest = 0; return r; }

    r.dest = 0;
    for (size_t i = 1; i < n; ++i) r.sources.push_back(static_cast<int>(i));
    return r;
}

static const std::vector<std::string>& callerSaved() {
    static const std::vector<std::string> regs = {"ra", "t0", "t1", "t2", "t3", "t4", "t5", "t6",
                                                  "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7"};
    return regs;
}

// If the instruction copies one register into another, return the source register.
// `full` also accepts forms the pass does not look for.
static bool isCopy(const Parsed& p, bool full, std::string& source) {
    if (p.ops.empty() || !isReg(p.ops[0])) return false;
    const std::string d = abi(p.ops[0]);
    if (d == "zero") return false;

    std::string s;
    long long imm = 0;

    if (p.mnemonic == "mv" && p.ops.size() == 2 && isReg(p.ops[1])) {
        s = abi(p.ops[1]);
    } else if (p.mnemonic == "addi" && p.ops.size() == 3 && isReg(p.ops[1]) &&
               (p.ops[2] == "0" || (full && parseInt(p.ops[2], imm) && imm == 0))) {
        s = abi(p.ops[1]);
    } else if (p.mnemonic == "add" && p.ops.size() == 3 && isReg(p.ops[1]) && isReg(p.ops[2])) {
        const std::string a = abi(p.ops[1]), b = abi(p.ops[2]);
        if (b == "zero" && a != "zero") s = a;
        else if (a == "zero" && b != "zero") s = b;
    } else if (full && (p.mnemonic == "or" || p.mnemonic == "xor") && p.ops.size() == 3 &&
               isReg(p.ops[1]) && isReg(p.ops[2])) {
        const std::string a = abi(p.ops[1]), b = abi(p.ops[2]);
        if (b == "zero" && a != "zero") s = a;
        else if (a == "zero" && b != "zero") s = b;
    } else if (full && p.mnemonic == "sub" && p.ops.size() == 3 && isReg(p.ops[1]) && isReg(p.ops[2]) &&
               abi(p.ops[2]) == "zero" && abi(p.ops[1]) != "zero") {
        s = abi(p.ops[1]);
    } else if (full && (p.mnemonic == "ori" || p.mnemonic == "xori" || p.mnemonic == "slli" ||
                        p.mnemonic == "srli" || p.mnemonic == "srai") &&
               p.ops.size() == 3 && isReg(p.ops[1]) && parseInt(p.ops[2], imm) && imm == 0) {
        s = abi(p.ops[1]);
    }

    if (s.empty() || s == d || s == "zero") return false;
    source = s;
    return true;
}

using Copies = std::map<std::string, std::string>;

static std::string resolveReg(const Copies& c, std::string r) {
    std::set<std::string> seen;
    while (c.count(r) && seen.insert(r).second) r = c.at(r);
    return r;
}

static void kill(Copies& c, const std::string& r) {
    c.erase(r);
    for (auto it = c.begin(); it != c.end();) {
        if (it->second == r) it = c.erase(it);
        else ++it;
    }
}

// One step of the reference. Returns the text the instruction should have afterwards.
// `full` also rewrites a register that the instruction itself overwrites, and knows more copy forms.
static std::string step(const std::string& rawText, bool isCall, Copies& copies, bool full) {
    Parsed p = split(rawText);
    const Roles roles = rolesOf(p);

    const std::string dest = (roles.dest >= 0 && isReg(p.ops[roles.dest])) ? abi(p.ops[roles.dest]) : "";

    // 1. rewrite the registers this instruction reads
    for (int idx : roles.sources) {
        std::string off, reg;
        const bool mem = memParts(p.ops[idx], off, reg);
        const std::string token = mem ? reg : p.ops[idx];
        if (!isReg(token)) continue;

        const std::string name = abi(token);
        if (name == "zero") continue;
        if (!full && name == dest) continue;            // the pass never touches a register it also writes

        const std::string replacement = resolveReg(copies, name);
        if (replacement == name) continue;

        // keep the spelling style of the operand being replaced
        std::string spelled = replacement;
        if (token.size() > 1 && token[0] == 'x' && std::isdigit(static_cast<unsigned char>(token[1]))) {
            for (int i = 0; i < 32; ++i) {
                if (Instruction::normalizeRegister("x" + std::to_string(i)) == replacement) spelled = "x" + std::to_string(i);
            }
        }
        p.ops[idx] = mem ? off + "(" + spelled + ")" : spelled;
    }

    std::string text = p.mnemonic;
    for (size_t i = 0; i < p.ops.size(); ++i) text += (i == 0 ? " " : ", ") + p.ops[i];

    // 2. update the copy table
    if (isCall) {
        for (const std::string& r : callerSaved()) kill(copies, r);
        return text;
    }
    if (p.mnemonic == "ecall") {
        kill(copies, "a0");
        kill(copies, "a1");
        return text;
    }
    if (!dest.empty()) {
        kill(copies, dest);
        std::string source;
        if (isCopy(split(text), full, source)) copies[dest] = resolveReg(copies, source);
    }
    return text;
}

// Reference result for every instruction, walking each EBB from its leader.
static std::map<const Instruction*, std::string>
reference(const std::vector<ExtendedBasicBlock>& ebbs, bool full) {
    std::map<const Instruction*, std::string> result;

    for (const ExtendedBasicBlock& ebb : ebbs) {
        const BlockSet& members = ebb.getBlocks();
        std::map<const BasicBlock*, Copies> out;
        std::set<const BasicBlock*> done;

        std::vector<BasicBlock*> work = {ebb.getLeader()};
        while (!work.empty()) {
            BasicBlock* block = work.back();
            work.pop_back();
            if (!done.insert(block).second) continue;

            Copies copies;
            if (block != ebb.getLeader()) {
                const std::vector<BasicBlock*>& preds = block->getPredecessors();
                if (preds.size() == 1 && out.count(preds[0])) copies = out[preds[0]];
            }

            for (Instruction* instruction : block->getInstructions()) {
                result[instruction] = canon(step(instruction->getRawLine(), instruction->getIsCall(), copies, full));
            }
            out[block] = copies;

            const std::vector<BasicBlock*>& succs = block->getSuccessors();
            for (auto it = succs.rbegin(); it != succs.rend(); ++it) {
                if (members.count(*it) && *it != ebb.getLeader()) work.push_back(*it);
            }
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// A tiny interpreter. Only the copy forms are exact; every other operation is an opaque
// function of its mnemonic and the VALUES it reads, so reading the wrong register gives a
// different result. Memory, branch conditions, call arguments and the final registers are
// all compared between the original and the rewritten path.
// ---------------------------------------------------------------------------
using Regs = std::map<std::string, uint64_t>;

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
    Regs regs;
    std::map<uint64_t, uint64_t> memory;
    std::vector<uint64_t> observed;         // everything a branch, call, ecall or ret looked at
    uint64_t seed = 0;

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
};

static void runPath(const std::vector<std::pair<int, std::vector<std::string>>>& path, Machine& m) {
    for (const auto& part : path) {
        for (size_t index = 0; index < part.second.size(); ++index) {
            const Parsed p = split(part.second[index]);
            const Roles roles = rolesOf(p);
            const uint64_t where = mix(static_cast<uint64_t>(part.first) * 131 + index * 7 + m.seed);

            if (p.mnemonic == "call" || p.mnemonic == "tail" || p.mnemonic == "jal" || p.mnemonic == "jalr") {
                for (int i = 0; i < 8; ++i) m.observed.push_back(m.get("a" + std::to_string(i)));
                for (const std::string& r : callerSaved()) m.put(r, mix(where ^ hashText(3, r)));
                continue;
            }
            if (p.mnemonic == "ecall") {
                for (int i = 0; i < 8; ++i) m.observed.push_back(m.get("a" + std::to_string(i)));
                m.put("a0", mix(where ^ 11));
                m.put("a1", mix(where ^ 12));
                continue;
            }
            if (p.mnemonic == "ret") {
                m.observed.push_back(m.get("ra"));
                m.observed.push_back(m.get("a0"));
                continue;
            }
            if (roles.dest < 0) {
                // stores and branches
                static const std::set<std::string> stores = {"sb", "sh", "sw", "sd"};
                if (stores.count(p.mnemonic) && p.ops.size() == 2) {
                    std::string off, base;
                    long long o = 0;
                    if (memParts(p.ops[1], off, base)) {
                        parseInt(off.empty() ? "0" : off, o);
                        m.memory[m.get(base) + static_cast<uint64_t>(o)] = m.get(p.ops[0]);
                    }
                } else {
                    m.observed.push_back(hashText(1, p.mnemonic));
                    for (int idx : roles.sources) m.observed.push_back(m.get(p.ops[idx]));
                }
                continue;
            }

            // an instruction that writes a register
            uint64_t value = 0;
            std::string copySource;
            static const std::set<std::string> loads = {"lb", "lh", "lw", "ld", "lbu", "lhu", "lwu"};

            if (loads.count(p.mnemonic)) {
                std::string off, base;
                long long o = 0;
                memParts(p.ops[1], off, base);
                parseInt(off.empty() ? "0" : off, o);
                const uint64_t addr = m.get(base) + static_cast<uint64_t>(o);
                auto it = m.memory.find(addr);
                value = (it != m.memory.end()) ? it->second : mix(addr ^ 0xABCDEF);
            } else if (p.mnemonic == "li") {
                long long imm = 0;
                parseInt(p.ops[1], imm);
                value = static_cast<uint64_t>(imm);
            } else if (isCopy(p, true, copySource)) {
                value = m.get(copySource);                      // exactly the value of the source
            } else {
                value = hashText(5, p.mnemonic);
                for (int idx : roles.sources) {
                    std::string off, base;
                    const std::string token = memParts(p.ops[idx], off, base) ? base : p.ops[idx];
                    value = isReg(token) ? mix(value ^ m.get(token)) : hashText(value, token);
                }
            }
            m.put(p.ops[roles.dest], value);
        }
    }
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_CP/Assembly_CP.s";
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

        // ---- references, computed before the pass touches anything ----
        const std::map<const Instruction*, std::string> strict = reference(ebbs, false);
        const std::map<const Instruction*, std::string> broad = reference(ebbs, true);

        // ---- run the pass, capturing its output ----
        std::ostringstream captured;
        std::streambuf* oldBuffer = std::cout.rdbuf(captured.rdbuf());
        Copy_Prop().run(ebbs);
        std::cout.rdbuf(oldBuffer);

        int printedChanges = 0;
        {
            std::istringstream in(captured.str());
            std::string line;
            while (std::getline(in, line)) {
                if (line.find("[Copy Propagation] Instruction changed") != std::string::npos) ++printedChanges;
            }
        }

        std::cout << "\n========== COPY PROPAGATION TEST ==========\n";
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
        std::cout << "\nRewritten instructions:\n";
        size_t changedCount = 0;
        std::vector<std::pair<std::string, std::string>> changes;      // old text -> new text, as written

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
                      "` but should become `" + strict.at(original) + "`");

                if (broad.at(original) != strict.at(original)) {
                    warn(blockName(b) + ": `" + squash(textBefore[b][i]) + "` could become `" + broad.at(original) +
                         "` (a register it also writes, or a copy form the pass does not look for)");
                }
            }
        }

        check(printedChanges == static_cast<int>(changedCount),
              "the pass printed " + std::to_string(printedChanges) + " changes but changed " +
              std::to_string(changedCount) + " instructions");

        // 2. The program's shape is untouched, and only the registers that are READ were changed.
        check(cfg.getBlocks() == blocks, "the list of basic blocks changed");
        for (BasicBlock* b : blocks) {
            check(b->getLabels() == labelsBefore[b], blockName(b) + ": labels changed");
            check(b->getSuccessors() == succBefore[b], blockName(b) + ": successors changed");
            check(b->getPredecessors() == predBefore[b], blockName(b) + ": predecessors changed");

            for (size_t i = 0; i < b->getInstructions().size() && i < textBefore[b].size(); ++i) {
                const Parsed before = split(textBefore[b][i]);
                const Parsed after = split(b->getInstructions()[i]->getRawLine());
                if (canon(textBefore[b][i]) == canon(b->getInstructions()[i]->getRawLine())) continue;

                const std::string what = "`" + squash(textBefore[b][i]) + "`";
                check(before.mnemonic == after.mnemonic, blockName(b) + ": " + what + " changed its mnemonic");
                check(before.ops.size() == after.ops.size(), blockName(b) + ": " + what + " changed its operand count");

                const Roles roles = rolesOf(before);
                for (size_t k = 0; k < before.ops.size() && k < after.ops.size(); ++k) {
                    const bool isSource = std::find(roles.sources.begin(), roles.sources.end(), static_cast<int>(k)) != roles.sources.end();
                    if (!isSource) {
                        check(canon(before.mnemonic + " " + before.ops[k]) == canon(after.mnemonic + " " + after.ops[k]),
                              blockName(b) + ": " + what + " changed operand " + std::to_string(k) + ", which is not read");
                    }
                }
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
                            if (isReg(r) && r[0] != 'x' && a.get(r) != b.get(r)) {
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

        // 4. A second run changes nothing.
        {
            std::map<const BasicBlock*, std::vector<std::string>> afterFirst;
            for (BasicBlock* b : blocks) {
                for (Instruction* i : b->getInstructions()) afterFirst[b].push_back(canon(i->getRawLine()));
            }

            std::ostringstream sink;
            std::streambuf* saved = std::cout.rdbuf(sink.rdbuf());
            Copy_Prop().run(ebbs);
            std::cout.rdbuf(saved);

            for (BasicBlock* b : blocks) {
                for (size_t i = 0; i < b->getInstructions().size(); ++i) {
                    check(canon(b->getInstructions()[i]->getRawLine()) == afterFirst[b][i],
                          blockName(b) + ": a second run changed `" + afterFirst[b][i] + "`");
                }
            }
        }

        // 5. Expected rewrites for the default input.
        if (usingDefault) {
            const std::vector<std::pair<std::string, std::string>> wanted = {
                {"add t2, t1, t1", "add t2, t0, t0"},     {"mv t3, t1", "mv t3, t0"},
                {"add t4, t3, t2", "add t4, t0, t2"},     {"addi t5, t1, 0", "addi t5, t0, 0"},
                {"add t6, zero, t5", "add t6, zero, t0"}, {"sw t3, 0(t6)", "sw t0, 0(t0)"},
                {"lw a6, 4(t5)", "lw a6, 4(t0)"},         {"add a2, t1, t3", "add a2, t1, t0"},
                {"bne s1, a4, .L_else", "bne s0, a0, .L_else"},
                {"add a7, a4, s1", "add a7, a0, s0"},     {"add s2, s1, s1", "add s2, s0, s0"},
                {"add s5, s3, s3", "add s5, s4, s4"},     {"sub a7, a4, s1", "sub a7, a0, s0"},
                {"add x30, x28, x28", "add x30, x29, x29"},
                {"add t2, t0, t0", "add t2, t1, t1"},     {"add t5, a1, a1", "add t5, s9, s9"}};

            check(changes.size() == wanted.size(), "default input: expected " + std::to_string(wanted.size()) +
                  " rewrites, got " + std::to_string(changes.size()));

            for (const auto& w : wanted) {
                const auto it = std::find_if(changes.begin(), changes.end(), [&](const auto& c) { return c.first == w.first; });
                check(it != changes.end() && canon(it->second) == canon(w.second),
                      "default input: `" + w.first + "` should become `" + w.second + "`");
            }

            for (const char* keep : {"addi t1, t1, 1", "add a3, t3, t5", "add a5, a4, a4", "add s6, s3, s3", "add s7, s1, s1",
                                     "add s11, s10, s10", "add t3, t0, t0", "add t6, a0, a0", "add t4, a1, a1"}) {
                bool unchanged = true;
                for (const auto& c : changes) {
                    if (c.first == keep) unchanged = false;
                }
                check(unchanged, std::string("default input: `") + keep + "` must not be changed");
            }

            check(warnings == 2, "default input: expected 2 missed-chance warnings, got " + std::to_string(warnings));
            std::cout << "Expected rewrite table checked for the default input.\n";
        }

        std::cout << '\n';
        if (failures == 0) {
            std::cout << "All copy-propagation checks passed";
            if (warnings > 0) std::cout << " (" << warnings << " warning(s))";
            std::cout << ".\n";
        } else {
            std::cerr << failures << " copy-propagation check(s) failed.\n";
        }
        std::cout << "\n====== COPY PROPAGATION TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "Copy propagation test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
