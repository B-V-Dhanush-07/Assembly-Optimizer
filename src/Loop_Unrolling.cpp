#include "Loop_Unrolling.h"

#include "DominanceBuilder.h"
#include "Parser.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>

namespace {

    const long long VALUE_LIMIT = 1LL << 30;   // keep values small: RV32 and RV64 then agree
    const long long MAX_SIMULATED_ITERATIONS = 4096;

    bool isConditionalBranch(const std::string& m) {
        return m == "beq"  || m == "bne"  || m == "blt"  || m == "bge"  ||
               m == "bltu" || m == "bgeu" || m == "beqz" || m == "bnez" ||
               m == "blez" || m == "bgez" || m == "bltz" || m == "bgtz" ||
               m == "bgt"  || m == "ble"  || m == "bgtu" || m == "bleu";
    }

    // Branches that compare one register against zero.
    bool isZeroBranch(const std::string& m) {
        return m == "beqz" || m == "bnez" || m == "blez" || m == "bgez" ||
               m == "bltz" || m == "bgtz";
    }

    bool isUnsignedBranch(const std::string& m) {
        return m == "bltu" || m == "bgeu" || m == "bgtu" || m == "bleu";
    }

    bool evalBranch(const std::string& m, long long a, long long b) {
        const unsigned long long ua = static_cast<unsigned long long>(a);
        const unsigned long long ub = static_cast<unsigned long long>(b);

        if (m == "beq"  || m == "beqz") return a == b;
        if (m == "bne"  || m == "bnez") return a != b;
        if (m == "blt"  || m == "bltz") return a < b;
        if (m == "bge"  || m == "bgez") return a >= b;
        if (m == "bgt"  || m == "bgtz") return a > b;
        if (m == "ble"  || m == "blez") return a <= b;
        if (m == "bltu") return ua < ub;
        if (m == "bgeu") return ua >= ub;
        if (m == "bgtu") return ua > ub;
        if (m == "bleu") return ua <= ub;
        return false;
    }

    bool parseInteger(const std::string& text, long long& value) {
        if (text.empty()) {
            return false;
        }

        char* end = nullptr;
        const long long parsed = std::strtoll(text.c_str(), &end, 0);

        if (end == text.c_str() || *end != '\0') {
            return false;
        }

        value = parsed;
        return true;
    }

    bool isCallLike(Instruction* instruction) {
        const std::string& op = instruction->getMnemonic();
        return instruction->getIsCall() || op == "call" || op == "tail";
    }

} // namespace


Loop_Unrolling::Loop_Unrolling(ControlFlowGraph& cfg) : cfg(cfg), options(), unrolledLoops(0) {}

Loop_Unrolling::Loop_Unrolling(ControlFlowGraph& cfg, const Options& options) : cfg(cfg), options(options), unrolledLoops(0) {}


Instruction* Loop_Unrolling::cloneInstruction(Instruction* instruction) {
    Instruction* copy = Parser::makeInstruction(instruction->getRawLine(), instruction->getLineNumber());
    ownedInstructions.emplace_back(copy);
    return copy;
}


// Finds the constant a register holds when control enters the loop. Scans backwards from the end of the block that enters the loop and, while a block has a single predecessor,
// continues into that predecessor (every path to it must pass through it).
bool Loop_Unrolling::findConstantAtEntry(BasicBlock* entryBlock, BasicBlock* loopBlock,const std::string& reg, long long& value) const {
    if (reg == "zero") {
        value = 0;
        return true;
    }

    BasicBlock* current = entryBlock;

    for (int depth = 0; depth < 16 && current != nullptr && current != loopBlock; ++depth) {
        const std::vector<Instruction*>& instructions = current->getInstructions();

        for (std::size_t i = instructions.size(); i-- > 0;) {
            Instruction* instruction = instructions[i];

            if (isCallLike(instruction) || instruction->getMnemonic() == "ecall") {
                return false;      // may overwrite registers in ways we do not model
            }

            if (instruction->getNormalizedDestination() != reg) {
                continue;
            }

            const std::string& op = instruction->getMnemonic();
            const std::vector<std::string>& operands = instruction->getOperands();

            if (op == "li" && operands.size() >= 2) {
                return parseInteger(operands[1], value);
            }

            if (op == "addi" && operands.size() >= 3 && Instruction::normalizeRegister(operands[1]) == "zero") {
                return parseInteger(operands[2], value);
            }

            return false;          // written by something that is not a plain constant
        }

        const std::vector<BasicBlock*>& predecessors = current->getPredecessors();

        if (predecessors.size() != 1) {
            return false;
        }

        current = predecessors[0];
    }

    return false;
}


