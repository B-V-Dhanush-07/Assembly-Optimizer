#include "EquivalenceChecker.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <sstream>
#include <thread>

#ifndef _WIN32
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace EquivalenceChecker {

namespace {

const char* kDataStart = "0x10000000";   // Kites puts .data here (config.h: data_section_start)

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool isExecutable(const fs::path& path) {
    std::error_code ec;
    return fs::is_regular_file(path, ec);
}

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    const size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Removes a "# ..." comment (good enough for finding labels; strings are not labels).
std::string stripComment(const std::string& line) {
    const size_t hash = line.find('#');
    return hash == std::string::npos ? line : line.substr(0, hash);
}

// Kites only understands a few directives. Translate the common GNU spellings and drop the
// ones that do not change what the program computes (.globl, .align, .type, .size, ...).
// Both programs go through this, so it cannot hide a difference between them.
std::string toKitesDialect(const std::string& line) {
    std::string code = trim(stripComment(line));
    std::string label;
    const size_t colon = code.find(':');
    if (colon != std::string::npos && code.find('"') > colon && code[0] != '.') {   // "arr: .word 1"
        label = code.substr(0, colon + 1);
        code = trim(code.substr(colon + 1));
    }
    // Kites lists `call` / `tail` but its assembler has no rule for them ("Expected: call
    // <text label>"), so every program with a function call failed to assemble. Use the
    // jumps they stand for: call f -> jal ra, f (ra = return address), tail f -> j f.
    {
        const size_t space = code.find_first_of(" \t");
        const std::string op = space == std::string::npos ? code : code.substr(0, space);
        const std::string target = space == std::string::npos ? "" : trim(code.substr(space));
        const bool oneTarget = !target.empty() && target.find_first_of(" \t,") == std::string::npos;
        if (oneTarget && (op == "call" || op == "tail"))
            return (label.empty() ? "" : label + " ") + "    " + (op == "call" ? "jal  ra, " : "j    ") + target;
    }
    if (code.empty() || code[0] != '.') return line;            // instruction, label or comment

    const size_t space = code.find_first_of(" \t");
    std::string name = code.substr(1, space == std::string::npos ? std::string::npos : space - 1);
    const std::string args = space == std::string::npos ? "" : code.substr(space);

    static const std::map<std::string, std::string> rename = {
        {"half", "halfword"}, {"short", "halfword"}, {"asciz", "string"}, {"space", "zero"}, {"quad", "dword"},
    };
    static const std::set<std::string> known = {
        "data", "text", "bss", "section", "dword", "word", "halfword", "byte", "float", "double", "string", "zero",
    };
    if (rename.count(name)) name = rename.at(name);
    if (!known.count(name)) return label;                       // e.g. ".globl main" -> ""
    return label + " ." + name + args;
}

// Kites does not accept labels that start with a dot (".L_loop:"). Rename every such
// label, where it is defined and where it is used: ".L_loop" -> "__dot_L_loop".
std::string renameDotLabels(std::string text) {
    static const std::regex def("(^|\\n)[ \\t]*(\\.[A-Za-z_][A-Za-z0-9_.$]*):");
    std::set<std::string> labels;
    for (std::sregex_iterator it(text.begin(), text.end(), def), end; it != end; ++it)
        labels.insert((*it)[2]);
    for (const std::string& label : labels) {
        std::string escaped;
        for (char ch : label) { if (ch == '.' || ch == '$') escaped += '\\'; escaped += ch; }
        std::string plain = "__dot_" + label.substr(1);
        for (char& ch : plain) if (ch == '.' || ch == '$') ch = '_';
        // whole word only: not preceded/followed by another label character
        const std::regex use("(^|[^A-Za-z0-9_.$])" + escaped + "(?![A-Za-z0-9_.$])");
        text = std::regex_replace(text, use, "$1" + plain);
    }
    return text;
}

// ---------------------------------------------------------------------------------------
// Extra rewriting for the 5-stage pipelined VMs (rv5-*). See the header for why.
// ---------------------------------------------------------------------------------------

const char* kEndLabel  = "__asmopt_end";    // last instruction of the run copy: the PC runs past it
const char* kExitLabel = "__asmopt_exit";   // an exit ecall jumps here

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Splits "a, b ,c" into {"a","b","c"} (empty pieces dropped).
std::vector<std::string> splitOperands(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == ',') { if (!trim(cur).empty()) out.push_back(trim(cur)); cur.clear(); }
        else cur += c;
    }
    if (!trim(cur).empty()) out.push_back(trim(cur));
    return out;
}

