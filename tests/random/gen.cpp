// Random RISC-V program generator for optimizer correctness tests.
//
// Contract: tests/random/SPEC.md.  Standard library only, deterministic per seed
// (std::mt19937_64 plus our own range helpers, so output is identical across compilers).
//
// Build: c++ -std=c++20 -O2 tests/random/gen.cpp -o build/random/gen
// Usage: build/random/gen --seed N [--size small|medium|large] [--stats]
//        The program goes to stdout; --stats prints one summary line to stderr.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <random>
#include <set>
#include <string>
#include <vector>

using std::string;
using std::vector;

namespace {

const vector<string> T_REGS = {"t0", "t1", "t2", "t3", "t4", "t5", "t6"};
const vector<string> A_REGS = {"a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7"};
const vector<string> S_REGS = {"s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9"};

const vector<string> R_OPS = {"add", "sub", "and", "or", "xor", "sll", "srl",
                              "sra", "slt", "sltu", "mul", "div", "rem"};
const vector<string> I_OPS = {"addi", "andi", "ori", "xori", "slti", "sltiu"};
const vector<string> SH_OPS = {"slli", "srli", "srai"};
const vector<string> BRANCH2 = {"beq", "bne", "blt", "bge", "bltu", "bgeu"};
const vector<string> BRANCH1 = {"beqz", "bnez"};

const vector<int64_t> EDGE_IMM12 = {0, -1, 1, 2047, -2048, 2046, -2047};
const vector<int64_t> EDGE_LI = {0, -1, 1, 2047, -2048, 2048, -2049, 0x7FFFFFFF, -0x80000000LL,
                                 0x12345678, -0x12345678, 0x7FF, 0x800, 0xFFFF, 0x10000,
                                 0x55555555, -0x55555556};
const vector<int> EDGE_SH = {0, 1, 31, 32, 63};

vector<string> concat(std::initializer_list<vector<string>> parts) {
    vector<string> r;
    for (auto &p : parts) r.insert(r.end(), p.begin(), p.end());
    return r;
}

const vector<string> VALUE_REGS = concat({T_REGS, A_REGS, S_REGS});
const vector<string> FUNC_REGS = concat({T_REGS, A_REGS});

string hex32(int64_t v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "0x%llx", (unsigned long long)(v & 0xFFFFFFFFLL));
    return buf;
}
string hexpos(int64_t v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "0x%llx", (unsigned long long)v);
    return buf;
}
string S(int64_t v) { return std::to_string(v); }

struct Stats {
    int loops = 0, nested = 0, calls = 0, diamonds = 0, unreach = 0;
};

class Gen {
public:
    Gen(uint64_t seed, const string &size) : size_(size) {
        uint64_t salt = size == "small" ? 1 : size == "medium" ? 2 : 3;
        rng_.seed(seed * 0x9E3779B97F4A7C15ULL ^ (salt << 56) ^ 0x5DEECE66DULL);
        int lo, hi, pool_n, nf;
        if (size == "small") { lo = 4; hi = 9; pool_n = 6; nf = 1; }
        else if (size == "medium") { lo = 28; hi = 50; pool_n = 12; nf = 2; }
        else { lo = 100; hi = 185; pool_n = 23; nf = 4; }
        budget_ = randint(lo, hi);
        vector<string> p = VALUE_REGS;
        shuffle(p);
        p.resize(pool_n);
        for (auto &r : VALUE_REGS)
            if (std::find(p.begin(), p.end(), r) != p.end()) pool_.push_back(r);
        n_funcs_ = randint(0, nf);
        if (size != "small" && n_funcs_ == 0) n_funcs_ = 1;
    }

    string program();
    Stats stats;
    int instrs = 0;

private:
    // ---------------------------------------------------------------- rng
    std::mt19937_64 rng_;
    int64_t randint(int64_t lo, int64_t hi) {  // inclusive
        uint64_t span = (uint64_t)(hi - lo) + 1;
        return lo + (int64_t)(rng_() % span);
    }
    double rnd() { return (double)(rng_() >> 11) * (1.0 / 9007199254740992.0); }
    template <class T> const T &choice(const vector<T> &v) { return v[(size_t)randint(0, (int64_t)v.size() - 1)]; }
    template <class T> void shuffle(vector<T> &v) {
        for (size_t i = v.size(); i > 1; --i) std::swap(v[i - 1], v[(size_t)randint(0, (int64_t)i - 1)]);
    }

