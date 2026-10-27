#include <algorithm>
#include <cstdint>
#include <exception>
#include <iostream>
#include <map>
#include <optional>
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
#include "../../src/Constant_Prop_Flod.h"
#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

using Env = std::map<std::string, int64_t>;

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

static std::string blockName(const BasicBlock* block) {
    std::string name = "B" + std::to_string(block->getId());
    if (!block->getLabels().empty()) {
        name += " (" + block->getLabels().front()->getName() + ")";
    }
    return name;
}

// ---------------------------------------------------------------------------
// Text helpers: split an instruction into mnemonic + operands, with registers
// rewritten to their ABI names so that x5 and t0 compare equal.
// ---------------------------------------------------------------------------
struct Parsed {
    std::string mnemonic;
    std::vector<std::string> ops;
};

static std::string abi(const std::string& token) {
    const std::string normalised = Instruction::normalizeRegister(token);
    return normalised.empty() ? token : normalised;
}

static Parsed split(const std::string& rawText) {
    Parsed p;
    const std::string text = stripComment(rawText);
    const size_t space = text.find_first_of(" \t");
    p.mnemonic = text.substr(0, space);

    if (space != std::string::npos) {
        std::stringstream rest(text.substr(space));
        std::string operand;
        while (std::getline(rest, operand, ',')) {
            p.ops.push_back(trim(operand));
        }
    }
    return p;
}

static std::string canon(const std::string& rawText) {
    const Parsed p = split(rawText);
    std::string out = p.mnemonic;
    for (size_t i = 0; i < p.ops.size(); ++i) {
        out += (i == 0 ? " " : ", ") + abi(p.ops[i]);
    }
    return out;
}

static bool parseInt(const std::string& s, int64_t& value) {
    try {
        size_t used = 0;
        const long long v = std::stoll(trim(s), &used, 0);
        if (used != trim(s).size()) return false;
        value = v;
        return true;
    } catch (...) {
        return false;
    }
}

// ---------------------------------------------------------------------------
// Arithmetic written from the RISC-V spec, independent of the pass.
// ---------------------------------------------------------------------------
static int64_t sext32(uint64_t v) {
    return static_cast<int64_t>(static_cast<int32_t>(static_cast<uint32_t>(v)));
}

// Returns nothing when the mnemonic is not one of the operations the pass is meant to fold.
static std::optional<int64_t> alu(const std::string& m, int64_t a, int64_t b) {
    const uint64_t ua = static_cast<uint64_t>(a);
    const uint64_t ub = static_cast<uint64_t>(b);

    if (m == "add" || m == "addi") return static_cast<int64_t>(ua + ub);
    if (m == "sub") return static_cast<int64_t>(ua - ub);
    if (m == "and" || m == "andi") return static_cast<int64_t>(ua & ub);
    if (m == "or" || m == "ori") return static_cast<int64_t>(ua | ub);
    if (m == "xor" || m == "xori") return static_cast<int64_t>(ua ^ ub);
    if (m == "sll" || m == "slli") return static_cast<int64_t>(ua << (ub & 63));
    if (m == "srl" || m == "srli") return static_cast<int64_t>(ua >> (ub & 63));
    if (m == "sra" || m == "srai") return a >> (ub & 63);
    if (m == "slt" || m == "slti") return a < b ? 1 : 0;
    if (m == "sltu" || m == "sltiu") return ua < ub ? 1 : 0;
    if (m == "addw" || m == "addiw") return sext32(ua + ub);
    if (m == "subw") return sext32(ua - ub);
    if (m == "sllw" || m == "slliw") return sext32(static_cast<uint32_t>(ua) << (ub & 31));
    if (m == "srlw" || m == "srliw") return sext32(static_cast<uint32_t>(ua) >> (ub & 31));
    if (m == "sraw" || m == "sraiw") return sext32(static_cast<uint32_t>(static_cast<int32_t>(a) >> (ub & 31)));
    return std::nullopt;
}

static bool isRForm(const std::string& m) {
    static const std::set<std::string> r = {"add", "sub", "and", "or", "xor", "sll", "srl", "sra", "slt", "sltu",
                                            "addw", "subw", "sllw", "srlw", "sraw"};
    return r.count(m) == 1;
}