bool parseInt(const std::string& s, long long& value) {
    if (s.empty()) return false;
    try {
        size_t used = 0;
        // stoull handles 0x... and plain decimals; a leading '-' is applied by hand
        const bool neg = s[0] == '-';
        const std::string body = neg ? s.substr(1) : s;
        const unsigned long long u = std::stoull(body, &used, 0);
        if (used != body.size()) return false;
        value = neg ? -static_cast<long long>(u) : static_cast<long long>(u);
        return true;
    } catch (...) {
        return false;
    }
}

// Sign-extends the low 12 bits.
long long low12(long long v) { return ((v & 0xfff) ^ 0x800) - 0x800; }

// Our own expansion of "li rd, value" for RV64, one real instruction per entry.
// Kites expands li itself, but as back-to-back dependent instructions (lui -> addiw ->
// slli ...), which read a stale rd on a VM without hazard detection. Expanding it here
// lets the NOP padding go between the pieces.
void expandLi(const std::string& rd, long long v, std::vector<std::string>& out) {
    if (v >= -2048 && v <= 2047) {
        out.push_back("addi " + rd + ", zero, " + std::to_string(v));
        return;
    }
    if (v >= INT32_MIN && v <= INT32_MAX) {
        const long long lo = low12(v);
        const long long hi20 = ((static_cast<unsigned long long>(v) - static_cast<unsigned long long>(lo)) >> 12) & 0xfffff;
        // Kites' pipelined assembler rejects `addiw`. For the usual case `addi`
        // performs the same addition. One RV64 corner case needs special care:
        // `lui 0x80000` sign-extends to 0xffffffff80000000, whereas e.g.
        // li sp,0x7ffffff0 must produce a POSITIVE 0x000000007ffffff0.
        // Build such values from lui 0x7ffff and two positive addi operations.
        if (v >= 0 && hi20 == 0x80000) {
            out.push_back("lui " + rd + ", 524287");
            long long remaining = lo + 4096; // 2048..4095
            while (remaining > 0) {
                const long long chunk = remaining > 2047 ? 2047 : remaining;
                out.push_back("addi " + rd + ", " + rd + ", " + std::to_string(chunk));
                remaining -= chunk;
            }
            return;
        }
        out.push_back("lui " + rd + ", " + std::to_string(hi20));
        if (lo != 0) out.push_back("addi " + rd + ", " + rd + ", " + std::to_string(lo));
        return;
    }
    const long long lo = low12(v);
    const long long hi = static_cast<long long>(static_cast<unsigned long long>(v) - static_cast<unsigned long long>(lo)) >> 12;
    expandLi(rd, hi, out);
    out.push_back("slli " + rd + ", " + rd + ", 12");
    if (lo != 0) out.push_back("addi " + rd + ", " + rd + ", " + std::to_string(lo));
}

// Number of bytes a .string argument takes in Kites (escapes count as one byte, plus the NUL).
size_t stringBytes(const std::string& quoted) {
    size_t n = 0;
    for (size_t i = 1; i + 1 < quoted.size(); i++) {
        if (quoted[i] == '\\') i++;
        n++;
    }
    return n + 1;
}

enum class Section { Text, Data };

// Updates 'section' if the code is a section directive. Returns true if it was one.
bool sectionChange(const std::string& code, Section& section) {
    if (code.empty() || code[0] != '.') return false;
    std::istringstream in(code);
    std::string name, arg;
    in >> name >> arg;
    name = lower(name);
    if (name == ".text") { section = Section::Text; return true; }
    if (name == ".data" || name == ".bss" || name == ".rodata") { section = Section::Data; return true; }
    if (name == ".section") {
        section = lower(arg).rfind(".text", 0) == 0 ? Section::Text : Section::Data;
        return true;
    }
    return false;
}

