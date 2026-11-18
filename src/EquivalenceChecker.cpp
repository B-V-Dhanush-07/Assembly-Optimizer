#include "EquivalenceChecker.h"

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

// Adds the start-up stub (see the header) after the first .text line and converts labels
// and directives for Kites. Without a `_start` / `main` label the program simply starts
// at its first instruction, so no stub is added.
std::string prepareForKites(const std::string& text) {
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
        stub.push_back("    li   a7, 10");
        stub.push_back("    ecall");
    }

    std::ostringstream out;
    if (firstText < 0) {             // no .text line: the whole file is code
        for (const auto& s : stub) out << s << '\n';
        for (const auto& l : lines) out << l << '\n';
    } else {
        for (size_t i = 0; i < lines.size(); i++) {
            out << lines[i] << '\n';
            if (static_cast<int>(i) == firstText)
                for (const auto& s : stub) out << s << '\n';
        }
    }
    return out.str();
}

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

// x10 -> "x10 (a0)" for nicer messages.
std::string regName(const std::string& x) {
    static const char* abi[32] = {"zero","ra","sp","gp","tp","t0","t1","t2","s0","s1","a0","a1","a2","a3","a4","a5",
                                  "a6","a7","s2","s3","s4","s5","s6","s7","s8","s9","s10","s11","t3","t4","t5","t6"};
    if (x.size() > 1 && x[0] == 'x') {
        const int n = std::atoi(x.c_str() + 1);
        if (n >= 0 && n < 32) return x + " (" + abi[n] + ")";
    }
    return x;
}

}  // namespace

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
    {
        const std::string text = readFile(asmPath);
        if (text.empty()) { r.error = "cannot read " + asmPath; fs::remove_all(work, ec); return r; }
        std::ofstream(program) << prepareForKites(text);
    }

    const Process p = runProcess({kites, program.string(), "--vm", options.vm,
                                  "--mem-dump", kDataStart, std::to_string(options.dataRows)},
                                 work, options.timeoutSeconds);
    r.output = programOutput(p.output);

    if (p.timedOut) {
        r.error = "timed out after " + std::to_string(options.timeoutSeconds) + " s (infinite loop?)";
    } else if (p.exitCode == 1) {
        r.error = "Kites could not assemble the file:\n" + trim(p.output) + "\n" + kitesErrors(work);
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
    fs::remove_all(work, ec);
    return r;
}

Report check(const std::string& originalPath, const std::string& optimizedPath, const Options& options) {
    Report rep;
    rep.original = runOnKites(originalPath, options);
    if (!rep.original.ok) {
        rep.summary = "Could not check: the ORIGINAL program failed on Kites - " + rep.original.error;
        return rep;
    }
    rep.ran = true;
    rep.optimized = runOnKites(optimizedPath, options);
    if (!rep.optimized.ok) {
        rep.differences.push_back("optimized program failed on Kites: " + rep.optimized.error);
    } else {
        if (rep.original.output != rep.optimized.output)
            rep.differences.push_back("program output differs:\n  original : " + rep.original.output +
                                      "  optimized: " + rep.optimized.output);

        for (const auto& kv : rep.original.memory) {
            auto it = rep.optimized.memory.find(kv.first);
            const std::string other = it == rep.optimized.memory.end() ? "(missing)" : it->second;
            if (other != kv.second)
                rep.differences.push_back("memory " + kv.first + ": original " + kv.second + ", optimized " + other);
        }

        for (const auto& kv : rep.original.registers) {
            if (kv.first == "x0") continue;
            auto it = rep.optimized.registers.find(kv.first);
            const std::string other = it == rep.optimized.registers.end() ? "(missing)" : it->second;
            if (other == kv.second) continue;
            const std::string msg = regName(kv.first) + ": original " + kv.second + ", optimized " + other;
            if (kv.first == "x10" || kv.first == "x11") rep.differences.push_back("return register " + msg);
            else rep.notes.push_back(msg + "  (dead at exit - allowed)");
        }
    }

    rep.equivalent = rep.differences.empty();
    rep.summary = rep.equivalent
        ? "EQUIVALENT: same output, same data memory and same a0/a1 on Kites (" + options.vm + ")"
        : "NOT equivalent: " + std::to_string(rep.differences.size()) + " difference(s) on Kites (" + options.vm + ")";
    return rep;
}

std::string Report::toText() const {
    std::ostringstream out;
    out << summary << '\n';
    if (ran) {
        auto get = [](const RunResult& r, const char* x) {
            auto it = r.registers.find(x);
            return it == r.registers.end() ? std::string("?") : it->second;
        };
        out << "  a0 original = " << get(original, "x10");
        if (optimized.ok) out << ", optimized = " << get(optimized, "x10");
        out << '\n';
        if (!original.output.empty()) out << "  program output:\n" << original.output;
    }
    for (const auto& d : differences) out << "  DIFF: " << d << '\n';
    for (const auto& n : notes)       out << "  note: " << n << '\n';
    return out.str();
}

}
