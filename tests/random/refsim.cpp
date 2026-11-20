// refsim: reference RV64 interpreter for the random-test subset (tests/random/SPEC.md).
//
// Build: c++ -std=c++20 -O2 tests/random/refsim.cpp -o build/random/refsim
// Usage: refsim prog.s
// Output (stdout, 18 lines): "a0 0x%016llx", "a1 0x%016llx", "m0 0x%016llx" .. "m15 0x%016llx"
//   (m<i> = 8 bytes at 0x10000000 + 8*i, read little-endian).
// Errors (unsupported syntax/instruction, bad memory access, step limit 2,000,000):
//   "ERROR <reason>" on stderr, exit 3.
//
// Text addresses mimic Kites (text at 0, 4 bytes per machine instruction; li = addi if it
// fits 12 bits, else lui [+ addiw]; la = auipc + addi), so `ra` after jal matches Kites.

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr uint64_t DATA_BASE = 0x10000000;
constexpr size_t MEM_SIZE = 128;
constexpr long MAX_STEPS = 2000000;

[[noreturn]] void fail(const std::string &why) {
    std::fprintf(stderr, "ERROR %s\n", why.c_str());
    std::exit(3);
}

const char *ABI[32] = {"zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2", "s0", "s1", "a0",
                       "a1", "a2", "a3", "a4", "a5", "a6", "a7", "s2", "s3", "s4", "s5",
                       "s6", "s7", "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"};

std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool is_ident(const std::string &s) {
    if (s.empty() || !(std::isalpha((unsigned char)s[0]) || s[0] == '_')) return false;
    for (char c : s)
        if (!(std::isalnum((unsigned char)c) || c == '_')) return false;
    return true;
}

// Kites' lexer treats any register name as a register token, so a label spelled like one
// (x5, t1, zero, f0..f31, ft0..ft11, fs0..fs11, fa0..fa7, ...) makes `jal ra, f0` a syntax
// error there. Reject them here too so such programs never count as valid.
bool is_reg_name(const std::string &s) {
    static const char *abi[] = {"zero", "ra", "sp", "gp", "tp", "fp", "t0", "t1", "t2", "t3",
                                "t4", "t5", "t6", "a0", "a1", "a2", "a3", "a4", "a5", "a6",
                                "a7", "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8",
                                "s9", "s10", "s11"};
    for (auto *a : abi)
        if (s == a) return true;
    auto numbered = [&](const std::string &pre, int maxn) {
        if (s.size() <= pre.size() || s.compare(0, pre.size(), pre) != 0) return false;
        std::string d = s.substr(pre.size());
        if (d.size() > 2 || (d.size() == 2 && d[0] == '0')) return false;
        for (char c : d)
            if (!std::isdigit((unsigned char)c)) return false;
        return std::atoi(d.c_str()) <= maxn;
    };
    return numbered("x", 31) || numbered("f", 31) || numbered("ft", 11) ||
           numbered("fs", 11) || numbered("fa", 7);
}

