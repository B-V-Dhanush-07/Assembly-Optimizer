#ifndef EQUIVALENCE_CHECKER_H
#define EQUIVALENCE_CHECKER_H

#include <map>
#include <set>
#include <string>
#include <vector>

/* Checks that the optimized program still does the same thing as the original one.

   It does not simulate anything itself: it runs both files through the Kites
   command-line simulator (kites-cli) and compares what Kites reports.

     kites-cli <file.s> --vm <vm> --mem-dump 0x10000000 <rows>

   Kites writes registers_dump.json and memory_dump.json into its vm_state folder;
   we read those back after each run.

   What has to match (otherwise the result is "NOT equivalent"):
     - both programs assemble and finish without a runtime error or a time-out
     - the program output (ecall print / exit lines that Kites prints)
     - the data section (memory starting at 0x10000000, where Kites puts .data)
     - the chosen registers (Options::registers; default: the return registers a0 and a1)
   Registers that are not chosen are only reported as notes: the optimizer is allowed to
   change registers that are dead at the end (for example dead code elimination).
   Choose "all" (x1..x31) for a strict check, or any list such as "a0,a1,s0,s1".

   Kites starts at the first instruction with every register 0 and stops when the PC runs
   past the last one. A program whose entry is `main` (or `_start`) ending in `ret` would
   jump to address 0 and loop forever, and `addi sp, sp, -16` would leave memory. So the
   run copy gets a tiny start-up stub after the first .text line:
       li   sp, 0x7ffffff0   # a stack
       jal  ra, <entry>      # only if there is a main/_start label
       li   a7, 10           # exit
       ecall
   The run copy also renames ".L" labels and drops directives Kites does not know
   (.globl, .align, ...). Both files get exactly the same changes, so this cannot hide
   a difference between them.

   The 5-stage pipelined VMs (rv5-*) need more work, because of how the current Kites
   handles them (src/processor/rv5s in the Kites sources):
     - rv5-h-nf, rv5-nh-f, rv5-h-f never call their syscall handler: ecall does nothing,
       so "li a7, 10; ecall" did not stop the program, it ran back into main and looped
       until the time-out.
     - rv5-nh-nf stops on ecall through RequestStop(), which also calls Reset(): every
       register and the memory are cleared before the dump is written.
     - rv5-nh-* have no hazard detection: an instruction that reads a register written by
       one of the two instructions before it gets the old value. This also hits Kites' own
       li / la expansions (lui -> addiw, auipc -> addi).
     - none of them print anything for the print syscalls.
   So for rv5-* the run copy is also rewritten:
     - the program ends by running off the end of .text (Kites stops once the PC is past
       the last instruction and the pipeline is empty); the stub jumps there after main.
     - every ecall becomes "if a7 == 10 jump to the end, else nothing" (a7 is restored).
     - li and la are expanded by us (la -> absolute address of the .data label, using the
       same layout rules as Kites' assembler).
     - on rv5-nh-* two NOPs follow every instruction.
   Program output is therefore not compared on rv5-*, only data memory and a0/a1. */
namespace EquivalenceChecker {

struct Options {
    std::string kitesPath;        // path to kites-cli; empty = findKites()
    std::string vm = "rvss";      // rvss | rv5-nh-nf | rv5-h-nf | rv5-nh-f | rv5-h-f
    int timeoutSeconds = 10;      // per run
    int dataRows = 128;           // 8-byte rows of .data to compare (128 rows = 1 KB)
    // Registers that must match, as "x<N>" names. Empty = a0 and a1 (x10, x11).
    std::set<std::string> registers;
};

// Parses a register choice: "ret" / "return" (a0,a1), "all" (x1..x31), or a comma list of
// ABI or x-names ("a0,s1,x5", "fp" = s0). Returns false and fills 'error' for an unknown name.
bool parseRegisterList(const std::string& list, std::set<std::string>* out, std::string* error = nullptr);

// The registers that are compared for these options (fills in the a0/a1 default).
std::set<std::string> comparedRegisters(const Options& options);

// Short human description: "a0, a1", "all registers (x1-x31)", "a0, s0, t1".
std::string describeRegisters(const std::set<std::string>& regs);

// Same, but each register in both forms: "a0 (x10), a1 (x11)".
std::string describeRegistersBoth(const std::set<std::string>& regs);

// ABI name of x<N> ("x10" -> "a0"); returns the input when it is not an x-register.
std::string abiName(const std::string& xreg);

// What one Kites run produced.
struct RunResult {
    bool ok = false;
    std::string error;                              // why it failed (assemble error, timeout, ...)
    std::string output;                             // lines printed by the program
    std::map<std::string, std::string> registers;   // "x10" -> "0x..."
    std::map<std::string, std::string> memory;      // "0x0000000010000000" -> "0x..."
};

struct Report {
    bool ran = false;          // false: Kites missing or the original program itself failed
    bool equivalent = false;
    std::string summary;       // one line for the GUI / CLI
    std::vector<std::string> differences;   // why it is not equivalent
    std::vector<std::string> notes;         // harmless differences (dead registers)
    RunResult original;
    RunResult optimized;
    std::set<std::string> compared;         // registers that had to match ("x10", ...)

    std::string toText() const;             // summary + differences + notes
};

// Looks for kites-cli: $ASMOPT_KITES, then next to this program, then ./kites-cli, then $PATH.
// Returns "" when not found.
std::string findKites(const std::string& programDir = "");

// True for the 5-stage pipelined VMs (rv5-*).
bool isPipelined(const std::string& vm);

// NOPs the checker puts after every instruction on this VM (2 on rv5-nh-*, else 0).
int hazardPadding(const std::string& vm);

// The copy of the program that is actually given to Kites (see above). Exposed for tests.
std::string prepareForKites(const std::string& text, const std::string& vm = "rvss");

// Runs one file on Kites.
RunResult runOnKites(const std::string& asmPath, const Options& options);

// Compares an already finished run of the original with a run of optimizedPath.
// Lets the original be run once and compared against many versions (one per pass).
Report compare(const RunResult& original, const std::string& optimizedPath, const Options& options);

// Runs both files and compares them.
Report check(const std::string& originalPath, const std::string& optimizedPath, const Options& options);

}

#endif