    string size_;
    int budget_ = 0, n_funcs_ = 0;
    vector<string> pool_;
    vector<string> out_;
    int count_ = 0, label_n_ = 0, loop_depth_ = 0;

    // ------------------------------------------------------------- helpers
    string lab() { return "L" + S(++label_n_); }
    void emit(const string &t) { out_.push_back("    " + t); ++count_; }
    void label(const string &n) { out_.push_back(n + ":"); }

    string reg(const vector<string> &exclude = {}) {
        vector<string> c;
        for (auto &r : pool_)
            if (std::find(exclude.begin(), exclude.end(), r) == exclude.end()) c.push_back(r);
        return c.empty() ? choice(pool_) : choice(c);
    }
    int64_t imm12() {
        double r = rnd();
        if (r < 0.3) return choice(EDGE_IMM12);
        if (r < 0.7) return randint(-16, 16);
        return randint(-2048, 2047);
    }
    int64_t li_imm() {
        double r = rnd();
        if (r < 0.35) return choice(EDGE_LI);
        if (r < 0.75) return randint(-100, 100);
        return randint(-2147483648LL, 2147483647LL);
    }
    int shamt() { return rnd() < 0.5 ? choice(EDGE_SH) : (int)randint(0, 63); }
    string fmt_li(int64_t v) { return (rnd() < 0.3 && v >= 0) ? hexpos(v) : S(v); }

    // Body memory traffic stays in words 0..15 (offsets 0..60); words 16..31
    // are written by the result stores at `done`.
    std::pair<string, int> mem_word(bool store) {
        if (rnd() < 0.5) return {store ? "sw" : "lw", 4 * (int)randint(0, 15)};
        return {store ? "sd" : "ld", 8 * (int)randint(0, 7)};
    }
    string mem(const std::pair<string, int> &m, const string &r) {
        return m.first + " " + r + ", " + S(m.second) + "(s0)";
    }
    string r3(const string &op, const string &d, const string &a, const string &b) {
        return op + " " + d + ", " + a + ", " + b;
    }
    string ri(const string &op, const string &d, const string &a, int64_t imm) {
        return op + " " + d + ", " + a + ", " + S(imm);
    }

    // --------------------------------------------------------------- atoms
    string alu(string rd = "", const vector<string> &srcs = {}, const vector<string> &excl = {}) {
        if (rd.empty()) rd = reg(excl);
        auto pick = [&]() { return srcs.empty() ? reg() : choice(srcs); };
        double k = rnd();
        if (k < 0.45) { string o = choice(R_OPS); string a = pick(); emit(r3(o, rd, a, pick())); }
        else if (k < 0.75) { string o = choice(I_OPS); string a = pick(); emit(ri(o, rd, a, imm12())); }
        else if (k < 0.9) { string o = choice(SH_OPS); string a = pick(); emit(ri(o, rd, a, shamt())); }
        else if (k < 0.95) emit("neg " + rd + ", " + pick());
        else emit("mv " + rd + ", " + pick());
        return rd;
    }

    // -------------------------------------------------------------- blocks
    void b_const_chain() {
        string r = reg();
        emit("li " + r + ", " + fmt_li(li_imm()));
        string cur = r;
        int n = (int)randint(1, 4);
        for (int i = 0; i < n; ++i) {
            string nd = rnd() < 0.6 ? reg() : cur;
            double k = rnd();
            if (k < 0.4) {
                static const vector<string> ops = concat({I_OPS, {"addi", "addi"}});
                string o = choice(ops);
                emit(ri(o, nd, cur, imm12()));
            } else if (k < 0.6) {
                string o = choice(SH_OPS);
                emit(ri(o, nd, cur, shamt()));
            } else if (k < 0.8) {
                string r2 = reg({cur});
                emit("li " + r2 + ", " + fmt_li(li_imm()));
                emit(r3(choice(R_OPS), nd, cur, r2));
            } else {
                string o = choice(R_OPS);
                emit(r3(o, nd, cur, reg()));
            }
            cur = nd;
        }
    }