// Parses decimal or 0x-hex, optionally negative. Range-checked to [-2^63, 2^64).
__int128 parse_int(const std::string &tok0, int line) {
    std::string t = trim(tok0);
    bool neg = false;
    size_t i = 0;
    if (i < t.size() && (t[i] == '-' || t[i] == '+')) neg = t[i++] == '-';
    int base = 10;
    if (i + 1 < t.size() && t[i] == '0' && (t[i + 1] == 'x' || t[i + 1] == 'X')) {
        base = 16;
        i += 2;
    }
    if (i >= t.size()) fail("line " + std::to_string(line) + ": bad integer '" + t + "'");
    __int128 v = 0;
    for (; i < t.size(); ++i) {
        int d;
        char c = t[i];
        if (c >= '0' && c <= '9') d = c - '0';
        else if (base == 16 && c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (base == 16 && c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else fail("line " + std::to_string(line) + ": bad integer '" + t + "'");
        v = v * base + d;
        if (v > ((__int128)1 << 64)) fail("line " + std::to_string(line) + ": integer too large");
    }
    return neg ? -v : v;
}

int parse_reg(const std::string &tok0, int line) {
    std::string t = trim(tok0);
    for (int i = 0; i < 32; ++i)
        if (t == ABI[i]) return i;
    if (t == "fp") return 8;
    if (t.size() >= 2 && t[0] == 'x') {
        bool digits = true;
        for (size_t i = 1; i < t.size(); ++i) digits &= std::isdigit((unsigned char)t[i]) != 0;
        if (digits && t.size() <= 3) {
            int n = std::atoi(t.c_str() + 1);
            if (n < 32) return n;
        }
    }
    fail("line " + std::to_string(line) + ": bad register '" + t + "'");
}

std::vector<std::string> split_ops(const std::string &rest) {
    std::vector<std::string> out;
    if (trim(rest).empty()) return out;
    std::stringstream ss(rest);
    std::string p;
    while (std::getline(ss, p, ',')) out.push_back(trim(p));
    return out;
}

enum Op {
    ADD, SUB, AND, OR, XOR, SLL, SRL, SRA, SLT, SLTU, MUL, DIV, REM,
    ADDI, ANDI, ORI, XORI, SLTI, SLTIU, SLLI, SRLI, SRAI,
    BEQ, BNE, BLT, BGE, BLTU, BGEU,
    LW, SW, LD, SD, LI, JAL, RET
};

const std::map<std::string, Op> R_OPS = {
    {"add", ADD}, {"sub", SUB}, {"and", AND}, {"or", OR}, {"xor", XOR}, {"sll", SLL},
    {"srl", SRL}, {"sra", SRA}, {"slt", SLT}, {"sltu", SLTU}, {"mul", MUL}, {"div", DIV},
    {"rem", REM}};
const std::map<std::string, Op> I_OPS = {
    {"addi", ADDI}, {"andi", ANDI}, {"ori", ORI}, {"xori", XORI}, {"slti", SLTI},
    {"sltiu", SLTIU}, {"slli", SLLI}, {"srli", SRLI}, {"srai", SRAI}};
const std::map<std::string, Op> BR_OPS = {{"beq", BEQ}, {"bne", BNE}, {"blt", BLT},
                                          {"bge", BGE}, {"bltu", BLTU}, {"bgeu", BGEU}};
const std::map<std::string, Op> MEM_OPS = {{"lw", LW}, {"sw", SW}, {"ld", LD}, {"sd", SD}};

struct Raw {
    std::string op;
    std::vector<std::string> args;
    int line;
    uint64_t addr = 0;
    int size = 1;  // machine instructions
};

struct Insn {
    Op op;
    int rd = 0, rs1 = 0, rs2 = 0;
    int64_t imm = 0;  // immediate / offset / value
    size_t target = 0;  // instruction index for branches/jumps
    uint64_t next_addr = 0;
};

int li_size(int64_t v) {
    if (v >= -2048 && v <= 2047) return 1;
    int64_t upper = (v + 2048) >> 12;
    int64_t lower = v - (upper * 4096);
    return lower == 0 ? 1 : 2;
}

}  // namespace

int main(int argc, char **argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: refsim prog.s\n");
        return 2;
    }
    std::ifstream in(argv[1]);
    if (!in) fail(std::string("cannot open ") + argv[1]);

    bool in_data = false;
    std::vector<uint8_t> data;
    std::map<std::string, uint64_t> data_labels;
    std::map<std::string, size_t> text_labels;
    std::set<std::string> all_labels;
    std::vector<std::string> pending;
    std::vector<Raw> raw;

    std::string lineText;
    int lineno = 0;
    while (std::getline(in, lineText)) {
        ++lineno;
        size_t h = lineText.find('#');
        if (h != std::string::npos) lineText.resize(h);
        std::string line = trim(lineText);
        // leading labels
        while (true) {
            size_t c = line.find(':');
            if (c == std::string::npos) break;
            std::string name = trim(line.substr(0, c));
            if (!is_ident(name)) break;
            if (is_reg_name(name))
                fail("line " + std::to_string(lineno) + ": label '" + name +
                     "' is a register name (Kites rejects it)");
            if (!all_labels.insert(name).second) fail("duplicate label " + name);
            if (in_data) data_labels[name] = data.size();
            else pending.push_back(name);
            line = trim(line.substr(c + 1));
        }
        if (line.empty()) continue;
        size_t sp = line.find_first_of(" \t");
        std::string op = line.substr(0, sp);
        std::string rest = sp == std::string::npos ? "" : line.substr(sp + 1);
        if (op == ".data") { in_data = true; continue; }
        if (op == ".text") { in_data = false; continue; }
        if (op == ".word") {
            if (!in_data) fail("line " + std::to_string(lineno) + ": .word outside .data");
            for (auto &t : split_ops(rest)) {
                __int128 v = parse_int(t, lineno);
                if (v < -((__int128)1 << 31) || v >= ((__int128)1 << 32))
                    fail("line " + std::to_string(lineno) + ": .word value out of range");
                uint32_t w = (uint32_t)(uint64_t)v;
                for (int k = 0; k < 4; ++k) data.push_back((w >> (8 * k)) & 0xff);
            }
            continue;
        }
        if (op[0] == '.') fail("line " + std::to_string(lineno) + ": unsupported directive " + op);
        if (in_data) fail("line " + std::to_string(lineno) + ": instruction in .data");
        for (auto &n : pending) text_labels[n] = raw.size();
        pending.clear();
        raw.push_back({op, split_ops(rest), lineno});
    }
    for (auto &n : pending) text_labels[n] = raw.size();
    if (data.size() > MEM_SIZE) fail("data larger than 128 bytes");

    uint64_t addr = 0;
    for (auto &r : raw) {
        r.addr = addr;
        if (r.op == "li") {
            if (r.args.size() != 2) fail("line " + std::to_string(r.line) + ": li needs 2 operands");
            __int128 v = parse_int(r.args[1], r.line);
            if (v < -((__int128)1 << 31) || v >= ((__int128)1 << 31))
                fail("line " + std::to_string(r.line) + ": li immediate not signed 32-bit");
            r.size = li_size((int64_t)v);
        } else if (r.op == "la") {
            r.size = 2;
        }
        addr += 4 * r.size;
    }
    const size_t n = raw.size();
    std::map<uint64_t, size_t> addr_to_idx;
    for (size_t i = 0; i < n; ++i) addr_to_idx[raw[i].addr] = i;
    addr_to_idx[addr] = n;

    std::vector<Insn> code;
    for (auto &r : raw) {
        const std::string L = "line " + std::to_string(r.line) + ": ";
        auto &a = r.args;
        auto need = [&](size_t k) {
            if (a.size() != k) fail(L + r.op + " expects " + std::to_string(k) + " operands");
        };
        auto label = [&](const std::string &s) -> size_t {
            auto it = text_labels.find(trim(s));
            if (it == text_labels.end()) fail(L + "unknown text label '" + s + "'");
            return it->second;
        };
        Insn I{};
        I.next_addr = r.addr + 4 * r.size;
        if (auto it = R_OPS.find(r.op); it != R_OPS.end()) {
            need(3);
            I.op = it->second;
            I.rd = parse_reg(a[0], r.line);
            I.rs1 = parse_reg(a[1], r.line);
            I.rs2 = parse_reg(a[2], r.line);
        } else if (auto it = I_OPS.find(r.op); it != I_OPS.end()) {
            need(3);
            I.op = it->second;
            I.rd = parse_reg(a[0], r.line);
            I.rs1 = parse_reg(a[1], r.line);
            __int128 v = parse_int(a[2], r.line);
            if (I.op == SLLI || I.op == SRLI || I.op == SRAI) {
                if (v < 0 || v > 63) fail(L + "shift amount out of range");
            } else if (v < -2048 || v > 2047) {
                fail(L + "immediate out of 12-bit range");
            }
            I.imm = (int64_t)v;
        } else if (auto it = BR_OPS.find(r.op); it != BR_OPS.end()) {
            need(3);
            I.op = it->second;
            I.rs1 = parse_reg(a[0], r.line);
            I.rs2 = parse_reg(a[1], r.line);
            I.target = label(a[2]);
        } else if (r.op == "beqz" || r.op == "bnez") {
            need(2);
            I.op = r.op == "beqz" ? BEQ : BNE;
            I.rs1 = parse_reg(a[0], r.line);
            I.rs2 = 0;
            I.target = label(a[1]);
        } else if (auto it = MEM_OPS.find(r.op); it != MEM_OPS.end()) {
            need(2);
            I.op = it->second;
            const std::string &m = a[1];
            size_t lp = m.find('('), rp = m.find(')');
            if (lp == std::string::npos || rp == std::string::npos || rp < lp ||
                !trim(m.substr(rp + 1)).empty())
                fail(L + "bad memory operand '" + m + "'");
            std::string off = trim(m.substr(0, lp));
            I.imm = off.empty() ? 0 : (int64_t)parse_int(off, r.line);
            if (I.imm < -2048 || I.imm > 2047) fail(L + "offset out of 12-bit range");
            I.rs1 = parse_reg(m.substr(lp + 1, rp - lp - 1), r.line);
            if (I.op == SW || I.op == SD) I.rs2 = parse_reg(a[0], r.line);
            else I.rd = parse_reg(a[0], r.line);
        } else if (r.op == "li") {
            need(2);
            I.op = LI;
            I.rd = parse_reg(a[0], r.line);
            I.imm = (int64_t)parse_int(a[1], r.line);
        } else if (r.op == "la") {
            need(2);
            auto it = data_labels.find(a[1]);
            if (it == data_labels.end()) fail(L + "la of unknown data label '" + a[1] + "'");
            I.op = LI;
            I.rd = parse_reg(a[0], r.line);
            I.imm = (int64_t)(DATA_BASE + it->second);
        } else if (r.op == "mv") {
            need(2);
            I.op = ADDI;
            I.rd = parse_reg(a[0], r.line);
            I.rs1 = parse_reg(a[1], r.line);
        } else if (r.op == "neg") {
            need(2);
            I.op = SUB;
            I.rd = parse_reg(a[0], r.line);
            I.rs1 = 0;
            I.rs2 = parse_reg(a[1], r.line);
        } else if (r.op == "nop") {
            need(0);
            I.op = ADDI;
        } else if (r.op == "j") {
            need(1);
            I.op = JAL;
            I.rd = 0;
            I.target = label(a[0]);
        } else if (r.op == "jal") {
            std::vector<std::string> b = a;
            if (b.size() == 1) b.insert(b.begin(), "ra");
            if (b.size() != 2) fail(L + "jal expects 2 operands");
            I.op = JAL;
            I.rd = parse_reg(b[0], r.line);
            I.target = label(b[1]);
        } else if (r.op == "ret") {
            need(0);
            I.op = RET;
        } else {
            fail(L + "unsupported instruction '" + r.op + "'");
        }
        code.push_back(I);
    }

    uint64_t x[32] = {0};
    uint8_t mem[MEM_SIZE] = {0};
    for (size_t i = 0; i < data.size(); ++i) mem[i] = data[i];

    auto memcheck = [&](uint64_t ea, unsigned size) -> size_t {
        uint64_t off = ea - DATA_BASE;
        if (ea < DATA_BASE || off + size > MEM_SIZE || off % size)
            fail("bad memory access at 0x" + [&] {
                char b[32];
                std::snprintf(b, sizeof b, "%llx", (unsigned long long)ea);
                return std::string(b);
            }());
        return (size_t)off;
    };

    size_t pc = 0;
    long steps = 0;
    while (pc < n) {
        if (steps >= MAX_STEPS) fail("step limit 2000000 exceeded");
        ++steps;
        const Insn &I = code[pc];
        size_t next = pc + 1;
        uint64_t a = x[I.rs1], b = x[I.rs2], v = 0;
        int64_t sa = (int64_t)a, sb = (int64_t)b;
        uint64_t uimm = (uint64_t)I.imm;
        bool write = true;
        switch (I.op) {
        case ADD: v = a + b; break;
        case SUB: v = a - b; break;
        case AND: v = a & b; break;
        case OR: v = a | b; break;
        case XOR: v = a ^ b; break;
        case SLL: v = a << (b & 63); break;
        case SRL: v = a >> (b & 63); break;
        case SRA: v = (uint64_t)(sa >> (b & 63)); break;
        case SLT: v = sa < sb; break;
        case SLTU: v = a < b; break;
        case MUL: v = a * b; break;
        case DIV:
            if (sb == 0) v = ~0ull;
            else if (sa == INT64_MIN && sb == -1) v = (uint64_t)INT64_MIN;
            else v = (uint64_t)(sa / sb);  // C++ truncates toward zero
            break;
        case REM:
            if (sb == 0) v = a;
            else if (sa == INT64_MIN && sb == -1) v = 0;
            else v = (uint64_t)(sa % sb);
            break;
        case ADDI: v = a + uimm; break;
        case ANDI: v = a & uimm; break;
        case ORI: v = a | uimm; break;
        case XORI: v = a ^ uimm; break;
        case SLTI: v = sa < I.imm; break;
        case SLTIU: v = a < uimm; break;
        case SLLI: v = a << I.imm; break;
        case SRLI: v = a >> I.imm; break;
        case SRAI: v = (uint64_t)(sa >> I.imm); break;
        case LI: v = uimm; break;
        case BEQ: case BNE: case BLT: case BGE: case BLTU: case BGEU: {
            bool t = I.op == BEQ ? a == b : I.op == BNE ? a != b : I.op == BLT ? sa < sb
                   : I.op == BGE ? sa >= sb : I.op == BLTU ? a < b : a >= b;
            if (t) next = I.target;
            write = false;
            break;
        }
        case JAL:
            v = I.next_addr;
            next = I.target;
            break;
        case RET: {
            auto it = addr_to_idx.find(x[1]);
            if (it == addr_to_idx.end()) fail("ret to bad address");
            next = it->second;
            write = false;
            break;
        }
        case LW: {
            size_t o = memcheck(a + uimm, 4);
            uint32_t w = 0;
            for (int k = 0; k < 4; ++k) w |= (uint32_t)mem[o + k] << (8 * k);
            v = (uint64_t)(int64_t)(int32_t)w;
            break;
        }
        case LD: {
            size_t o = memcheck(a + uimm, 8);
            for (int k = 0; k < 8; ++k) v |= (uint64_t)mem[o + k] << (8 * k);
            break;
        }
        case SW: case SD: {
            unsigned sz = I.op == SW ? 4 : 8;
            size_t o = memcheck(a + uimm, sz);
            for (unsigned k = 0; k < sz; ++k) mem[o + k] = (b >> (8 * k)) & 0xff;
            write = false;
            break;
        }
        }
        if (write && I.rd != 0) x[I.rd] = v;
        pc = next;
    }

    std::printf("a0 0x%016llx\n", (unsigned long long)x[10]);
    std::printf("a1 0x%016llx\n", (unsigned long long)x[11]);
    for (int r = 0; r < 16; ++r) {
        uint64_t w = 0;
        for (int k = 0; k < 8; ++k) w |= (uint64_t)mem[8 * r + k] << (8 * k);
        std::printf("m%d 0x%016llx\n", r, (unsigned long long)w);
    }
    return 0;
}
