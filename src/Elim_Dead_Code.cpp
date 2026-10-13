#include "Elim_Dead_Code.h"

#include <algorithm>
#include <iostream>
#include <string>
#include <unordered_set>
#include <vector>

using namespace std;

DeadCodeElimination::DeadCodeElimination(ControlFlowGraph& cfg,LivenessAnalysis& liveness)
    : cfg(cfg), liveness(liveness) {
}

// Conservatively allow removal only for ordinary register computations.
// Stores, calls, branches, jumps, returns, loads, and unknown instructions
// are kept unless you add more precise instruction classification.

bool DeadCodeElimination::isSideEffectFree(Instruction* instruction) const {
    if (instruction == nullptr) {
        return false;
    }

    // Preserve all control-flow instructions.
    if (instruction->getIsJump() || instruction->getIsCall() || instruction->getIsReturn()) {
        return false;
    }

    // Use the mnemonic already parsed by Instruction.
    string mnemonic = instruction->getMnemonic();

    transform(mnemonic.begin(),mnemonic.end(),mnemonic.begin(),[](unsigned char c) {return static_cast<char>(tolower(c));});

    // Preserve instructions that write to memory.
    if (mnemonic == "sb" || mnemonic == "sh" ||
        mnemonic == "sw" || mnemonic == "sd" ||
        mnemonic == "fsw" || mnemonic == "fsd" ||
        mnemonic.rfind("amo", 0) == 0 ||
        mnemonic == "sc.w" || mnemonic == "sc.d") {
        return false;
    }

    // Preserve loads conservatively because they can fault
    // or access memory-mapped I/O.
    if (mnemonic == "lb" || mnemonic == "lh" ||
        mnemonic == "lw" || mnemonic == "ld" ||
        mnemonic == "lbu" || mnemonic == "lhu" ||
        mnemonic == "lwu" || mnemonic == "flw" ||
        mnemonic == "fld" ||
        mnemonic.rfind("c.l", 0) == 0) {
        return false;
    }

    // Preserve other instructions with side effects.
    if (mnemonic == "ecall" || mnemonic == "ebreak" ||
        mnemonic == "fence" || mnemonic == "fence.i" ||
        mnemonic == "mret" || mnemonic == "sret" ||
        mnemonic == "wfi") {
        return false;
    }

    // Only instructions that define a destination register
    // can be candidates for this DCE implementation.
    if (instruction->getDestination().empty()) {
        return false;
    }

    return true;
}

void DeadCodeElimination::printLineCodeInfo(Instruction* instruction) const {
    if (instruction == nullptr) {
        return;
    }

    instruction->printLineInfo();
}

bool DeadCodeElimination::eliminateDeadCode(BasicBlock* block) {
    if (block == nullptr) {
        return false;
    }

    // The current live set starts with the block's OUT set.
    unordered_set<string> live(liveness.getOUT(block).begin(),liveness.getOUT(block).end());

    // Copy the instruction list so we can safely remove instructions
    // from the block while iterating backward.
    vector<Instruction*> instructions = block->getInstructions();
    bool changed = false;

    for (auto it = instructions.rbegin(); it != instructions.rend(); ++it) {
        Instruction* instruction = *it;

        if (instruction == nullptr) {
            continue;
        }

        const string destination = instruction->getNormalizedDestination();
        // Must be the same source list the liveness analysis used.
        const vector<string> sources = liveness.effectiveSources(block, instruction);   // changed

        if (!destination.empty() && live.find(destination) == live.end() && isSideEffectFree(instruction)) {
            cout << "[DCE] Removing dead instruction : ";
            printLineCodeInfo(instruction);

            // Requires BasicBlock::removeInstruction(Instruction*).
            block->removeInstruction(instruction);
            changed = true;

            // Do not add sources of a deleted instruction to live.
            continue;
        }

        // The instruction is kept. Its destination kills the previous
        // value, and its sources become live before this instruction.
        if (!destination.empty()) {
            live.erase(destination);
        }

        for (const string& source : sources) {
            if (!source.empty()) {
                live.insert(source);
            }
        }
    }

    return changed;
}

void DeadCodeElimination::run() {
    bool changed;

    do {
        changed = false;

        // Recompute liveness before each pass so OUT sets match the
        // current instruction lists.
        liveness.run();

        for (BasicBlock* block : cfg.getBlocks()) {
            if (eliminateDeadCode(block)) {
                changed = true;
            }
        }
    } while (changed);

    // Leave liveness information up to date after the final changes.
    liveness.run();

}