    void b_copy_chain() {
        string cur = reg();
        int n = (int)randint(1, 3);
        for (int i = 0; i < n; ++i) {
            string nd = reg({cur});
            emit("mv " + nd + ", " + cur);
            cur = nd;
        }
        n = (int)randint(1, 2);
        for (int i = 0; i < n; ++i) {
            string o = choice(R_OPS);
            string d = reg();
            emit(r3(o, d, cur, reg()));
        }
    }

    void b_repeat_expr() {
        string x = reg(), y = reg();
        static const vector<string> ops = concat({R_OPS, {"addi", "slli", "xori"}});
        string op = choice(ops);
        string tail;
        if (std::find(R_OPS.begin(), R_OPS.end(), op) != R_OPS.end()) tail = ", " + x + ", " + y;
        else if (op == "slli") tail = ", " + x + ", " + S(shamt());
        else tail = ", " + x + ", " + S(imm12());
        string d1 = reg({x, y});
        emit(op + " " + d1 + tail);
        int n = (int)randint(0, 2);
        for (int i = 0; i < n; ++i) alu("", {}, {x, y, d1});  // filler not touching x, y, d1
        string d2 = reg({x, y});
        emit(op + " " + d2 + tail);
        static const vector<string> comb = {"add", "xor", "sub"};
        string o = choice(comb);
        emit(r3(o, reg(), d1, d2));
    }

    void b_useless() {
        string r = reg();
        switch (randint(0, 6)) {
        case 0: emit("addi " + r + ", " + r + ", 0"); break;
        case 1: emit("mv " + r + ", " + r); break;
        case 2: emit("nop"); break;
        case 3: emit("add " + r + ", " + reg() + ", zero"); break;
        case 4: {  // result overwritten before it is read
            string o = choice(R_OPS);
            string a = reg();
            emit(r3(o, r, a, reg()));
            emit("li " + r + ", " + fmt_li(li_imm()));
            break;
        }
        case 5: emit("ori " + r + ", " + r + ", 0"); break;
        default: {
            static const vector<string> ops = {"slli", "srli", "srai", "xori"};
            emit(choice(ops) + " " + r + ", " + r + ", 0");
        }
        }
    }

    void b_dead_store() {
        string r = reg();
        alu(r);
        vector<string> others;
        for (auto &x : pool_) if (x != r) others.push_back(x);
        alu(r, others);
    }

    void b_unreach() {
        stats.unreach++;
        string L = lab();
        emit("j " + L);
        int n = (int)randint(1, 3);
        for (int i = 0; i < n; ++i) alu();
        label(L);
    }

    void b_alu() {
        int n = (int)randint(1, 3);
        for (int i = 0; i < n; ++i) alu();
    }

    void b_edge() {
        string r = reg();
        emit("li " + r + ", " + fmt_li(choice(EDGE_LI)));
        double k = rnd();
        if (k < 0.5) {
            string o = choice(SH_OPS);
            string d = reg();
            emit(ri(o, d, r, choice(EDGE_SH)));
        } else if (k < 0.8) {
            string a = reg({r});
            static const vector<int64_t> amts = {0, 31, 32, 63, 64, 65, -1};
            emit("li " + a + ", " + S(choice(amts)));
            static const vector<string> ops = {"sll", "srl", "sra"};
            string o = choice(ops);
            emit(r3(o, reg(), r, a));
        } else {
            string o = choice(I_OPS);
            string d = reg();
            emit(ri(o, d, r, choice(EDGE_IMM12)));
        }
    }

    void b_divmul() {
        static const vector<string> dr = {"div", "rem"};
        static const vector<string> drm = {"div", "rem", "mul"};
        string r = reg();
        double k = rnd();
        if (k < 0.3) {  // division by zero
            string z = reg();
            emit("li " + z + ", 0");
            string o = choice(dr);
            emit(r3(o, r, reg({z}), z));
        } else if (k < 0.5) {  // overflow: INT64_MIN / -1
            string m = reg(), n = reg({m});
            emit("li " + m + ", 1");
            emit("slli " + m + ", " + m + ", 63");
            emit("li " + n + ", -1");
            emit(r3(choice(dr), r, m, n));
        } else {  // constant divisors, negative operands, truncation
            string a = reg(), b = reg();
            static const vector<int64_t> ds = {-7, 7, 3, -3, 2, -2, 1};
            emit("li " + b + ", " + S(choice(ds)));
            emit(r3(choice(drm), r, a, b));
        }
    }