// Splits leading "label:" parts off a (comment-free) line. Returns the rest.
std::string splitLabels(const std::string& code, std::vector<std::string>& labels) {
    std::string rest = trim(code);
    while (true) {
        const size_t colon = rest.find(':');
        if (colon == std::string::npos || rest.find('"') < colon) break;
        const std::string name = trim(rest.substr(0, colon));
        if (name.empty() || name.find_first_of(" \t,") != std::string::npos) break;
        labels.push_back(name);
        rest = trim(rest.substr(colon + 1));
    }
    return rest;
}

// Addresses of the .data labels, laid out exactly like Kites' parser does it
// (assembler/parser.cpp, parseDataDirective): a label is aligned to the directive that
// follows it, then every value is aligned to its own size.
std::map<std::string, unsigned long long> dataLabels(const std::vector<std::string>& lines) {
    static const std::map<std::string, unsigned> alignOf = {
        {"dword", 8}, {"double", 8}, {"word", 4}, {"float", 4}, {"halfword", 2},
        {"byte", 1}, {"string", 1}, {"zero", 1},
    };
    std::map<std::string, unsigned long long> result;
    std::vector<std::string> pending;   // labels waiting for their directive
    unsigned long long index = 0;
    Section section = Section::Text;
    auto align = [&](unsigned a) { if (index % a) index += a - index % a; };

    for (const std::string& line : lines) {
        const std::string code = trim(stripComment(line));
        if (sectionChange(code, section) || section != Section::Data) continue;

        std::vector<std::string> labels;
        const std::string rest = splitLabels(code, labels);
        pending.insert(pending.end(), labels.begin(), labels.end());
        if (rest.empty() || rest[0] != '.') continue;

        const size_t space = rest.find_first_of(" \t");
        const std::string name = rest.substr(1, space == std::string::npos ? std::string::npos : space - 1);
        const std::string args = space == std::string::npos ? "" : trim(rest.substr(space));
        auto it = alignOf.find(name);
        if (it == alignOf.end()) continue;

        align(it->second);
        for (const auto& l : pending) result[l] = index;
        pending.clear();

        if (name == "string") {
            static const std::regex str("\"(\\\\.|[^\"\\\\])*\"");
            for (std::sregex_iterator s(args.begin(), args.end(), str), end; s != end; ++s)
                index += stringBytes(s->str());
        } else if (name == "zero") {
            for (const std::string& a : splitOperands(args)) {
                long long n = 0;
                if (parseInt(a, n) && n > 0) index += static_cast<unsigned long long>(n);
            }
        } else {
            for (size_t k = 0; k < splitOperands(args).size(); k++) {
                align(it->second);
                index += it->second;
            }
        }
    }
    return result;
}

