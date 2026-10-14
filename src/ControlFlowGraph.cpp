#include "ControlFlowGraph.h"
#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"
#include <algorithm>
#include <map>
#include <cstdlib>
#include <set>

ControlFlowGraph::ControlFlowGraph(const std::vector<BasicBlock*>& blocks) {
    this->blocks = blocks;
    this->entry = nullptr;
    chooseEntry();
}

void ControlFlowGraph::chooseEntry() {
    entry = nullptr;

    if (blocks.empty()) {
        return;
    }

    entry = findBlockByLabel("_start");

    if (entry == nullptr) {
        entry = findBlockByLabel("main");
    }

    if (entry == nullptr) {
        entry = blocks[0];
    }
}

BasicBlock* ControlFlowGraph::getEntry() const {
    return entry;
}

BasicBlock* ControlFlowGraph::findBlockByLabel(
    const std::string& label) const {

    for (BasicBlock* block : blocks) {
        const std::vector<Label*>& labels = block->getLabels();

        for (Label* blockLabel : labels) {
            if (blockLabel->getName() == label) {
                return block;
            }
        }
    }
    return nullptr;
}

// True only for an ecall that is a known exit syscall (a7 == 93 exit, 94 exit_group),
// set by "li a7, N" or "addi a7, zero, N" earlier in the same block. Every other
// ecall (write, read, ...) returns to the next instruction, so it must fall through.
// If a7 is unknown (set in another block, or by something else), assume it returns:
// a spurious edge is safe, a missing edge makes live code look unreachable.
static bool isExitEcall(const std::vector<Instruction*>& ins) {
    if (ins.empty() || ins.back()->getMnemonic() != "ecall") {
        return false;
    }

    for (size_t k = ins.size() - 1; k-- > 0; ) {
        Instruction* candidate = ins[k];

        if (candidate->getNormalizedDestination() != "a7") {
            continue;
        }

        const std::string& m = candidate->getMnemonic();
        const std::vector<std::string>& ops = candidate->getOperands();
        std::string imm;

        if (m == "li" && ops.size() >= 2) {
            imm = ops[1];
        }
        else if (m == "addi" && ops.size() >= 3 &&
                 Instruction::normalizeRegister(ops[1]) == "zero") {
            imm = ops[2];
        }
        else {
            return false;                       // a7 written by something else: unknown
        }

        char* end = nullptr;
        long value = std::strtol(imm.c_str(), &end, 0);

        if (end == imm.c_str() || *end != '\0') {
            return false;                       // not a plain number
        }
        return value == 93 || value == 94;
    }

    return false;                               // a7 not set in this block: unknown
}

static void addEdge(BasicBlock* from, BasicBlock* to) {
    for (BasicBlock* successor : from->getSuccessors()) {
        if (successor == to) {
            return;
        }
    }
    from->addSuccessor(to);
    to->addPredecessor(from);
}

