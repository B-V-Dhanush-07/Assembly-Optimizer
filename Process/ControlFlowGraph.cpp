#include "ControlFlowGraph.h"
#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"
#include <algorithm>

ControlFlowGraph::ControlFlowGraph(const std::vector<BasicBlock*>& blocks) {
    this->blocks = blocks;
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
    // Labels whose address is taken with "la reg, label". An indirect jump or call
    // (jr/jalr/c.jalr through a register) can only land on one of these, so they are
    // used as its possible targets. This over-approximates but never loses live code.
    std::vector<BasicBlock*> addressTaken;

    for (BasicBlock* block : blocks) {
        for (Instruction* instruction : block->getInstructions()) {
            std::string mnemonic = instruction->getMnemonic();

            if (mnemonic != "la" && mnemonic != "lla") {
                continue;
            }

            std::vector<std::string> operands = instruction->getOperands();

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

    for (size_t i = 0; i < blocks.size(); i++) {
        BasicBlock* currentBlock = blocks[i];

        const std::vector<Instruction*> instructions = currentBlock->getInstructions();

        if (instructions.empty()) {
            continue;
        }

        Instruction* lastInstruction = instructions.back();

        //Return instruction
        if (lastInstruction->getIsReturn()) {
            continue;
        }

        //Jump instruction,
        if (lastInstruction->getIsJump()) {
            std::string target = lastInstruction->getJumpTarget();
            if (!target.empty()) {
                BasicBlock* targetBlock = findBlockByLabel(target);

                if (targetBlock != nullptr) {
                    addEdge(currentBlock, targetBlock);
                }
            } else {
                // Indirect jump/call: destination is in a register
                for (BasicBlock* candidate : addressTaken) {
                    addEdge(currentBlock, candidate);
                }
            }

            //Conditional Jumps
            std::string mnemonic = lastInstruction->getMnemonic();

            bool isConditionalBranch = (mnemonic == "beq"  || mnemonic == "bne"  || mnemonic == "blt"  || mnemonic == "bge"  || mnemonic == "bltu" || mnemonic == "bgeu" || mnemonic == "beqz" || mnemonic == "bnez" || mnemonic == "blez" || mnemonic == "bgez" || mnemonic == "bltz" || mnemonic == "bgtz" || mnemonic == "bgt"  || mnemonic == "ble"  || mnemonic == "bgtu" || mnemonic == "bleu" || mnemonic == "c.beqz" || mnemonic == "c.bnez");

            // A call comes back to the instruction after it
            bool isCall = lastInstruction->getIsCall();

            if ((isConditionalBranch || isCall) && i + 1 < blocks.size()) {
                addEdge(currentBlock, blocks[i + 1]);
            }
            continue;
        }

        //Normal instruction:
        if (i + 1 < blocks.size()) {
            addEdge(currentBlock, blocks[i + 1]);
        }
    }
}

std::vector<BasicBlock*> ControlFlowGraph::getBlocks() const {
    return blocks;
}

void ControlFlowGraph::removeBlock(BasicBlock* block) {
    if (block == nullptr) {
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

    auto it = std::find(blocks.begin(), blocks.end(), block);

    if (it != blocks.end()) {
        blocks.erase(it);
    }
}