    void b_mem() {
        double k = rnd();
        if (k < 0.4) {  // store then load of the same address
            auto st = mem_word(true);
            emit(mem(st, reg()));
            if (rnd() < 0.5) alu();
            string ld = st.first == "sw" ? "lw" : "ld";
            if (rnd() < 0.2 && st.first == "sd") ld = "lw";  // width mismatch, same address
            emit(mem({ld, st.second}, reg()));
        } else if (k < 0.75) {  // independent loads next to dependent long-latency ops
            static const vector<string> o1 = {"mul", "div", "rem", "add"};
            static const vector<string> o2 = {"mul", "add", "xor"};
            string a = reg();
            emit(mem(mem_word(false), a));
            string op = choice(o1);
            string d = reg({a});
            emit(r3(op, d, a, reg()));
            auto m2 = mem_word(false);
            string b = reg({a});
            emit(mem(m2, b));
            op = choice(o2);
            d = reg();
            string s1 = reg();
            emit(r3(op, d, s1, reg()));
            op = choice(R_OPS);
            d = reg();
            emit(r3(op, d, b, reg()));
        } else {
            auto st = mem_word(true);
            emit(mem(st, reg()));
        }
    }

    void b_call() {
        if (n_funcs_ == 0) { b_alu(); return; }
        stats.calls++;
        emit("jal ra, fn" + S(randint(0, n_funcs_ - 1)));
    }

    string cond() {
        if (rnd() < 0.25) {
            string o = choice(BRANCH1);
            return o + " " + reg();
        }
        string o = choice(BRANCH2);
        string a = reg();
        return o + " " + a + ", " + reg();
    }

    void small_seq(int n) {
        for (int i = 0; i < n; ++i) {
            double k = rnd();
            if (k < 0.6) alu();
            else if (k < 0.75) b_useless();
            else if (k < 0.9) b_mem();
            else b_const_chain();
        }
    }

    void b_diamond() {
        stats.diamonds++;
        string Lelse = lab(), Lend = lab();
        bool has_else = rnd() < 0.7;
        emit(cond() + ", " + Lelse);
        small_seq((int)randint(1, 3));
        if (has_else) {
            emit("j " + Lend);
            label(Lelse);
            small_seq((int)randint(1, 3));
            label(Lend);
        } else {
            label(Lelse);
        }
    }

    static std::set<string> written_regs(const vector<string> &lines, size_t from) {
        std::set<string> w;
        for (size_t i = from; i < lines.size(); ++i) {
            string ln = lines[i];
            if (ln.empty() || ln.back() == ':') continue;
            for (auto &c : ln) if (c == ',') c = ' ';
            vector<string> parts;
            size_t p = 0;
            while (p < ln.size()) {
                while (p < ln.size() && ln[p] == ' ') ++p;
                size_t q = p;
                while (q < ln.size() && ln[q] != ' ') ++q;
                if (q > p) parts.push_back(ln.substr(p, q - p));
                p = q;
            }
            if (parts.empty()) continue;
            const string &op = parts[0];
            if (op == "sw" || op == "sd" || op == "j" || op == "ret" || op == "nop" ||
                std::find(BRANCH1.begin(), BRANCH1.end(), op) != BRANCH1.end() ||
                std::find(BRANCH2.begin(), BRANCH2.end(), op) != BRANCH2.end())
                continue;
            if (op == "jal") { w.insert(FUNC_REGS.begin(), FUNC_REGS.end()); continue; }
            if (parts.size() > 1) w.insert(parts[1]);
        }
        return w;
    }