// Rewrites the program for a pipelined VM:
//   - li / la become our own instruction sequences (la -> absolute address of the data label)
//   - ecall becomes "if a7 == 10 jump to the exit, otherwise do nothing"
//   - on a VM without hazard detection, two NOPs follow every instruction
//   - a tail is added after the last instruction, so the PC runs off the end and Kites stops
std::vector<std::string> rewriteForPipeline(const std::vector<std::string>& lines, const std::string& vm) {
    const int pad = hazardPadding(vm);
    const auto data = dataLabels(lines);
    const unsigned long long dataStart = std::stoull(kDataStart, nullptr, 16);

    std::vector<std::string> out;
    int ecalls = 0;
    auto emit = [&](const std::string& instr) {
        out.push_back("    " + instr);
        for (int k = 0; k < pad; k++) out.push_back("    nop                       # hazard padding");
    };
    auto emitTail = [&] {
        out.push_back("    # ---- added by the equivalence checker: end of program ----");
        emit(std::string("j ") + kEndLabel);
        out.push_back(std::string(kExitLabel) + ":");
        emit("addi a7, a7, 10");
        out.push_back(std::string(kEndLabel) + ":");
        out.push_back("    nop");
    };

    Section section = Section::Text;
    for (size_t i = 0; i < lines.size(); i++) {
        const std::string& line = lines[i];
        const std::string code = trim(stripComment(line));
        if (sectionChange(code, section) || section != Section::Text) { out.push_back(line); continue; }

        std::vector<std::string> labels;
        const std::string rest = splitLabels(code, labels);
        if (rest.empty() || rest[0] == '.') { out.push_back(line); continue; }
        for (const auto& l : labels) out.push_back(l + ":");

        const size_t space = rest.find_first_of(" \t");
        const std::string op = lower(rest.substr(0, space));
        const std::vector<std::string> args =
            splitOperands(space == std::string::npos ? "" : rest.substr(space));

        long long value = 0;
        if (op == "li" && args.size() == 2 && parseInt(args[1], value)) {
            std::vector<std::string> seq;
            expandLi(args[0], value, seq);
            for (const auto& s : seq) emit(s);
        } else if (op == "la" && args.size() == 2 && data.count(args[1])) {
            std::vector<std::string> seq;
            expandLi(args[0], static_cast<long long>(dataStart + data.at(args[1])), seq);
            for (const auto& s : seq) emit(s);
        } else if (op == "ecall") {
            // Kites' rv5 VMs ignore ecall (or reset the whole machine on it), so exit by hand.
            const std::string skip = "__asmopt_ecall" + std::to_string(++ecalls);
            emit("addi a7, a7, -10");
            emit("bnez a7, " + skip);
            emit(std::string("j ") + kExitLabel);
            out.push_back(skip + ":");
            emit("addi a7, a7, 10");
        } else {
            emit(rest);
        }

    }
    // The source may end in a bare label (e.g. `done:`). Emit the tail AFTER
    // that label so branch targets land on a real instruction and the program
    // cannot jump past the generated termination sequence.
    if (section != Section::Text) out.push_back(".text");
    emitTail();
    return out;
}

}  // namespace

// Adds the start-up stub (see the header) after the first .text line and converts labels
// and directives for Kites. Without a `_start` / `main` label the program simply starts
// at its first instruction, so only the stack pointer is set.
std::string prepareForKites(const std::string& text, const std::string& vm) {
    const bool pipelined = isPipelined(vm);
    std::vector<std::string> lines;
    {
        std::istringstream in(renameDotLabels(text));
        std::string line;
        while (std::getline(in, line)) lines.push_back(toKitesDialect(line));
    }

    bool hasStart = false, hasMain = false;
    int firstText = -1;   // index of the first ".text" line
    for (size_t i = 0; i < lines.size(); i++) {
        const std::string code = trim(stripComment(lines[i]));
        if (code.rfind("_start:", 0) == 0) hasStart = true;
        if (code.rfind("main:", 0) == 0) hasMain = true;
        if (firstText < 0 && (code == ".text" || code.rfind(".text ", 0) == 0 || code.rfind(".section .text", 0) == 0))
            firstText = static_cast<int>(i);
    }
    // Kites starts with every register at 0, so give the program a stack first.
    std::vector<std::string> stub = {
        "__asmopt_entry:            # added by the equivalence checker",
        "    li   sp, 0x7ffffff0",
    };
    if (hasStart || hasMain) {   // call the entry and exit when it returns
        stub.push_back(std::string("    jal  ra, ") + (hasStart ? "_start" : "main"));
        if (pipelined) {
            stub.push_back(std::string("    j    ") + kEndLabel);   // rv5 VMs ignore ecall
        } else {
            stub.push_back("    li   a7, 10");
            stub.push_back("    ecall");
        }
    }

    std::vector<std::string> all;
    if (firstText < 0) {             // no .text line: the whole file is code
        all = stub;
        all.insert(all.end(), lines.begin(), lines.end());
    } else {
        for (size_t i = 0; i < lines.size(); i++) {
            all.push_back(lines[i]);
            if (static_cast<int>(i) == firstText) all.insert(all.end(), stub.begin(), stub.end());
        }
    }
    if (pipelined) all = rewriteForPipeline(all, vm);

    std::ostringstream out;
    for (const auto& l : all) out << l << '\n';
    return out.str();
}

