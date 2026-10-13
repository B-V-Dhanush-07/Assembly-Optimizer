#include "Peephole_Optimization.h"
#include "AssemblyLines/Instruction.h"

#include <algorithm>
#include <iostream>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

    using Insts = std::vector<Instruction*>;

    bool isZeroName(const std::string& r) {
        return r == "zero" || r == "x0";
    }

    // Registers whose value can never be changed (or that do not exist).
    bool isIgnorable(const std::string& r) {
        return r.empty() || isZeroName(r);
    }

    bool startsWith(const std::string& s, const char* prefix) {
        return s.rfind(prefix, 0) == 0;
    }

    bool isCompressed(const std::string& m) {
        return startsWith(m, "c.");
    }

    std::string baseMnemonic(const std::string& m) {
        return isCompressed(m) ? m.substr(2) : m;
    }

    bool contains(const std::vector<std::string>& v, const std::string& s) {
        return std::find(v.begin(), v.end(), s) != v.end();
    }

    bool immIs(const std::string& s, long long expected) {
        try {
            std::size_t pos = 0;
            const long long v = std::stoll(s, &pos, 0);   // handles 0, -1, 0x0 ...
            return pos == s.size() && v == expected;
        } 
        catch (...) {
            return false;
        }
    }

    // Instructions that only compute rd from their inputs: no memory access,
    // no traps, no control flow. Safe to delete if the result is unused.
    bool isPureWriter(const std::string& b) {
        static const std::unordered_set<std::string> pure = {
            "add", "addi", "sub", "and", "andi", "or", "ori", "xor", "xori",
            "sll", "slli", "srl", "srli", "sra", "srai",
            "slt", "slti", "sltu", "sltiu", "lui", "auipc",
            "mv", "li", "la", "not", "neg", "seqz", "snez", "sltz", "sgtz",
            "mul", "mulh", "mulhsu", "mulhu", "div", "divu", "rem", "remu",
            "addw", "addiw", "subw", "sllw", "slliw", "srlw", "srliw", "sraw", "sraiw",
            "mulw", "divw", "divuw", "remw", "remuw", "sext.w", "negw"
        };
        return pure.count(b) != 0;
    }

    bool isControlFlow(const std::string& b) {
        static const std::unordered_set<std::string> cf = {
            "beq", "bne", "blt", "bge", "bltu", "bgeu", "beqz", "bnez", "blez",
            "bgez", "bltz", "bgtz", "bgt", "ble", "bgtu", "bleu",
            "j", "jal", "jr", "jalr", "ret", "call", "tail",
            "ecall", "ebreak", "mret", "sret", "uret", "wfi"
        };
        return cf.count(b) != 0;
    }

    // Anything we refuse to reason across.
    bool isBarrier(Instruction* in) {
        const std::string b = baseMnemonic(in->getMnemonic());
        return isControlFlow(b) || startsWith(b, "csr") || startsWith(b, "fence") ||
            startsWith(b, "amo") || startsWith(b, "lr.") || startsWith(b, "sc.") ||
            b == "sfence.vma";
    }

    bool isStoreMnemonic(const std::string& b) {
        static const std::unordered_set<std::string> st = {
            "sb", "sh", "sw", "sd", "fsw", "fsd", "swsp", "sdsp", "fswsp", "fsdsp"
        };
        return st.count(b) != 0;
    }

    bool isLoadMnemonic(const std::string& b) {
        static const std::unordered_set<std::string> ld = {
            "lb", "lh", "lw", "lbu", "lhu", "ld", "lwu", "flw", "fld",
            "lwsp", "ldsp", "flwsp", "fldsp"
        };
        return ld.count(b) != 0;
    }

    bool writesReg(Instruction* in, const std::string& reg) {
        if (isIgnorable(reg)) {
            return false;
        }
        return in->getNormalizedDestination() == reg;
    }

    // Compressed two-operand forms read their destination implicitly (rd = rd op rs2).
    bool readsReg(Instruction* in, const std::string& reg) {
        if (isIgnorable(reg)) {
            return false;
        }

        if (contains(in->getNormalizedSources(false), reg)) {
            return true;
        }

        static const std::unordered_set<std::string> implicitDestRead = {
            "add", "sub", "and", "or", "xor", "addi", "slli", "srli", "srai",
            "andi", "addw", "subw"
        };

        const std::string m = in->getMnemonic();
        return isCompressed(m) && implicitDestRead.count(baseMnemonic(m)) != 0 && in->getNormalizedDestination() == reg;
    }

    // True if instructions strictly between i and j are all "quiet" with respect
    // to the given registers: no barrier and none of them writes a watched register.
    bool quietBetween(const Insts& ins, std::size_t i, std::size_t j,const std::vector<std::string>& watched) {
        for (std::size_t k = i + 1; k < j; ++k) {
            Instruction* in = ins[k];
            if (in == nullptr || isBarrier(in)) {
                return false;
            }
            for (const std::string& reg : watched) {
                if (writesReg(in, reg)) {
                    return false;
                }
            }
        }
        return true;
    }

    // Same, but additionally requires that no instruction in between can change memory.
    bool memoryQuietBetween(const Insts& ins, std::size_t i, std::size_t j,const std::vector<std::string>& watched) {
        if (!quietBetween(ins, i, j, watched)) {
            return false;
        }
        for (std::size_t k = i + 1; k < j; ++k) {
            if (isStoreMnemonic(baseMnemonic(ins[k]->getMnemonic()))) {
                return false;
            }
        }
        return true;
    }

}  // namespace

