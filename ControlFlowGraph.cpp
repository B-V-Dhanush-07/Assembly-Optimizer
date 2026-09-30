#include "ControlFlowGraph.h"
#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"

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

void ControlFlowGraph::build() {
    for (size_t i = 0; i < blocks.size(); i++) {
        BasicBlock* currentBlock = blocks[i];

        const std::vector<Instruction*>& instructions = currentBlock->getInstructions();

        if (instructions.empty()) {
            continue;
        }

        Instruction* lastInstruction =instructions.back();

        
         //Return instruction:
        if (lastInstruction->getIsReturn()) {
            continue;
        }

        //Jump instruction,
        if (lastInstruction->getIsJump()) {
            std::string target = lastInstruction->getJumpTarget();
            if (!target.empty()) {
                BasicBlock* targetBlock = findBlockByLabel(target);

                if (targetBlock != nullptr) {
                    currentBlock->addSuccessor(targetBlock);
                    targetBlock->addPredecessor(currentBlock);
                }
            }

            //Conditional Jumps
            std::string mnemonic = lastInstruction->getMnemonic();

            bool isConditionalBranch = (mnemonic == "beq"  || mnemonic == "bne"  || mnemonic == "blt"  || mnemonic == "bge"  || mnemonic == "bltu" || mnemonic == "bgeu" || mnemonic == "c.beqz" || mnemonic == "c.bnez");

            if (isConditionalBranch && i + 1 < blocks.size()) {
                BasicBlock* nextBlock = blocks[i + 1];
                currentBlock->addSuccessor(nextBlock);
                nextBlock->addPredecessor(currentBlock);
            }
            continue;
        }

        //Normal instruction:
        if (i + 1 < blocks.size()) {
            BasicBlock* nextBlock = blocks[i + 1];
            currentBlock->addSuccessor(nextBlock);
            nextBlock->addPredecessor(currentBlock);
        }
    }
}

std::vector<BasicBlock*> ControlFlowGraph::getBlocks() const {
    return blocks;
}