    void b_loop(const string &counter = "s10") {
        stats.loops++;
        if (counter == "s11") stats.nested++;
        if (rnd() < 0.7) {
            emit("li " + counter + ", " + S(randint(1, 12)));
        } else {
            emit("andi " + counter + ", " + reg() + ", 7");
            emit("addi " + counter + ", " + counter + ", 1");
        }
        string Ltop = lab();
        label(Ltop);
        loop_depth_++;
        size_t start = out_.size();
        string acc = reg();
        int n = (int)randint(2, 6);
        for (int i = 0; i < n; ++i) {
            double k = rnd();
            if (k < 0.45) alu();
            else if (k < 0.6) b_mem();
            else if (k < 0.7 && loop_depth_ == 1) b_diamond();
            else if (k < 0.78) b_call();
            else if (k < 0.86) b_repeat_expr();
            else if (k < 0.92 && counter == "s10" && rnd() < 0.4) b_loop("s11");
            else b_useless();
        }
        // loop-carried accumulation so every iteration matters
        static const vector<string> accops = {"add", "xor", "sub"};
        vector<string> accsrc = pool_;
        accsrc.push_back(counter);
        string ao = choice(accops);
        emit(r3(ao, acc, acc, choice(accsrc)));
        // invariant work: a constant, or an expression of registers not written in the loop
        if (rnd() < 0.8) {
            std::set<string> written = written_regs(out_, start);
            string inv = reg();
            vector<string> stable;
            for (auto &r : pool_)
                if (!written.count(r) && r != inv) stable.push_back(r);
            vector<string> body;
            if (rnd() < 0.4 || stable.empty()) {
                body.push_back("li " + inv + ", " + fmt_li(li_imm()));
            } else {
                static const vector<string> iops = {"add", "mul", "xor", "sub", "and"};
                string o = choice(iops);
                string x = choice(stable);
                body.push_back(r3(o, inv, x, choice(stable)));
            }
            string tgt = acc != inv ? acc : reg({inv});
            static const vector<string> uops = {"add", "xor"};
            body.push_back(r3(choice(uops), tgt, tgt, inv));
            size_t pos = (size_t)randint((int64_t)start, (int64_t)out_.size());
            for (auto it = body.rbegin(); it != body.rend(); ++it) {
                out_.insert(out_.begin() + (long)pos, "    " + *it);
                ++count_;
            }
        }
        loop_depth_--;
        emit("addi " + counter + ", " + counter + ", -1");
        emit("bnez " + counter + ", " + Ltop);
    }

    // ------------------------------------------------------------- program
    void body() {
        // ensure some initial state
        vector<string> p = pool_;
        shuffle(p);
        int k = (int)std::min<int64_t>((int64_t)p.size(), randint(2, 4));
        for (int i = 0; i < k; ++i) {
            if (rnd() < 0.5) emit(mem(mem_word(false), p[i]));
            else emit("li " + p[i] + ", " + fmt_li(li_imm()));
        }
        if (size_ != "small") { b_loop(); b_diamond(); }
        struct B { void (Gen::*fn)(); int w; };
        static const B blocks[] = {
            {&Gen::b_const_chain, 10}, {&Gen::b_copy_chain, 7}, {&Gen::b_repeat_expr, 7},
            {&Gen::b_useless, 6},      {&Gen::b_dead_store, 4}, {&Gen::b_unreach, 3},
            {&Gen::b_alu, 10},         {&Gen::b_edge, 5},       {&Gen::b_divmul, 4},
            {&Gen::b_mem, 9},          {&Gen::b_call, 4},       {&Gen::b_diamond, 8},
            {&Gen::b_loop_top, 6},
        };
        int total = 0;
        for (auto &b : blocks) total += b.w;
        while (count_ < budget_) {
            int x = (int)randint(0, total - 1);
            for (auto &b : blocks) {
                if (x < b.w) { (this->*b.fn)(); break; }
                x -= b.w;
            }
        }
    }
    void b_loop_top() { b_loop("s10"); }