namespace {

// Pulls every  "key" : "0x..."  pair out of a Kites JSON dump (flat, no nesting needed).
std::map<std::string, std::string> readHexPairs(const std::string& json) {
    std::map<std::string, std::string> result;
    static const std::regex pair("\"([A-Za-z0-9_]+)\"\\s*:\\s*\"(0x[0-9A-Fa-f]+)\"");
    for (std::sregex_iterator it(json.begin(), json.end(), pair), end; it != end; ++it)
        result[(*it)[1]] = (*it)[2];
    return result;
}

// Returns the path printed after "<label> ->" in the Kites output, or "".
std::string pathAfter(const std::string& stdoutText, const std::string& label) {
    std::istringstream in(stdoutText);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind(label, 0) != 0) continue;
        const size_t arrow = line.find("->");
        if (arrow != std::string::npos) return trim(line.substr(arrow + 2));
    }
    return "";
}

// Assembler errors from Kites' errors_dump.json ("line N: message"), one per line.
// The file is in <work>/vm_state on Linux/Windows and in Application Support on macOS.
std::string kitesErrors(const fs::path& work) {
    std::vector<fs::path> places = {work / "vm_state" / "errors_dump.json"};
    if (const char* home = std::getenv("HOME"))
        places.push_back(fs::path(home) / "Library/Application Support/Kites/vm_state/errors_dump.json");
    for (const auto& p : places) {
        const std::string json = readFile(p);
        if (json.empty()) continue;
        static const std::regex item("\"line\"\\s*:\\s*(\\d+)\\s*,\\s*\"message\"\\s*:\\s*\"([^\"]*)\"");
        std::set<std::string> seen;
        std::string out;
        for (std::sregex_iterator it(json.begin(), json.end(), item), end; it != end; ++it) {
            const std::string msg = "  line " + (*it)[1].str() + ": " + (*it)[2].str() + "\n";
            if (seen.insert(msg).second) out += msg;
        }
        return out;
    }
    return "";
}

// Kites diagnoses *our generated copy*, not the user's original .s file.
// Show the actual generated instructions to make any remaining parser errors actionable.
std::string generatedErrorLines(const std::string& diagnostic, const std::string& assembly) {
    static const std::regex lineNumber(R"(line\s+(\d+)\s*:)", std::regex::icase);
    std::set<size_t> numbers;
    for (std::sregex_iterator i(diagnostic.begin(), diagnostic.end(), lineNumber), end; i != end; ++i) {
        try { numbers.insert(static_cast<size_t>(std::stoull((*i)[1]))); } catch (...) {}
    }
    if (numbers.empty()) return "";
    std::vector<std::string> lines;
    std::istringstream in(assembly);
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    std::ostringstream out;
    out << "  Note: Kites line numbers refer to the generated verification copy, not the input .s file.\n";
    for (size_t n : numbers) {
        if (n >= 1 && n <= lines.size())
            out << "  Generated line " << n << ": " << lines[n - 1] << '\n';
    }
    return out.str();
}

struct Process {
    int  exitCode = -1;
    bool timedOut = false;
    std::string output;   // stdout + stderr
};

// Runs a program with arguments inside workDir and waits at most timeoutSeconds.
Process runProcess(const std::vector<std::string>& args, const fs::path& workDir, int timeoutSeconds) {
    Process p;
    const fs::path logPath = workDir / "kites_stdout.txt";
#ifndef _WIN32
    const pid_t pid = fork();
    if (pid == 0) {                          // child: go to workDir, send output to the log, exec
        if (chdir(workDir.c_str()) != 0) _exit(127);
        const int fd = open(logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); close(fd); }
        std::vector<char*> argv;
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execv(argv[0], argv.data());
        _exit(127);                          // exec failed
    }
    if (pid < 0) { p.output = "fork failed"; return p; }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSeconds);
    int status = 0;
    while (true) {
        const pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid) break;
        if (std::chrono::steady_clock::now() > deadline) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            p.timedOut = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if (!p.timedOut && WIFEXITED(status)) p.exitCode = WEXITSTATUS(status);
#else
    // Windows: no time-out, plain system() call.
    std::string cmd = "cd /d \"" + workDir.string() + "\" &&";
    for (const auto& a : args) cmd += " \"" + a + "\"";
    cmd += " > \"" + logPath.string() + "\" 2>&1";
    p.exitCode = std::system(cmd.c_str());