// Pseudo-instructions and mul: real values, but the pass does not evaluate them.
static std::optional<int64_t> extra(const Parsed& p, const Env& env) {
    auto get = [&](const std::string& reg, int64_t& v) {
        const std::string r = abi(reg);
        if (r == "zero") { v = 0; return true; }
        auto it = env.find(r);
        if (it == env.end()) return false;
        v = it->second;
        return true;
    };

    int64_t a = 0, b = 0;
    if (p.mnemonic == "mv" && p.ops.size() == 2 && get(p.ops[1], a)) return a;
    if (p.mnemonic == "neg" && p.ops.size() == 2 && get(p.ops[1], a)) return static_cast<int64_t>(0 - static_cast<uint64_t>(a));
    if (p.mnemonic == "not" && p.ops.size() == 2 && get(p.ops[1], a)) return ~a;
    if (p.mnemonic == "mul" && p.ops.size() == 3 && get(p.ops[1], a) && get(p.ops[2], b))
        return static_cast<int64_t>(static_cast<uint64_t>(a) * static_cast<uint64_t>(b));
    return std::nullopt;
}

// Value written by one instruction, given what is known. `full` also evaluates mv/neg/not/mul.
static std::optional<int64_t> evaluate(const Parsed& p, const Env& env, bool full) {
    auto get = [&](const std::string& reg, int64_t& v) {
        const std::string r = abi(reg);
        if (r == "zero") { v = 0; return true; }
        auto it = env.find(r);
        if (it == env.end()) return false;
        v = it->second;
        return true;
    };

    int64_t a = 0, b = 0;

    if (p.mnemonic == "li" && p.ops.size() == 2) {
        if (parseInt(p.ops[1], a)) return a;
        return std::nullopt;
    }
    if (p.mnemonic == "lui" && p.ops.size() == 2) {
        if (parseInt(p.ops[1], a)) return sext32(static_cast<uint64_t>(a) << 12);
        return std::nullopt;
    }
    if (p.ops.size() == 3) {
        if (isRForm(p.mnemonic)) {
            if (get(p.ops[1], a) && get(p.ops[2], b)) return alu(p.mnemonic, a, b);
            return std::nullopt;
        }
        if (get(p.ops[1], a) && parseInt(p.ops[2], b)) {
            const std::optional<int64_t> v = alu(p.mnemonic, a, b);
            if (v) return v;
        }
    }
    if (full) return extra(p, env);
    return std::nullopt;
}

static bool writesRegister(const Parsed& p, std::string& dest) {
    static const std::set<std::string> noDest = {
        "sb", "sh", "sw", "sd", "fsw", "fsd", "beq", "bne", "blt", "bge", "bltu", "bgeu", "beqz", "bnez",
        "blez", "bgez", "bltz", "bgtz", "bgt", "ble", "bgtu", "bleu", "j", "jr", "ret", "ecall", "ebreak",
        "nop", "fence", "call", "tail"};
    if (noDest.count(p.mnemonic) || p.ops.empty()) return false;
    dest = abi(p.ops[0]);
    return !dest.empty();
}

static const std::vector<std::string>& callerSaved() {
    static const std::vector<std::string> regs = {"ra", "t0", "t1", "t2", "t3", "t4", "t5", "t6",
                                                  "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7"};
    return regs;
}

// One step of the reference constant propagation. Returns the folded value when the
// instruction's result is known (and updates `env`).
static std::optional<int64_t> step(Instruction* instruction, const std::string& text, Env& env, bool full) {
    const Parsed p = split(text);
    std::string dest;

    if (instruction->getIsCall() || p.mnemonic == "jal" || p.mnemonic == "jalr") {
        for (const std::string& r : callerSaved()) env.erase(r);
        return std::nullopt;
    }

    if (p.mnemonic == "ecall") {
        env.erase("a0");                         // syscalls return their result in a0
        return std::nullopt;
    }

    const bool writes = writesRegister(p, dest);
    if (!writes) return std::nullopt;

    const std::optional<int64_t> value = evaluate(p, env, full);

    if (dest == "zero") return std::nullopt;     // x0 is never written

    if (value) {
        env[dest] = *value;
        return value;
    }
    env.erase(dest);
    return std::nullopt;
}

struct Expectation {
    std::string newText;       // canonical text expected after the pass
    bool folded = false;
};