bool Loop_Unrolling::analyze(const NaturalLoop& loop, CountedLoop& counted) const {
    // ---- shape: one block, one back edge, a self loop ----
    if (loop.blocks.size() != 1 || loop.backEdges.size() != 1 || loop.backEdges[0].source != loop.header) {
        return false;
    }

    BasicBlock* block = loop.header;
    const std::vector<Instruction*>& instructions = block->getInstructions();

    if (instructions.size() < 2) {
        return false;
    }

    Instruction* branch = instructions.back();
    const std::string& branchOp = branch->getMnemonic();

    if (!isConditionalBranch(branchOp)) {
        return false;
    }

    bool targetsItself = false;
    for (Label* label : block->getLabels()) {
        if (label->getName() == branch->getJumpTarget()) {
            targetsItself = true;
        }
    }

    if (!targetsItself) {
        return false;
    }

    // ---- the body: no jumps, no calls ----
    std::vector<Instruction*> body(instructions.begin(), instructions.end() - 1);

    for (Instruction* instruction : body) {
        if (instruction->getIsJump() || isCallLike(instruction)) {
            return false;
        }
    }

    // ---- which register is the counter? ----
    const std::vector<std::string>& branchOperands = branch->getOperands();
    const std::size_t registerCount = isZeroBranch(branchOp) ? 1 : 2;

    if (branchOperands.size() < registerCount) {
        return false;
    }

    std::string compared[2];
    for (std::size_t i = 0; i < registerCount; ++i) {
        compared[i] = Instruction::normalizeRegister(branchOperands[i]);
    }

    auto definitionsInBody = [&](const std::string& reg, Instruction*& definition) {
        int count = 0;
        for (Instruction* instruction : body) {
            if (instruction->getNormalizedDestination() == reg) {
                ++count;
                definition = instruction;
            }
        }
        return count;
    };

    int counterIndex = -1;
    std::string counter;
    long long step = 0;

    for (std::size_t i = 0; i < registerCount; ++i) {
        if (compared[i] == "zero") {
            continue;
        }

        Instruction* definition = nullptr;
        const int count = definitionsInBody(compared[i], definition);

        if (count != 1) {
            continue;
        }

        // The single write must be "addi c, c, step".
        const std::vector<std::string>& ops = definition->getOperands();

        long long parsedStep = 0;

        if (definition->getMnemonic() == "addi" && ops.size() >= 3 && Instruction::normalizeRegister(ops[0]) == compared[i] && Instruction::normalizeRegister(ops[1]) == compared[i] && parseInteger(ops[2], parsedStep) && parsedStep != 0) {

            if (counterIndex != -1) {
                return false;      // both compared registers are counters: not handled
            }

            counterIndex = static_cast<int>(i);
            counter = compared[i];
            step = parsedStep;
        }
    }

    if (counterIndex == -1) {
        return false;
    }

    // ---- the other compared register must be constant ----
    long long otherValue = 0;
    const int otherIndex = (registerCount == 2) ? 1 - counterIndex : -1;

    if (otherIndex != -1) {
        const std::string& other = compared[otherIndex];

        if (other != "zero") {
            Instruction* ignored = nullptr;

            if (definitionsInBody(other, ignored) != 0) {
                return false;      // changes inside the loop
            }
        }
    }

    // ---- exactly one way into the loop, with known constants ----
    BasicBlock* entryBlock = nullptr;

    for (BasicBlock* predecessor : block->getPredecessors()) {
        if (predecessor == block) {
            continue;
        }

        if (entryBlock != nullptr) {
            return false;
        }

        entryBlock = predecessor;
    }

    if (entryBlock == nullptr) {
        return false;
    }

    long long start = 0;

    if (!findConstantAtEntry(entryBlock, block, counter, start)) {
        return false;
    }

    if (otherIndex != -1 && !findConstantAtEntry(entryBlock, block, compared[otherIndex], otherValue)) {
        return false;
    }

    if (std::llabs(start) > VALUE_LIMIT || std::llabs(otherValue) > VALUE_LIMIT || std::llabs(step) > VALUE_LIMIT) {
        return false;
    }

    if (isUnsignedBranch(branchOp) && (start < 0 || otherValue < 0)) {
        return false;
    }

    // ---- trip count: run the counter until the branch falls through ----
    long long value = start;
    long long trips = 0;
    bool finished = false;

    while (trips < MAX_SIMULATED_ITERATIONS) {
        ++trips;
        value += step;

        if (std::llabs(value) > VALUE_LIMIT) {
            return false;
        }

        long long a = 0;
        long long b = 0;

        if (registerCount == 1) {
            a = value;                      // compared with zero
        }
        else if (counterIndex == 0) {
            a = value;
            b = otherValue;
        }
        else {
            a = otherValue;
            b = value;
        }

        if (!evalBranch(branchOp, a, b)) {
            finished = true;
            break;
        }
    }

    if (!finished) {
        return false;                       // too long, or never ends
    }

    counted.block = block;
    counted.branch = branch;
    counted.body = body;
    counted.tripCount = trips;
    return true;
}


