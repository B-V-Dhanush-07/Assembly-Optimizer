#ifndef LOOP_UNROLLING_H
#define LOOP_UNROLLING_H

#include "BasicBlock.h"
#include "ControlFlowGraph.h"
#include "Natural_Loopdetection.h"
#include "AssemblyLines/Instruction.h"

#include <memory>
#include <set>
#include <string>
#include <vector>

class Loop_Unrolling {
public:
    struct Options {
        int maxFullTripCount = 16;          // fully unroll loops that run at most this many times
        int maxUnrolledInstructions = 64;   // size limit for the straight-line / unrolled body
        int partialFactor = 4;              // largest factor tried for partial unrolling
        bool verbose = true;
    };

private:
    struct CountedLoop {
        BasicBlock* block = nullptr;
        Instruction* branch = nullptr;
        std::vector<Instruction*> body;     // everything except the branch
        long long tripCount = 0;
    };

    ControlFlowGraph& cfg;
    Options options;
    int unrolledLoops;

    std::vector<std::unique_ptr<Instruction>> ownedInstructions;

    bool analyze(const NaturalLoop& loop, CountedLoop& counted) const;

    bool findConstantAtEntry(BasicBlock* entryBlock, BasicBlock* loopBlock,const std::string& reg, long long& value) const;

    Instruction* cloneInstruction(Instruction* instruction);

    void unroll(const CountedLoop& counted, int factor, bool fullUnroll);

public:
    explicit Loop_Unrolling(ControlFlowGraph& cfg);
    Loop_Unrolling(ControlFlowGraph& cfg, const Options& options);

    // Returns how many loops were unrolled.
    int run();

    // How many times a loop runs, when it is a counted single-block loop this pass can analyse
    // (the same check run() uses); 0 = unknown. Changes nothing. Used by the cycle estimator.
    long long tripCount(const NaturalLoop& loop) const;

    void printInfo(BasicBlock* block,const std::vector<Instruction*>& before,const std::string& transformation,long long tripCount,int factor) const;
            
};

#endif
