#ifndef CYCLE_ESTIMATOR_H
#define CYCLE_ESTIMATOR_H

#include <string>
#include <vector>

/* Static cycle / run-time estimate of a RISC-V program on one target processor (Processor.h).
   Nothing is executed; the program is parsed and its CFG is timed:

     total cycles = executed instructions          (every block x how often it runs)
                  + stall cycles                   (operand waits, same pipeline model and
                                                    latencies as the scheduler)
                  + branch / jump penalty          (2-cycle flush per taken branch or jump)
                  + pipeline fill                  (4 cycles to fill a 5-stage pipeline)

     CPI  = total cycles / executed instructions
     time = total cycles / clock frequency

   How often a block runs:
     - a loop is a branch/jump back to an earlier block of the same code; every loop it sits
       in multiplies its count by the loop's trip count: exact when Loop_Unrolling can work it
       out (a counted loop such as "li t0, 8 ... addi t0, t0, -1; bnez t0, loop"), otherwise
       Options::loopIterations (default 10), so a block in two such nested loops runs 100 times;
     - a function runs as often as all its call sites together;
     - a block that nothing reaches never runs (count 0).
   A loop's back branch is taken on every iteration but the last; any other conditional
   branch is counted as taken half the time (its direction is unknown without running it).

   Stalls are counted inside a block; a value produced at the end of one block and used at
   the top of the next is not charged. */
namespace CycleEstimator {

struct Options {
    std::string processor = "fwd";       // Processor.h: "fwd" (with forwarding) or "nofwd"
    int    loopIterations = 10;          // assumed trips of every loop
    double clockMHz       = 100.0;       // for the time estimate
};

struct Block {
    int         id = 0;
    std::string name;               // first label, or "block N"
    int         instructions = 0;   // in the block (NOPs included)
    int         stalls = 0;         // per execution
    double      runs = 0;           // estimated executions
    int         loopDepth = 0;
    double      cycles = 0;         // runs x (instructions + stalls), penalties not included
};

struct Estimate {
    bool        ok = false;
    std::string error;
    std::string processor;          // readable name of the processor used
    int         loopIterations = 10;
    double      clockMHz = 100.0;

    int    staticInstructions = 0;  // instructions in the file
    int    nops = 0;                // of which NOPs
    int    loops = 0;               // loops found
    int    knownTripCounts = 0;     // loops whose trip count was worked out exactly
    double executed = 0;            // executed instructions
    double stallCycles = 0;         // operand waits
    double branchPenalty = 0;       // flush cycles
    int    fill = 0;                // pipeline fill
    double cycles = 0;              // total
    double cpi = 0;
    double microseconds = 0;
    std::vector<Block> blocks;      // in program order
};

Estimate estimate(const std::string& asmPath, const Options& options);

// Compact before / after table with an explanation of the model (CLI --cycles).
std::string compareText(const Estimate& before, const Estimate& after);

// Helpers for the GUI and the text: "1,234", "4.06 us", "1.61x".
std::string formatCount(double value);
std::string formatTime(double microseconds);
double      speedup(const Estimate& before, const Estimate& after);   // before.cycles / after.cycles

}

#endif