// Reference result for every instruction of every block, walking each EBB from its leader.
static std::map<const Instruction*, Expectation>
reference(const std::vector<ExtendedBasicBlock>& ebbs, bool full) {
    std::map<const Instruction*, Expectation> result;

    for (const ExtendedBasicBlock& ebb : ebbs) {
        const BlockSet& members = ebb.getBlocks();
        std::map<const BasicBlock*, Env> out;
        std::set<const BasicBlock*> done;

        std::vector<BasicBlock*> work = {ebb.getLeader()};
        while (!work.empty()) {
            BasicBlock* block = work.back();
            work.pop_back();
            if (!done.insert(block).second) continue;

            Env env;
            if (block != ebb.getLeader()) {
                // A non-leader has exactly one predecessor: start from what it left behind.
                const std::vector<BasicBlock*>& preds = block->getPredecessors();
                if (preds.size() == 1 && out.count(preds[0])) env = out[preds[0]];
            }

            for (Instruction* instruction : block->getInstructions()) {
                const std::string original = canon(instruction->getRawLine());
                const std::optional<int64_t> value = step(instruction, instruction->getRawLine(), env, full);

                Expectation e;
                e.newText = original;

                std::string dest;
                const Parsed p = split(instruction->getRawLine());
                if (value && writesRegister(p, dest) && dest != "zero" && p.mnemonic != "li") {
                    e.newText = "li " + dest + ", " + std::to_string(*value);
                    e.folded = true;
                }
                result[instruction] = e;
            }

            out[block] = env;

            const std::vector<BasicBlock*>& succs = block->getSuccessors();
            for (auto it = succs.rbegin(); it != succs.rend(); ++it) {
                if (members.count(*it) && *it != ebb.getLeader()) work.push_back(*it);
            }
        }
    }

    return result;
}

// ---------------------------------------------------------------------------
// A tiny interpreter: run a straight path of instructions from a random start state.
// Anything it cannot evaluate gets a repeatable pseudo-random value keyed by position,
// so the original and the optimised path see the same "unknown" values.
// ---------------------------------------------------------------------------
using Regs = std::map<std::string, uint64_t>;