// ---------------------------------------------------------------------------
// Copy recognition
// ---------------------------------------------------------------------------

bool Peephole_Optimization::getCopy(Instruction* in, std::string& dest, std::string& src) const {
    if (in == nullptr) {
        return false;
    }

    const std::string m = in->getMnemonic();
    const std::string b = baseMnemonic(m);

    dest = in->getNormalizedDestination();
    if (dest.empty()) {
        return false;
    }

    const std::vector<std::string> srcs = in->getNormalizedSources(false);
    const auto& ops = in->getOperands();

    // mv rd, rs   /   c.mv rd, rs
    if (b == "mv") {
        if (srcs.size() != 1) {
            return false;
        }
        src = srcs[0];
        return true;
    }

    // Compressed two-operand forms: rd = rd op imm/rs2. Copy of itself when identity.
    if (isCompressed(m)) {
        if (ops.size() != 2) {
            return false;
        }
        if (b == "addi" || b == "slli" || b == "srli" || b == "srai") {
            if (!immIs(ops[1], 0)) return false;
            src = dest;
            return true;
        }
        if (b == "andi") {
            if (!immIs(ops[1], -1)) return false;
            src = dest;
            return true;
        }
        if (b == "add" || b == "sub" || b == "or" || b == "xor" || b == "and") {
            // and rd, x0 would zero rd -> NOT an identity.
            if (b == "and") return false;
            if (srcs.empty() || !isZeroName(srcs.back())) return false;
            src = dest;
            return true;
        }
        return false;
    }

    if (ops.size() != 3) {
        return false;
    }

    // Immediate identities: addi/ori/xori/slli/srli/srai rd, rs, 0   andi rd, rs, -1
    if (b == "addi" || b == "ori" || b == "xori" ||
        b == "slli" || b == "srli" || b == "srai") {
        if (srcs.size() != 1 || !immIs(ops[2], 0)) return false;
        src = srcs[0];
        return true;
    }
    if (b == "andi") {
        if (srcs.size() != 1 || !immIs(ops[2], -1)) return false;
        src = srcs[0];
        return true;
    }

    // Register identities with the zero register.
    if (srcs.size() != 2) {
        return false;
    }
    if (b == "add" || b == "or" || b == "xor") {          // commutative
        if (isZeroName(srcs[1])) { src = srcs[0]; return true; }
        if (isZeroName(srcs[0])) { src = srcs[1]; return true; }
        return false;
    }
    if (b == "sub" || b == "sll" || b == "srl" || b == "sra") {   // rs2 must be zero
        if (isZeroName(srcs[1])) { src = srcs[0]; return true; }
        return false;
    }

    return false;
}