    vector<string> func(int i) {
        vector<string> lines = {"fn" + S(i) + ":"};
        int n = (int)randint(1, 5);
        for (int j = 0; j < n; ++j) {
            double k = rnd();
            string rd = choice(FUNC_REGS);
            if (k < 0.5) {
                string o = choice(R_OPS);
                string a = choice(FUNC_REGS);
                lines.push_back("    " + r3(o, rd, a, choice(FUNC_REGS)));
            } else if (k < 0.75) {
                string o = choice(I_OPS);
                string a = choice(FUNC_REGS);
                lines.push_back("    " + ri(o, rd, a, imm12()));
            } else if (k < 0.85) {
                string o = choice(SH_OPS);
                string a = choice(FUNC_REGS);
                lines.push_back("    " + ri(o, rd, a, shamt()));
            } else if (k < 0.93) {
                lines.push_back("    " + mem(mem_word(false), rd));
            } else {
                lines.push_back("    " + mem(mem_word(true), rd));
            }
        }
        lines.push_back("    ret");
        return lines;
    }

    vector<string> data() {
        vector<string> w;
        static const vector<int64_t> edge = {0, 1, -1, 0x7FFFFFFF, -0x80000000LL, 7, -7};
        for (int i = 0; i < 16; ++i) {
            double k = rnd();
            int64_t v;
            if (k < 0.2) v = choice(edge);
            else if (k < 0.6) v = randint(-1000, 1000);
            else v = randint(-2147483648LL, 2147483647LL);
            w.push_back(rnd() < 0.3 ? hex32(v) : S(v));
        }
        for (int i = 0; i < 16; ++i) w.push_back("0");
        return w;
    }
};

string Gen::program() {
    body();
    vector<string> funcs;
    for (int i = 0; i < n_funcs_; ++i) {
        auto f = func(i);
        funcs.insert(funcs.end(), f.begin(), f.end());
    }
    vector<string> results;
    if (pool_.size() >= 8) {
        vector<string> p = pool_;
        shuffle(p);
        results.assign(p.begin(), p.begin() + 8);
    } else {
        for (int i = 0; i < 8; ++i) results.push_back(choice(pool_));
    }
    vector<string> tail = {"done:"};
    for (int i = 0; i < 8; ++i) tail.push_back("    sd " + results[i] + ", " + S(64 + 8 * i) + "(s0)");
    auto in_pool = [&](const string &r) { return std::find(pool_.begin(), pool_.end(), r) != pool_.end(); };
    if (!in_pool("a0")) tail.push_back("    li a0, 0");
    if (!in_pool("a1")) tail.push_back("    li a1, 0");
    int i = 0;
    for (auto &r : pool_) {
        if (r == "a0" || r == "a1") continue;
        tail.push_back(i % 2 == 0 ? "    add a0, a0, " + r : "    xor a1, a1, " + r);
        ++i;
    }
    tail.push_back("    xor a1, a1, a0");

    string s = ".data\narr: .word ";
    auto d = data();
    for (size_t j = 0; j < d.size(); ++j) s += (j ? ", " : "") + d[j];
    s += "\n.text\n    la s0, arr\n";
    instrs = 1;
    auto add = [&](const vector<string> &v) {
        for (auto &l : v) {
            s += l + "\n";
            if (l.rfind("    ", 0) == 0) ++instrs;
        }
    };
    add(out_);
    add({"    j done"});
    add(funcs);
    add(tail);
    return s;
}

}  // namespace

int main(int argc, char **argv) {
    uint64_t seed = 0;
    string size = "medium";
    bool want_stats = false, have_seed = false;
    for (int i = 1; i < argc; ++i) {
        string a = argv[i];
        if (a == "--seed" && i + 1 < argc) { seed = std::strtoull(argv[++i], nullptr, 10); have_seed = true; }
        else if (a == "--size" && i + 1 < argc) size = argv[++i];
        else if (a == "--stats") want_stats = true;
        else { std::fprintf(stderr, "usage: gen --seed N [--size small|medium|large] [--stats]\n"); return 2; }
    }
    if (!have_seed || (size != "small" && size != "medium" && size != "large")) {
        std::fprintf(stderr, "usage: gen --seed N [--size small|medium|large] [--stats]\n");
        return 2;
    }
    Gen g(seed, size);
    std::cout << g.program();
    if (want_stats)
        std::fprintf(stderr, "instrs=%d loops=%d nested=%d calls=%d diamonds=%d unreach=%d\n", g.instrs,
                     g.stats.loops, g.stats.nested, g.stats.calls, g.stats.diamonds, g.stats.unreach);
    return 0;
}