static uint64_t mix(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

static uint64_t havoc(uint64_t seed, int block, size_t index, const std::string& reg) {
    uint64_t h = mix(seed);
    h = mix(h ^ static_cast<uint64_t>(block) * 1000003ULL);
    h = mix(h ^ index * 7919ULL);
    for (char c : reg) h = mix(h ^ static_cast<unsigned char>(c));
    return h;
}

static void runPath(const std::vector<std::pair<int, std::vector<std::string>>>& path, Regs& regs, uint64_t seed) {
    for (const auto& blockPart : path) {
        for (size_t index = 0; index < blockPart.second.size(); ++index) {
            const Parsed p = split(blockPart.second[index]);
            const int block = blockPart.first;
            std::string dest;

            Env env;                                   // reuse evaluate(): feed it every register's value
            for (const auto& kv : regs) env[kv.first] = static_cast<int64_t>(kv.second);

            static const std::set<std::string> calls = {"call", "jal", "jalr", "tail"};
            if (calls.count(p.mnemonic)) {
                for (const std::string& r : callerSaved()) regs[r] = havoc(seed, block, index, r);
                continue;
            }
            if (p.mnemonic == "ecall") {
                regs["a0"] = havoc(seed, block, index, "a0");
                continue;
            }
            if (!writesRegister(p, dest) || dest == "zero") continue;

            const std::optional<int64_t> value = evaluate(p, env, true);
            regs[dest] = value ? static_cast<uint64_t>(*value) : havoc(seed, block, index, dest);
        }
    }
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_CPF/Assembly_CPF.s";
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
        std::map<const BasicBlock*, std::vector<std::string>> textBefore;       // raw text, comments removed
        std::map<const BasicBlock*, std::vector<Label*>> labelsBefore;
        std::map<const BasicBlock*, std::vector<BasicBlock*>> succBefore, predBefore;
        std::map<const BasicBlock*, std::vector<std::string>> originalOf;       // canonical text
        std::map<std::string, std::string> rawByCanon;

        for (BasicBlock* b : blocks) {
            labelsBefore[b] = b->getLabels();
            succBefore[b] = b->getSuccessors();
            predBefore[b] = b->getPredecessors();
            for (Instruction* i : b->getInstructions()) {
                textBefore[b].push_back(stripComment(i->getRawLine()));
                originalOf[b].push_back(canon(i->getRawLine()));
                rawByCanon[canon(i->getRawLine())] = stripComment(i->getRawLine());
            }
        }

        // ---- references, computed before the pass touches anything ----
        const std::map<const Instruction*, Expectation> strict = reference(ebbs, false);
        const std::map<const Instruction*, Expectation> full = reference(ebbs, true);

        std::map<const BasicBlock*, std::vector<const Instruction*>> instructionsBefore;
        for (BasicBlock* b : blocks) {
            for (Instruction* i : b->getInstructions()) instructionsBefore[b].push_back(i);
        }

        // ---- run the pass, capturing its output ----
        std::ostringstream captured;
        std::streambuf* oldBuffer = std::cout.rdbuf(captured.rdbuf());
        Constant_Prop_Flod().run(ebbs);
        std::cout.rdbuf(oldBuffer);

        int printedChanges = 0;
        {
            std::istringstream in(captured.str());
            std::string line;
            while (std::getline(in, line)) {
                if (line.find("[Constant Propagation] Instruction changed") != std::string::npos) ++printedChanges;
            }
        }

        std::cout << "\n========== CONSTANT PROPAGATION / FOLDING TEST ==========\n";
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
        std::cout << "\nChanged instructions:\n";
        size_t changedCount = 0;
        std::vector<std::pair<std::string, std::string>> changes;      // canonical old -> new

        for (BasicBlock* b : blocks) {
            const std::vector<Instruction*>& now = b->getInstructions();
            check(now.size() == textBefore[b].size(), blockName(b) + ": the number of instructions must not change");
            if (now.size() != textBefore[b].size()) continue;

            for (size_t i = 0; i < now.size(); ++i) {
                const std::string after = canon(now[i]->getRawLine());
                if (after != originalOf[b][i]) {
                    ++changedCount;
                    changes.push_back({textBefore[b][i], stripComment(now[i]->getRawLine())});
                    std::cout << "  B" << b->getId() << ": " << textBefore[b][i] << "   ->   "
                              << stripComment(now[i]->getRawLine()) << '\n';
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
                const Expectation& want = strict.at(original);

                check(after == want.newText,
                      blockName(b) + ": `" + textBefore[b][i] + "` became `" + stripComment(now[i]->getRawLine()) +
                      "` but should become `" + want.newText + "`");

                // Something only the broader reference can fold: a missed opportunity, not an error.
                const Expectation& better = full.at(original);
                if (better.folded && !want.folded) {
                    warn(blockName(b) + ": `" + textBefore[b][i] + "` could be folded to `" + better.newText +
                         "` (needs mv/mul/neg/not to be evaluated)");
                }
            }
        }

        check(printedChanges == static_cast<int>(changedCount),
              "the pass printed " + std::to_string(printedChanges) + " changes but changed " +
              std::to_string(changedCount) + " instructions");

        // 2. The program's shape is untouched.
        check(cfg.getBlocks() == blocks, "the list of basic blocks changed");
        for (BasicBlock* b : blocks) {
            check(b->getLabels() == labelsBefore[b], blockName(b) + ": labels changed");
            check(b->getSuccessors() == succBefore[b], blockName(b) + ": successors changed");
            check(b->getPredecessors() == predBefore[b], blockName(b) + ": predecessors changed");

            // Only plain computations may be rewritten: never branches, stores, loads, calls, ecall.
            for (size_t i = 0; i < b->getInstructions().size() && i < textBefore[b].size(); ++i) {
                const std::string before = canon(textBefore[b][i]);
                const std::string after = canon(b->getInstructions()[i]->getRawLine());
                if (before != after) {
                    const std::string m = split(before).mnemonic;
                    static const std::set<std::string> untouchable = {
                        "sb", "sh", "sw", "sd", "lb", "lh", "lw", "ld", "lbu", "lhu", "lwu", "beq", "bne", "blt",
                        "bge", "bltu", "bgeu", "beqz", "bnez", "j", "jr", "ret", "call", "ecall", "mv", "mul"};
                    check(untouchable.count(m) == 0, blockName(b) + ": `" + m + "` must never be rewritten");
                    check(after.rfind("li ", 0) == 0, blockName(b) + ": `" + before + "` must only become an li");
                }
            }
        }

        // 3. Meaning is preserved: run every path through every EBB before and after.
        {
            int pathsChecked = 0;

            for (const ExtendedBasicBlock& ebb : ebbs) {
                for (const BasicBlock* last : ebb.getBlocks()) {
                    // Chain of blocks from the leader down to `last`, following the single predecessor.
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
                        Regs start;
                        static const char* names[] = {"ra", "sp", "gp", "tp", "t0", "t1", "t2", "s0", "s1", "a0", "a1", "a2", "a3",
                                                      "a4", "a5", "a6", "a7", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9",
                                                      "s10", "s11", "t3", "t4", "t5", "t6"};
                        for (const char* r : names) start[r] = havoc(seed, -1, 0, r);
                        start["zero"] = 0;

                        Regs a = start, b = start;
                        runPath(pathBefore, a, seed);
                        runPath(pathAfter, b, seed);

                        for (const auto& kv : a) {
                            if (b[kv.first] != kv.second) {
                                check(false, "path to " + blockName(last) + ": register " + kv.first +
                                             " differs after optimisation (before " + std::to_string(static_cast<int64_t>(kv.second)) +
                                             ", after " + std::to_string(static_cast<int64_t>(b[kv.first])) + ")");
                                break;
                            }
                        }
                    }
                    ++pathsChecked;
                }
            }
            std::cout << "\nExecution paths compared before/after: " << pathsChecked << '\n';
        }

        // 4. A second run changes nothing.
        {
            std::ostringstream sink;
            std::streambuf* saved = std::cout.rdbuf(sink.rdbuf());
            Constant_Prop_Flod().run(ebbs);
            std::cout.rdbuf(saved);

            for (BasicBlock* b : blocks) {
                for (size_t i = 0; i < b->getInstructions().size(); ++i) {
                    // Compare with the result of the first run, which is what `strict` predicted.
                    const Instruction* original = instructionsBefore[b][i];
                    check(canon(b->getInstructions()[i]->getRawLine()) == strict.at(original).newText,
                          blockName(b) + ": a second run changed `" + strict.at(original).newText + "`");
                }
            }
        }

        // 5. Expected folds for the default input.
        if (usingDefault) {
            const std::vector<std::pair<std::string, std::string>> wanted = {
                {"add  t2, t0, t1", "li t2, 30"},   {"addi t3, t2, -5", "li t3, 25"},
                {"slli t4, t3, 2", "li t4, 100"},   {"sub  t5, t0, t1", "li t5, -10"},
                {"srai t6, t5, 1", "li t6, -5"},    {"lui  a0, 0x80000", "li a0, -2147483648"},
                {"addiw a1, a0, -1", "li a1, 2147483647"}, {"slt  a2, t5, t0", "li a2, 1"},
                {"sltu a3, t5, t0", "li a3, 0"},    {"addi a7, a6, 1", "li a7, -9223372036854775808"},
                {"sll  s11, s9, s10", "li s11, 2"}, {"lui  s2, 0x12345", "li s2, 305418240"},
                {"addi s2, s2, 0x678", "li s2, 305419896"}, {"add  s3, zero, zero", "li s3, 0"},
                {"addi t2, t2, 1", "li t2, 31"},    {"add  s4, s7, s7", "li s4, 10"},
                {"add  t3, t2, t2", "li t3, 198"},  {"add  t1, t0, t0", "li t1, 2"},
                {"addi s7, s7, 1", "li s7, 5"}};

            check(changes.size() == wanted.size(), "default input: expected " + std::to_string(wanted.size()) +
                  " folded instructions, got " + std::to_string(changes.size()));

            for (const auto& w : wanted) {
                const auto it = std::find_if(changes.begin(), changes.end(), [&](const auto& c) {
                    return canon(c.first) == canon(w.first);
                });
                check(it != changes.end() && canon(it->second) == canon(w.second),
                      "default input: `" + w.first + "` should become `" + w.second + "`");
            }

            // Instructions that must stay as they are.
            for (const char* keep : {"mv   a4, t0", "add  a5, a4, t1", "mul  s5, t2, t0", "add  s6, t0, t1",
                                     "add  t4, t0, t1", "addi t2, t2, 2", "addi t3, t2, 5", "addi zero, t0, 5"}) {
                bool unchanged = true;
                for (const auto& c : changes) {
                    if (canon(c.first) == canon(keep)) unchanged = false;
                }
                check(unchanged, std::string("default input: `") + keep + "` must not be changed");
            }

            std::cout << "Expected fold table checked for the default input.\n";
        }

        std::cout << '\n';
        if (failures == 0) {
            std::cout << "All constant-propagation checks passed";
            if (warnings > 0) std::cout << " (" << warnings << " warning(s))";
            std::cout << ".\n";
        } else {
            std::cerr << failures << " constant-propagation check(s) failed.\n";
        }
        std::cout << "\n====== CONSTANT PROPAGATION / FOLDING TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "Constant propagation test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
