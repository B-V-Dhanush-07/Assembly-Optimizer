#ifndef EQUIVALENCE_CHECKER_H
#define EQUIVALENCE_CHECKER_H

#include <map>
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
     - the return registers a0 and a1
   Other registers are only reported as notes: the optimizer is allowed to change
   registers that are dead at the end (for example dead code elimination).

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
   a difference between them. */
namespace EquivalenceChecker {

struct Options {
    std::string kitesPath;        // path to kites-cli; empty = findKites()
    std::string vm = "rvss";      // rvss | rv5-nh-nf | rv5-h-nf | rv5-nh-f | rv5-h-f
    int timeoutSeconds = 10;      // per run
    int dataRows = 128;           // 8-byte rows of .data to compare (128 rows = 1 KB)
};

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

    std::string toText() const;             // summary + differences + notes
};

// Looks for kites-cli: $ASMOPT_KITES, then next to this program, then ./kites-cli, then $PATH.
// Returns "" when not found.
std::string findKites(const std::string& programDir = "");

// Runs one file on Kites.
RunResult runOnKites(const std::string& asmPath, const Options& options);

// Runs both files and compares them.
Report check(const std::string& originalPath, const std::string& optimizedPath, const Options& options);

}

#endif