#endif
    p.output = readFile(logPath);
    return p;
}

// Lines the program itself printed (Kites marks them), in order.
std::string programOutput(const std::string& kitesStdout) {
    std::istringstream in(kitesStdout);
    std::string line, out;
    while (std::getline(in, line)) {
        if (line.find("[Syscall output:") != std::string::npos || line.rfind("Exited with exit code", 0) == 0)
            out += line + '\n';
    }
    return out;
}

const char* const kAbi[32] = {"zero","ra","sp","gp","tp","t0","t1","t2","s0","s1","a0","a1","a2","a3","a4","a5",
                              "a6","a7","s2","s3","s4","s5","s6","s7","s8","s9","s10","s11","t3","t4","t5","t6"};

// "x10" -> 10, anything else -> -1
int xIndex(const std::string& x) {
    if (x.size() < 2 || x.size() > 3 || x[0] != 'x') return -1;
    for (size_t i = 1; i < x.size(); i++)
        if (!std::isdigit(static_cast<unsigned char>(x[i]))) return -1;
    const int n = std::atoi(x.c_str() + 1);
    return n < 32 ? n : -1;
}

// x10 -> "x10 (a0)" for nicer messages.
std::string regName(const std::string& x) {
    const int n = xIndex(x);
    return n < 0 ? x : x + " (" + kAbi[n] + ")";
}

}  // namespace

std::string abiName(const std::string& xreg) {
    const int n = xIndex(xreg);
    return n < 0 ? xreg : kAbi[n];
}

bool parseRegisterList(const std::string& list, std::set<std::string>* out, std::string* error) {
    std::set<std::string> regs;
    std::string lower;
    for (char c : list) if (!std::isspace(static_cast<unsigned char>(c))) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lower.empty() || lower == "ret" || lower == "return") {
        regs = {"x10", "x11"};
    } else if (lower == "all") {
        for (int i = 1; i < 32; i++) regs.insert("x" + std::to_string(i));
    } else {
        std::stringstream ss(lower);
        std::string item;
        while (std::getline(ss, item, ',')) {
            if (item.empty()) continue;
            int n = xIndex(item);
            if (n < 0 && item == "fp") n = 8;
            for (int i = 0; n < 0 && i < 32; i++) if (item == kAbi[i]) n = i;
            if (n < 0) { if (error) *error = "unknown register '" + item + "'"; return false; }
            if (n == 0) continue;                                   // x0 is always 0
            regs.insert("x" + std::to_string(n));
        }
        if (regs.empty()) { if (error) *error = "no registers chosen"; return false; }
    }
    if (out) *out = regs;
    return true;
}

std::set<std::string> comparedRegisters(const Options& options) {
    if (!options.registers.empty()) return options.registers;
    return {"x10", "x11"};
}

std::string describeRegisters(const std::set<std::string>& regs) {
    if (regs.size() >= 31) return "all registers (x1-x31)";
    std::vector<int> nums;
    for (const auto& r : regs) if (xIndex(r) >= 0) nums.push_back(xIndex(r));
    std::sort(nums.begin(), nums.end());
    std::string out;
    for (int n : nums) out += (out.empty() ? "" : ", ") + std::string(kAbi[n]);
    return out.empty() ? "none" : out;
}

std::string describeRegistersBoth(const std::set<std::string>& regs) {
    if (regs.size() >= 31) return "all registers (x1-x31)";
    std::vector<int> nums;
    for (const auto& r : regs) if (xIndex(r) >= 0) nums.push_back(xIndex(r));
    std::sort(nums.begin(), nums.end());
    std::string out;
    for (int n : nums) out += (out.empty() ? "" : ", ") + std::string(kAbi[n]) + " (x" + std::to_string(n) + ")";
    return out.empty() ? "none" : out;
}

