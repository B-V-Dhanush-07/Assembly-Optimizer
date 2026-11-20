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
        (Hennessy & Patterson). Two models are available, chosen with Options::forwarding:
          - WITH forwarding:    an ALU result is usable by the next instruction, a load has a
                                one-cycle load-use stall, mul/div are multi-cycle;
          - WITHOUT forwarding: a consumer has to wait until the producer has written the
                                register file back (see Latencies::withoutForwarding);
        Floating-point instructions are not modelled: they are scheduled like plain ALU
        instructions (flw/fld/fsw/fsd are still treated as memory operations);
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
    // Result latency in cycles = how many cycles after the producer issues the consumer
    // may issue (1 = the very next instruction).
    struct Latencies {
        // ---- default values: pipeline WITH forwarding (bypassing)
        int alu   = 1;    // ALU result is usable by the next instruction
        int load  = 2;    // load-use: one stall cycle when the very next instruction uses it
        int store = 1;
        int mul   = 3;
        int div   = 20;

        // Pipeline WITHOUT forwarding (IF ID EX MEM WB). A consumer cannot read the value
        // before the producer's WB stage has written it into the register file.
        //   regFileDelay = 2: register file writes in the first half of the cycle and reads
        //                     in the second half, so the consumer's ID may share the producer's
        //                     WB cycle -> 2 stall cycles between dependent ALU instructions.
        //   regFileDelay = 3: no such split-cycle register file -> 3 stall cycles.
        // Every register-producing instruction pays the same extra delay, so a load is no
        // slower than an ALU instruction any more (both write back in WB). Stores write no
        // register and keep their latency.
        static Latencies withoutForwarding(int regFileDelay = 2) {
            Latencies l;                       // start from the forwarding values
            l.alu   = 1 + regFileDelay;        // 3
            l.load  = 1 + regFileDelay;        // 3
            l.mul   = l.mul + regFileDelay;    // 5
            l.div   = l.div + regFileDelay;    // 22
            return l;
        }
    };

    struct Options {
        bool forwarding = true;                                   // true: bypassing exists, false: no forwarding
        Latencies latencies;                                      // used when forwarding == true
        Latencies noForwardingLatencies = Latencies::withoutForwarding();   // used when forwarding == false
        bool crossBranch = false;       // the EBB extension
        bool verbose = true;            // print what was changed
        std::string label;              // pipeline name for the log ("forwarding"), "" = none
        int  maxBlockSize = 2000;       // larger regions are left alone (the DAG is O(n^2))

        // The latency table that matches the selected pipeline model.
        const Latencies& activeLatencies() const {
            return forwarding ? latencies : noForwardingLatencies;
        }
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

    // Timing of one straight-line sequence in the same in-order pipeline model the pass uses
    // (no reordering): cycles from the first issue to the last, and how many cycles each
    // instruction waits for its operands. Used by the cycle estimator (CycleEstimator.h).
    struct SequenceTiming {
        int cycles = 0;                  // = instructions + stalls
        int stalls = 0;
        std::vector<int> stallBefore;    // per instruction
    };
    static SequenceTiming timeSequence(const std::vector<Instruction*>& instructions, const Latencies& latencies);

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