// ---------------------------------------------------------------------------
// Single-instruction rule
// ---------------------------------------------------------------------------

bool Peephole_Optimization::isNoOp(Instruction* in) const {
    if (in == nullptr) {
        return false;
    }

    const std::string b = baseMnemonic(in->getMnemonic());

    // nop / c.nop
    if (b == "nop") {
        return true;
    }

    // Pure computation whose result goes to x0 is discarded.
    // (Loads/jumps are excluded: they can fault or change control flow.)
    const std::string dest = in->getNormalizedDestination();
    if (isZeroName(dest) && isPureWriter(b)) {
        return true;
    }

    // mv x,x / addi x,x,0 / add x,x,zero / andi x,x,-1 / c.addi x,0 / ...
    std::string d, s;
    if (getCopy(in, d, s) && !isIgnorable(d) && d == s) {
        return true;
    }

    return false;
}

// ---------------------------------------------------------------------------
// Window rules
// ---------------------------------------------------------------------------

bool Peephole_Optimization::isDeadDefinition(const Insts& ins, std::size_t i, std::size_t end) const {
    Instruction* cur = ins[i];
    if (cur == nullptr) {
        return false;
    }

    if (!isPureWriter(baseMnemonic(cur->getMnemonic()))) {
        return false;
    }

    const std::string d = cur->getNormalizedDestination();
    if (isIgnorable(d)) {
        return false;
    }

    for (std::size_t k = i + 1; k < end; ++k) {
        Instruction* in = ins[k];
        if (in == nullptr || isBarrier(in)) {
            return false;               // value may escape (branch/call) -> unsafe
        }
        if (readsReg(in, d)) {
            return false;               // somebody uses it
        }
        if (writesReg(in, d)) {
            return true;                // overwritten without being read
        }
    }
    return false;
}

bool Peephole_Optimization::isRedundantCopyPair(const Insts& ins, std::size_t i, std::size_t j) const {
    std::string a, b, c, d;                      // first: a = b      second: c = d
    if (!getCopy(ins[i], a, b) || !getCopy(ins[j], c, d)) {
        return false;
    }
    if (isIgnorable(a) || isIgnorable(c) || a == b) {
        return false;
    }

    const bool reverse = (c == b && d == a);     // mv a,b ; mv b,a
    const bool repeat  = (c == a && d == b);     // mv a,b ; mv a,b
    if (!reverse && !repeat) {
        return false;
    }

    // THE FIX: a and b must still be equal when the second copy executes,
    // so nothing between the two copies may modify either register.
    return quietBetween(ins, i, j, {a, b});
}

bool Peephole_Optimization::isDuplicateComputation(const Insts& ins, std::size_t i, std::size_t j) const {
    Instruction* first = ins[i];
    Instruction* second = ins[j];

    const std::string m = first->getMnemonic();
    if (m != second->getMnemonic() || !isPureWriter(baseMnemonic(m))) {
        return false;
    }
    if (first->getOperands() != second->getOperands()) {
        return false;
    }

    const std::string dest = first->getNormalizedDestination();
    if (isIgnorable(dest)) {
        return false;
    }

    std::vector<std::string> watched = first->getNormalizedSources(false);
    if (contains(watched, dest)) {
        return false;                   // addi a,a,1 twice is NOT redundant
    }
    watched.push_back(dest);

    return quietBetween(ins, i, j, watched);
}

bool Peephole_Optimization::isRedundantReload(const Insts& ins, std::size_t i, std::size_t j) const {
    Instruction* st = ins[i];
    Instruction* ld = ins[j];

    const std::string sm = st->getMnemonic();
    const std::string lm = ld->getMnemonic();

    const bool matching = (sm == "sw" && lm == "lw") ||
                          (sm == "sd" && lm == "ld") ||
                          (sm == "fsw" && lm == "flw") ||
                          (sm == "fsd" && lm == "fld");
    if (!matching) {
        return false;
    }

    const auto& so = st->getOperands();
    const auto& lo = ld->getOperands();
    if (so.size() != 2 || lo.size() != 2) {
        return false;
    }

    // Same register text and same "offset(base)" text -> same register, same address.
    if (so[0] != lo[0] || so[1] != lo[1]) {
        return false;
    }

    if (isIgnorable(ld->getNormalizedDestination())) {
        return false;
    }

    // Value register and base register must stay untouched, memory must stay untouched.
    std::vector<std::string> watched = st->getNormalizedSources(false);
    watched.push_back(ld->getNormalizedDestination());

    return memoryQuietBetween(ins, i, j, watched);
}

