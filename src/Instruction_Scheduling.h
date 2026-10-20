#ifndef INSTRUCTION_SCHEDULING_H
#define INSTRUCTION_SCHEDULING_H

#include "ControlFlowGraph.h"
#include "LivenessAnalysis.h"
#include "Parser.h"

#include <string>
#include <vector>

/* instruction scheduling (Muchnick 17.1).

   Inside every basic block the pass
     1. builds a dependence DAG: true (RAW), anti (WAR) and output (WAW) dependences on
        registers, plus ordering edges between memory operations that may alias;
     2. weights every edge with a latency taken from a simple in-order pipeline model
        (Hennessy & Patterson: a load-use stall, multi-cycle mul/div/FP units);
     3. runs greedy list scheduling, choosing among the ready instructions the one with
        the longest latency-weighted path to the end of the block (critical path);
     4. keeps the new order only if the modelled cycle count really drops.

   The terminator (branch / jump / ret / ecall) stays last. Calls, atomics, fences, CSR
   access and anything the parser does not know are scheduling barriers. A directive in
   the middle of a block (".option norvc", ...) also splits the block into regions that
   are scheduled separately.

   Optional EBB extension (Options::crossBranch): an instruction at the top of a
   single-predecessor successor of a conditional branch may be hoisted above that branch,
   into the branch's block, when it cannot fault, has no side effect (no load, store,
   call, FP flag update, ...), is independent of the instructions that stay behind and
   its result is dead on the other path (liveness, Step 8). It is only hoisted when it
   fits into an otherwise idle pipeline slot, so the other path never gets slower. */
class Instruction_Scheduling {
public:
    // Result latency in cycles (an ALU result is usable by the next instruction: 1).
    struct Latencies {
        int alu      = 1;
        int load     = 2;    // load-use: one stall cycle when the very next instruction uses it
        int store    = 1;
        int mul      = 3;
        int div      = 20;
        int fpLoad   = 2;
        int fpAdd    = 4;    // fadd / fsub
        int fpMul    = 4;
        int fpFma    = 5;
        int fpDiv    = 16;
        int fpSqrt   = 20;
        int fpConvert = 3;
        int fpMisc   = 2;    // fmv, fsgnj, fmin/fmax, compares, fclass
    };

    struct Options {
        Latencies latencies;
        bool crossBranch = false;       // the EBB extension
        bool verbose = true;            // print what was changed
        int  maxBlockSize = 2000;       // larger regions are left alone (the DAG is O(n^2))
    };

private:
    ControlFlowGraph& cfg;
    const Parser& parser;
    Options options;

    int reorderedBlocks;
    int hoistedAcrossBranch;
    int cyclesSaved;

    std::vector<int> directiveLines;     // source lines of directives, sorted

public:
    Instruction_Scheduling(ControlFlowGraph& cfg, const Parser& parser);
    Instruction_Scheduling(ControlFlowGraph& cfg, const Parser& parser, const Options& options);

    void run();

    int getReorderedBlocks() const;      // blocks whose order changed
    int getHoistedCount() const;         // instructions moved above a branch
    int getCyclesSaved() const;          // modelled cycles saved, summed over blocks

private:
    bool separatedByDirective(const Instruction* a, const Instruction* b) const;
    void scheduleBlock(BasicBlock* block);
    void hoistAcrossBranches();
    bool hoistFromChild(BasicBlock* parent, BasicBlock* child, BasicBlock* other, LivenessAnalysis& liveness);
};

#endif