std::string findKites(const std::string& programDir) {
    if (const char* env = std::getenv("ASMOPT_KITES"))
        if (isExecutable(env)) return env;

    std::vector<fs::path> candidates;
    if (!programDir.empty()) {
        // the program's folder and up to 3 parents (a macOS .app keeps the binary in X.app/Contents/MacOS)
        fs::path dir = programDir;
        for (int up = 0; up < 4 && !dir.empty(); up++, dir = dir.parent_path())
            candidates.push_back(dir / "kites-cli");
    }
    candidates.push_back(fs::current_path() / "kites-cli");
    candidates.push_back(fs::current_path() / "dist" / "kites-cli");
    for (const auto& c : candidates)
        if (isExecutable(c)) return fs::absolute(c).string();

    if (const char* path = std::getenv("PATH")) {
        std::stringstream ss(path);
        std::string dir;
#ifdef _WIN32
        const char sep = ';';
#else
        const char sep = ':';
#endif
        while (std::getline(ss, dir, sep))
            if (!dir.empty() && isExecutable(fs::path(dir) / "kites-cli")) return (fs::path(dir) / "kites-cli").string();
    }
    return "";
}

RunResult runOnKites(const std::string& asmPath, const Options& options) {
    RunResult r;
    std::string kites = options.kitesPath.empty() ? findKites() : options.kitesPath;
    if (!kites.empty()) kites = fs::absolute(kites).string();   // Kites runs inside the work folder
    if (kites.empty()) { r.error = "kites-cli not found (set it in the GUI, pass --kites, or set ASMOPT_KITES)"; return r; }
    if (!isExecutable(kites)) { r.error = "kites-cli not found at " + kites; return r; }

    // Private work folder: the patched copy of the program and Kites' own files (Linux/Windows).
    std::error_code ec;
    const fs::path work = fs::temp_directory_path(ec) /
        ("asmopt_kites_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(work, ec);
    if (ec) { r.error = "cannot create temp folder: " + ec.message(); return r; }

    const fs::path program = work / "program.s";
    const std::string source = readFile(asmPath);
    if (source.empty()) { r.error = "cannot read " + asmPath; fs::remove_all(work, ec); return r; }
    const std::string assembly = prepareForKites(source, options.vm);
    {
        std::ofstream out(program, std::ios::binary);
        out << assembly;
        if (!out) { r.error = "cannot write generated Kites assembly at " + program.string();
                    fs::remove_all(work, ec); return r; }
    }

    const Process p = runProcess({kites, program.string(), "--vm", options.vm,
                                  "--mem-dump", kDataStart, std::to_string(options.dataRows)},
                                 work, options.timeoutSeconds);
    r.output = programOutput(p.output);

    if (p.timedOut) {
        r.error = "timed out after " + std::to_string(options.timeoutSeconds) + " s (infinite loop?)";
    } else if (p.exitCode == 1) {
        const std::string details = kitesErrors(work);
        r.error = "Kites could not assemble the generated verification file:\n" +
                  trim(p.output) + "\n" + details + generatedErrorLines(p.output + "\n" + details, assembly);
    } else if (p.exitCode == 2) {
        r.error = "runtime error in Kites:\n" + trim(p.output);
    } else if (p.exitCode != 0) {
        r.error = "kites-cli exited with code " + std::to_string(p.exitCode) + ":\n" + trim(p.output);
    } else {
        const std::string regPath = pathAfter(p.output, "Registers");
        const std::string memPath = pathAfter(p.output, "Memory");
        // Only the integer registers (x0..x31) are compared.
        for (const auto& kv : readHexPairs(readFile(regPath)))
            if (kv.first.size() > 1 && kv.first[0] == 'x' && std::isdigit(static_cast<unsigned char>(kv.first[1])))
                r.registers[kv.first] = kv.second;
        r.memory = readHexPairs(readFile(memPath));
        if (r.registers.empty()) r.error = "could not read the register dump from Kites";
        else r.ok = true;
    }
    // Opt-in debugging: ASMOPT_KEEP_KITES_TEMP=1 preserves the exact assembly
    // and the Kites dumps, while normal runs clean up their temporary files.
    const char* keep = std::getenv("ASMOPT_KEEP_KITES_TEMP");
    if (!r.ok && keep && std::string(keep) != "0")
        r.error += "\nGenerated Kites files kept in " + work.string();
    else
        fs::remove_all(work, ec);
    return r;
}

bool isPipelined(const std::string& vm) { return vm.rfind("rv5-", 0) == 0; }

int hazardPadding(const std::string& vm) {
    // rv5-nh-*: no hazard detection unit. Kites runs WB before ID in a cycle, so two
    // instructions between a write and a read are enough (Kites docs: "2 NOPs").
    return vm.rfind("rv5-nh-", 0) == 0 ? 2 : 0;
}

Report compare(const RunResult& original, const std::string& optimizedPath, const Options& options) {
    Report rep;
    rep.original = original;
    if (!original.ok) {
        rep.summary = "Could not check: the ORIGINAL program failed on Kites - " + original.error;
        return rep;
    }
    rep.optimized = runOnKites(optimizedPath, options);
    if (!rep.optimized.ok) {
        rep.summary = "Could not check: the OPTIMIZED program failed on Kites - " + rep.optimized.error;
        return rep;
    }
    rep.ran = true;
    {
        if (rep.original.output != rep.optimized.output)
            rep.differences.push_back("program output differs:\n  original : " + rep.original.output +
                                      "  optimized: " + rep.optimized.output);

        for (const auto& kv : rep.original.memory) {
            auto it = rep.optimized.memory.find(kv.first);
            const std::string other = it == rep.optimized.memory.end() ? "(missing)" : it->second;
            if (other != kv.second)
                rep.differences.push_back("memory " + kv.first + ": original " + kv.second + ", optimized " + other);
        }

        const std::set<std::string> chosen = comparedRegisters(options);
        rep.compared = chosen;
        for (const auto& kv : rep.original.registers) {
            if (kv.first == "x0") continue;
            auto it = rep.optimized.registers.find(kv.first);
            const std::string other = it == rep.optimized.registers.end() ? "(missing)" : it->second;
            if (other == kv.second) continue;
            const std::string msg = regName(kv.first) + ": original " + kv.second + ", optimized " + other;
            if (chosen.count(kv.first)) rep.differences.push_back("register " + msg);
            else rep.notes.push_back(msg + "  (not compared - allowed)");
        }
    }

    if (isPipelined(options.vm)) {
        rep.notes.push_back("on " + options.vm + " Kites does not run print syscalls: only data memory and the "
                            "chosen registers are compared, and an ecall with a7 = 10 ends the program");
        if (hazardPadding(options.vm) > 0)
            rep.notes.push_back(options.vm + " has no hazard detection: the checker put " +
                                std::to_string(hazardPadding(options.vm)) +
                                " NOPs after every instruction (in both programs) so results are not stale");
    }

    rep.equivalent = rep.differences.empty();
    rep.summary = rep.equivalent
        ? "EQUIVALENT: same output, same data memory and same " + describeRegisters(comparedRegisters(options)) +
              " on Kites (" + options.vm + ")"
        : "NOT equivalent: " + std::to_string(rep.differences.size()) + " difference(s) on Kites (" + options.vm + ")";
    return rep;
}

Report check(const std::string& originalPath, const std::string& optimizedPath, const Options& options) {
    return compare(runOnKites(originalPath, options), optimizedPath, options);
}

std::string Report::toText() const {
    std::ostringstream out;
    out << summary << '\n';
    if (ran) {
        auto get = [](const RunResult& r, const char* x) {
            auto it = r.registers.find(x);
            return it == r.registers.end() ? std::string("?") : it->second;
        };
        const std::set<std::string> regs = compared.empty() ? std::set<std::string>{"x10", "x11"} : compared;
        out << "  compared registers: " << describeRegistersBoth(regs) << '\n';
        if (regs.size() <= 8) {
            std::vector<std::string> ordered(regs.begin(), regs.end());
            std::sort(ordered.begin(), ordered.end(), [](const std::string& a, const std::string& b) {
                return xIndex(a) < xIndex(b);
            });
            for (const auto& x : ordered) {
                out << "  " << abiName(x) << " (" << x << ") original = " << get(original, x.c_str());
                if (optimized.ok) out << ", optimized = " << get(optimized, x.c_str());
                out << '\n';
            }
        }
        if (!original.output.empty()) out << "  program output:\n" << original.output;
    }
    for (const auto& d : differences) out << "  DIFF: " << d << '\n';
    for (const auto& n : notes)       out << "  note: " << n << '\n';
    return out.str();
}

}