void Loop_Unrolling::unroll(const CountedLoop& counted,int factor,bool fullUnroll){
    BasicBlock* block = counted.block;

    // Save the complete block before transformation.
    std::vector<Instruction*> before = block->getInstructions();

    // Take the branch out.
    block->removeInstruction(counted.branch);

    const long long copies = fullUnroll ? counted.tripCount : factor;

    // Add copies of the loop body.
    for (long long k = 1; k < copies; ++k) {
        for (Instruction* instruction : counted.body) {
            block->addInstruction(cloneInstruction(instruction));
        }
    }

    // For partial unrolling, keep the original branch.
    if (!fullUnroll) {
        block->addInstruction(counted.branch);
    }

    // Print before and after.
    if (options.verbose) {
        std::string transformation;

        if (fullUnroll) {
            transformation = "Fully unrolled, back branch removed";
        }
        else {
            transformation = "Partially unrolled by factor " + std::to_string(factor) + ", back branch kept";
        }

        printInfo(block,before,transformation,counted.tripCount,fullUnroll ? 0 : factor);
    }
}

long long Loop_Unrolling::tripCount(const NaturalLoop& loop) const {
    CountedLoop counted;
    return analyze(loop, counted) ? counted.tripCount : 0;
}

int Loop_Unrolling::run() {
    unrolledLoops = 0;

    std::set<BasicBlock*> done;   // loop headers already handled (a partial unroll stays a loop)

    while (true) {
        cfg.rebuild();

        DominanceBuilder dominanceBuilder(cfg);
        dominanceBuilder.build();

        Natural_Loopdetection detector(cfg, dominanceBuilder.getDominances());
        detector.detect();

        bool changed = false;

        for (const NaturalLoop& loop : detector.getLoops()) {
            if (done.count(loop.header) != 0) {
                continue;
            }

            done.insert(loop.header);

            CountedLoop counted;

            if (!analyze(loop, counted)) {
                continue;
            }

            const long long bodySize = static_cast<long long>(counted.body.size());

            // 1. fully unroll short loops
            if (counted.tripCount <= options.maxFullTripCount && bodySize * counted.tripCount <= options.maxUnrolledInstructions) {
                unroll(counted, static_cast<int>(counted.tripCount), true);
                ++unrolledLoops;
                changed = true;
                break;
            }

            // 2. otherwise unroll by the largest factor that divides the trip count
            int chosen = 0;

            for (int factor = std::min<long long>(options.partialFactor, counted.tripCount); factor >= 2; --factor) {
                if (counted.tripCount % factor == 0 && counted.tripCount / factor >= 2 && bodySize * factor + 1 <= options.maxUnrolledInstructions) {
                    chosen = factor;
                    break;
                }
            }

            if (chosen >= 2) {
                unroll(counted, chosen, false);
                ++unrolledLoops;
                changed = true;
                break;
            }
        }

        // Instructions moved or removed: recompute before looking at the next loop.
        if (!changed) {
            break;
        }
    }

    cfg.rebuild();
    return unrolledLoops;
}

void Loop_Unrolling::printInfo(BasicBlock* block,const std::vector<Instruction*>& before,const std::string& transformation,long long tripCount,int factor) const{
    std::cout << "\n========================================\n";
    std::cout << "          Loop Unrolling\n";
    std::cout << "========================================\n";

    std::cout << "Block B" << block->getId();

    if (!block->getLabels().empty()) {
        std::cout << " (" << block->getLabels().front()->getName() << ")";
    }

    std::cout << "\n";
    std::cout << "Trip count     : " << tripCount << '\n';

    if (factor > 0) {
        std::cout << "Unroll factor  : " << factor << '\n';
    }

    std::cout << "Transformation : " << transformation << "\n";

    std::cout << "\n----- BEFORE -----\n";

    for (Instruction* instruction : before) {
        std::cout << "  "
                  << instruction->getRawLine()
                  << '\n';
    }

    std::cout << "\n----- AFTER -----\n";

    for (Instruction* instruction : block->getInstructions()) {
        std::cout << "  "
                  << instruction->getRawLine()
                  << '\n';
    }

    std::cout << "----------------------------------------\n";
}