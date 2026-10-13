#ifndef PEEPHOLE_OPTIMIZATION_H
#define PEEPHOLE_OPTIMIZATION_H

#include "BasicBlock.h"

#include <cstddef>
#include <string>
#include <vector>

class Peephole_Optimization {
private:
    // Single-instruction rules ---------------------------------------------

    // Instruction is a no-op (nop, mv x,x, addi x,x,0, ... or writes only to zero).
    bool isNoOp(Instruction* instruction) const;

    // Recognizes copy-like instructions (mv, addi rd,rs,0, add rd,rs,zero,
    // ori rd,rs,0, slli rd,rs,0, ...) and returns their destination/source.
    bool getCopy(Instruction* instruction, std::string& dest, std::string& src) const;

    // Window rules (instructions[i] and instructions[j], i < j) --------------

    // Pure instruction whose result is overwritten before anyone reads it.
    bool isDeadDefinition(const std::vector<Instruction*>& ins, std::size_t i, std::size_t end) const;

    // mv a,b ... mv b,a   or   mv a,b ... mv a,b   with neither register touched in between.
    bool isRedundantCopyPair(const std::vector<Instruction*>& ins, std::size_t i, std::size_t j) const;

    // Same pure computation repeated with unchanged inputs.
    bool isDuplicateComputation(const std::vector<Instruction*>& ins, std::size_t i, std::size_t j) const;

    // sw r,off(b) ... lw r,off(b) with nothing disturbing r, b or memory in between.
    bool isRedundantReload(const std::vector<Instruction*>& ins, std::size_t i, std::size_t j) const;

    // sw a,off(b) ... sw c,off(b) with no load/barrier in between (first store is dead).
    bool isDeadStore(const std::vector<Instruction*>& ins, std::size_t i, std::size_t j) const;

    void printRemoval(Instruction* instruction, const std::string& reason) const;

    void optimizeBlock(BasicBlock* block, std::size_t windowSize) const;

public:
    void run(const std::vector<BasicBlock*>& blocks, std::size_t windowSize = 5) const;
};

#endif