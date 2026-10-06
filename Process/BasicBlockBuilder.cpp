#include "BasicBlockBuilder.h"
#include "AssemblyLines/Label.h"
#include "AssemblyLines/Directive.h"
#include "AssemblyLines/Instruction.h"

BasicBlockBuilder::BasicBlockBuilder(
    const std::vector<AssemblyLine*>& lines) {
    this->lines = lines;
}

BasicBlockBuilder::~BasicBlockBuilder() {
    for (BasicBlock* block : blocks) {
        delete block;
    }
}

void BasicBlockBuilder::setLabelNextInstructions() {
    for (size_t i = 0; i < lines.size(); i++) {
        Label* label = dynamic_cast<Label*>(lines[i]);
        if (label == nullptr) {
            continue;
        }
        for (size_t j = i + 1; j < lines.size(); j++) {
            Instruction* instruction = dynamic_cast<Instruction*>(lines[j]);
            if (instruction != nullptr) {
                label->setNextInstruction(instruction);
                break;
            }
        }
    }
}

void BasicBlockBuilder::findLeaders() {
    //First instruction is always a leader
    for (AssemblyLine* line : lines) {
        Instruction* instruction = dynamic_cast<Instruction*>(line);
        if (instruction != nullptr) {
            leaders.insert(instruction);
            break;
        }
    }
    //Find leaders caused by jumps/branches
    for (size_t i = 0; i < lines.size(); i++) {
        Instruction* instruction = dynamic_cast<Instruction*>(lines[i]);
        if (instruction == nullptr) {
            continue;
        }
        if (instruction->getIsJump()) {
            // Find the next instruction
            for (size_t j = i + 1; j < lines.size(); j++) {
                Instruction* nextInstruction = dynamic_cast<Instruction*>(lines[j]);
                if (nextInstruction != nullptr) {
                    leaders.insert(nextInstruction);
                    break;
                }
            }
        }
    }
    //Find instructions that are targets of jumps
    for (AssemblyLine* line : lines) {
        Instruction* instruction = dynamic_cast<Instruction*>(line);
        if (instruction == nullptr) {
            continue;
        }
        std::string target = instruction->getJumpTarget();
        if (target.empty()) {
            continue;
        }
        // Search for the label with this name
        for (AssemblyLine* labelLine : lines) {
            Label* label = dynamic_cast<Label*>(labelLine);
            if (label == nullptr) {
                continue;
            }
            if (label->getName() == target) {
                Instruction* targetInstruction = label->getNextInstruction();
                if (targetInstruction != nullptr) {
                    leaders.insert(targetInstruction);
                }
                break;
            }
        }
    }
}

void BasicBlockBuilder::buildBlocks() {
    int blockId = 0;
    BasicBlock* currentBlock = nullptr;

    std::vector<Label*> pendingLabels;

    // Labels in a data section name data, not code, so they never belong to a block.
    bool inData = false;

    for (AssemblyLine* line : lines) {
        Directive* directive = dynamic_cast<Directive*>(line);
        if (directive != nullptr) {
            std::string name = directive->getName();
            if (name == ".data" || name == ".bss" || name == ".rodata") {
                inData = true;
            } else if (name == ".text") {
                inData = false;
            }
            continue;
        }

        Label* label = dynamic_cast<Label*>(line);
        if (label != nullptr) {
            if (!inData) {
                pendingLabels.push_back(label);
            }
            continue;
        }

        Instruction* instruction = dynamic_cast<Instruction*>(line);
        if (instruction == nullptr) {
            continue;
        }

        if (leaders.find(instruction) != leaders.end()) {
            if (currentBlock != nullptr) {
                blocks.push_back(currentBlock);
            }
            currentBlock = new BasicBlock(blockId++, instruction);
        }

        if (!pendingLabels.empty()) {
            for (Label* label : pendingLabels) {
                currentBlock->addLabel(label);
            }
        }

        pendingLabels.clear();
        currentBlock->addInstruction(instruction);
    }

    if (currentBlock != nullptr) {
        blocks.push_back(currentBlock);
    }
}

void BasicBlockBuilder::build() {
    setLabelNextInstructions();
    findLeaders();
    buildBlocks();
}

std::vector<BasicBlock*> BasicBlockBuilder::getBlocks() const {
    return blocks;
}

std::unordered_set<Instruction*> BasicBlockBuilder::getLeaders() const {
    return leaders;
}