bool Peephole_Optimization::isDeadStore(const Insts& ins, std::size_t i, std::size_t j) const {
    Instruction* s1 = ins[i];
    Instruction* s2 = ins[j];

    const std::string m = s1->getMnemonic();
    if (m != s2->getMnemonic() || !isStoreMnemonic(baseMnemonic(m)) || isCompressed(m)) {
        return false;
    }

    const auto& o1 = s1->getOperands();
    const auto& o2 = s2->getOperands();
    if (o1.size() != 2 || o2.size() != 2 || o1[1] != o2[1]) {
        return false;                   // different address text
    }

    const std::vector<std::string> watched = s1->getNormalizedSources(false);

    // No load/barrier may observe the first store before the second overwrites it.
    if (!quietBetween(ins, i, j, watched)) {
        return false;
    }
    for (std::size_t k = i + 1; k < j; ++k) {
        if (isLoadMnemonic(baseMnemonic(ins[k]->getMnemonic()))) {
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Driver
// ---------------------------------------------------------------------------

void Peephole_Optimization::printRemoval(Instruction* instruction, const std::string& reason) const {
    if (instruction == nullptr) {
        return;
    }

    std::cout << "[Peephole Optimization] Instruction removed\n";
    std::cout << "  Line: " << instruction->getLineNumber() << '\n';
    std::cout << "  Instruction: " << instruction->getRawLine() << '\n';
    std::cout << "  Reason: " << reason << '\n';
    std::cout << "----------------------------------------\n";
}

void Peephole_Optimization::optimizeBlock(BasicBlock* block, std::size_t windowSize) const {
    if (block == nullptr || windowSize == 0) {
        return;
    }

    bool changed = true;

    while (changed) {
        changed = false;

        const std::vector<Instruction*> ins = block->getInstructions();
        const std::size_t count = ins.size();

        if (count == 0) {
            break;
        }

        Instruction* leader = block->getLeader();

        auto removeIt = [&](Instruction* in, const char* reason) {
            printRemoval(in, reason);
            block->removeInstruction(in);
            changed = true;
        };

        for (std::size_t i = 0; i < count && !changed; ++i) {
            Instruction* cur = ins[i];
            if (cur == nullptr) {
                continue;
            }

            const std::size_t end = std::min(i + windowSize, count);
            const bool removable = (cur != leader);

            // Single-instruction rules.
            if (removable && isNoOp(cur)) {
                removeIt(cur, "no-op / result discarded");
                break;
            }
            if (removable && isDeadDefinition(ins, i, end)) {
                removeIt(cur, "result overwritten before it is read");
                break;
            }

            // Pair rules inside the window.
            for (std::size_t j = i + 1; j < end && !changed; ++j) {
                Instruction* cand = ins[j];
                if (cand == nullptr) {
                    continue;
                }

                if (isRedundantCopyPair(ins, i, j)) {
                    removeIt(cand, "redundant copy (registers already equal)");
                } else if (isDuplicateComputation(ins, i, j)) {
                    removeIt(cand, "same computation repeated with unchanged inputs");
                } else if (isRedundantReload(ins, i, j)) {
                    removeIt(cand, "reload of a value still held in the register");
                } else if (removable && isDeadStore(ins, i, j)) {
                    removeIt(cur, "store overwritten before it is read");
                }
            }
        }
    }
}

void Peephole_Optimization::run(const std::vector<BasicBlock*>& blocks, std::size_t windowSize) const {
    if (windowSize == 0) {
        std::cerr << "[Peephole Optimization] Window size must be greater than zero.\n";
        return;
    }

    for (BasicBlock* block : blocks) {
        optimizeBlock(block, windowSize);
    }
}