void ControlFlowGraph::build() {
    // Labels whose address is taken with "la reg, label". Used only as a FALLBACK
    // target set for indirect jumps/calls whose exact target cannot be resolved.
    std::vector<BasicBlock*> addressTaken;

    for (BasicBlock* block : blocks) {
        for (Instruction* instruction : block->getInstructions()) {
            const std::string& mnemonic = instruction->getMnemonic();

            if (mnemonic != "la" && mnemonic != "lla") {
                continue;
            }

            const std::vector<std::string>& operands = instruction->getOperands();

            if (operands.size() < 2) {
                continue;
            }

            BasicBlock* target = findBlockByLabel(operands[1]);

            if (target != nullptr &&
                std::find(addressTaken.begin(), addressTaken.end(), target) == addressTaken.end()) {
                addressTaken.push_back(target);
            }
        }
    }

    // If the register used by this block's indirect jump/call was last written by
    // "la reg, label" earlier in the same block, return that label's block (the
    // exact target). Otherwise nullptr (unknown).
    auto resolveIndirectTarget = [&](BasicBlock* block) -> BasicBlock* {
        const std::vector<Instruction*>& ins = block->getInstructions();
        Instruction* jump = ins.back();

        const std::vector<std::string> sources = jump->getSources();

        if (sources.empty()) {
            return nullptr;
        }

        const std::string reg = sources[0];                    // register holding the target

        // Scan backwards, skipping the jump itself
        for (size_t k = ins.size() - 1; k-- > 0; ) {
            Instruction* candidate = ins[k];

            if (candidate->getDestination() != reg) {
                continue;                                       // doesn't write reg
            }

            const std::string& m = candidate->getMnemonic();
            const std::vector<std::string>& ops = candidate->getOperands();

            if ((m == "la" || m == "lla") && ops.size() >= 2) {
                return findBlockByLabel(ops[1]);                // exact target
            }

            return nullptr;                                     // overwritten by something else
        }

        return nullptr;                                         // set in another block
    };

    // Edges that stay inside one function. This map is used ONLY to walk a callee
    // and find which return instructions belong to it. It contains every real
    // intra-function CFG edge, plus the "call returned" link (call block -> next
    // block), which is NOT a CFG edge: the real path back goes through the callee's
    // ret edge added below.
    std::map<BasicBlock*, std::vector<BasicBlock*>> intraEdges;

    auto addIntraEdge = [&](BasicBlock* from, BasicBlock* to) {
        addEdge(from, to);
        intraEdges[from].push_back(to);
    };

    // Every call: which block it enters, and which block execution resumes in.
    struct CallSite {
        BasicBlock* callee;
        BasicBlock* returnSite;
    };

    std::vector<CallSite> callSites;

    for (size_t i = 0; i < blocks.size(); i++) {
        BasicBlock* currentBlock = blocks[i];

        const std::vector<Instruction*>& instructions = currentBlock->getInstructions();

        if (instructions.empty()) {
            continue;
        }

        Instruction* lastInstruction = instructions.back();
        BasicBlock* nextBlock = (i + 1 < blocks.size()) ? blocks[i + 1] : nullptr;

        // Return instruction (return edges are added after this loop).
        // An ecall that is not an exit syscall returns to the next instruction,
        // so it is NOT a terminator: it falls through like a normal instruction.
        const bool fallThroughEcall = lastInstruction->getMnemonic() == "ecall" && !isExitEcall(instructions);

        if (lastInstruction->getIsReturn() && !fallThroughEcall) {
            continue;
        }

        // Jump instruction (a falling-through ecall is handled as a normal instruction below)
        if (lastInstruction->getIsJump() && !fallThroughEcall) {
            bool isCall = lastInstruction->getIsCall();

            std::vector<BasicBlock*> targets;
            const std::string& target = lastInstruction->getJumpTarget();

            if (!target.empty()) {
                BasicBlock* targetBlock = findBlockByLabel(target);

                if (targetBlock != nullptr) {
                    targets.push_back(targetBlock);
                }
            }
            else {
                // Indirect jump/call: use the exact target if it can be resolved,
                // otherwise every address-taken label (safe over-approximation).
                BasicBlock* resolved = resolveIndirectTarget(currentBlock);

                if (resolved != nullptr) {
                    targets.push_back(resolved);
                }
                else {
                    targets = addressTaken;
                }
            }

            for (BasicBlock* targetBlock : targets) {
                if (isCall) {
                    // Call edge: not an intra-function edge
                    addEdge(currentBlock, targetBlock);

                    if (nextBlock != nullptr) {
                        callSites.push_back({targetBlock, nextBlock});
                    }
                }
                else {
                    addIntraEdge(currentBlock, targetBlock);
                }
            }

            // Conditional branches fall through in the real CFG
            const std::string& mnemonic = lastInstruction->getMnemonic();

            bool isConditionalBranch = (mnemonic == "beq"  || mnemonic == "bne"  || mnemonic == "blt"  || mnemonic == "bge"  || mnemonic == "bltu" || mnemonic == "bgeu" || mnemonic == "beqz" || mnemonic == "bnez" || mnemonic == "blez" || mnemonic == "bgez" || mnemonic == "bltz" || mnemonic == "bgtz" || mnemonic == "bgt"  || mnemonic == "ble"  || mnemonic == "bgtu" || mnemonic == "bleu" || mnemonic == "c.beqz" || mnemonic == "c.bnez");

            if (isConditionalBranch && nextBlock != nullptr) {
                // Real CFG edge and walk edge
                addIntraEdge(currentBlock, nextBlock);
            }
            else if (isCall && nextBlock != nullptr) {
                // Walk-only link: lets the return search continue past a nested call.
                // Deliberately NOT added to the CFG (the callee's ret edge covers it).
                intraEdges[currentBlock].push_back(nextBlock);
            }
            continue;
        }

        // Normal instruction: falls through
        if (nextBlock != nullptr) {
            addIntraEdge(currentBlock, nextBlock);
        }
    }

    // Return edges: a "ret" goes back to the block after every call that can reach it.
    // For each call, walk the callee without following call edges, and connect every
    // return found to that call's return site.
    for (const CallSite& callSite : callSites) {
        std::set<BasicBlock*> seen;
        std::vector<BasicBlock*> worklist;

        seen.insert(callSite.callee);
        worklist.push_back(callSite.callee);

        while (!worklist.empty()) {
            BasicBlock* current = worklist.back();
            worklist.pop_back();

            const std::vector<Instruction*>& instructions = current->getInstructions();

            if (!instructions.empty()) {
                Instruction* last = instructions.back();
                const std::string& mnemonic = last->getMnemonic();

                // ecall/ebreak end the block but do not return to a caller
                bool isRealReturn = last->getIsReturn() && mnemonic != "ecall" && mnemonic != "ebreak" && mnemonic != "c.ebreak";

                if (isRealReturn) {
                    addEdge(current, callSite.returnSite);
                }
            }

            for (BasicBlock* next : intraEdges[current]) {
                if (seen.insert(next).second) {
                    worklist.push_back(next);
                }
            }
        }
    }
}

const std::vector<BasicBlock*>& ControlFlowGraph::getBlocks() const {
    return blocks;
}

void ControlFlowGraph::removeBlock(BasicBlock* block) {
    // The entry block can never be removed.
    if (block == nullptr || block == entry) {
        return;
    }

    for (BasicBlock* predecessor : block->getPredecessors()) {
        if (predecessor != nullptr) {
            predecessor->removeSuccessor(block);
        }
    }

    for (BasicBlock* successor : block->getSuccessors()) {
        if (successor != nullptr) {
            successor->removePredecessor(block);
        }
    }

    block->clearEdges();

    auto it = std::find(blocks.begin(), blocks.end(), block);

    if (it != blocks.end()) {
        blocks.erase(it);
    }
}

void ControlFlowGraph::insertBlock(BasicBlock* block, BasicBlock* before) {
    if (block == nullptr) {
        return;
    }

    auto it = std::find(blocks.begin(), blocks.end(), before);

    // before == nullptr (or not found) appends at the end of the program.
    blocks.insert(it, block);
}

void ControlFlowGraph::rebuild() {
    for (BasicBlock* block : blocks) {
        block->clearEdges();
    }

    build();
}
