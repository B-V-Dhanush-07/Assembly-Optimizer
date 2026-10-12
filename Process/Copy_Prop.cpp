#include "Copy_Prop.h"
#include "Parser.h"

#include <algorithm>
#include <cctype>
#include <unordered_set>
#include <sstream>
#include <iostream>

bool Copy_Prop::isRegisterCopy(Instruction* instruction,std::string& source) const {
    if (instruction == nullptr) {
        return false;
    }

    const std::string mnemonic = instruction->getMnemonic();
    const std::string destination = instruction->getNormalizedDestination();

    if (destination.empty() || destination == "zero") {
        return false;
    }

    const std::vector<std::string> rawSources = instruction->getSources();

    const std::vector<std::string> sources = instruction->getNormalizedSources(false);

    // mv rd, rs
    if (mnemonic == "mv") {
        if (sources.size() != 1) {
            return false;
        }

        source = sources[0];
        return source != destination;
    }

    // addi rd, rs, 0
    if (mnemonic == "addi") {
        const auto operands = instruction->getOperands();

        if (operands.size() != 3 || operands[2] != "0") {
            return false;
        }

        if (sources.size() != 1) {
            return false;
        }

        source = sources[0];
        return source != destination;
    }

    // add rd, rs, zero OR add rd, zero, rs
    if (mnemonic == "add" && rawSources.size() == 2) {
        const std::string first =
            Instruction::normalizeRegister(rawSources[0]);

        const std::string second =
            Instruction::normalizeRegister(rawSources[1]);

        if (first == "zero" && second != "zero") {
            source = second;
            return source != destination;
        }

        if (second == "zero" && first != "zero") {
            source = first;
            return source != destination;
        }
    }

    return false;
}

std::string Copy_Prop::resolve(const CopyMap& copies,const std::string& reg) const {
    std::string current = Instruction::normalizeRegister(reg);
    std::unordered_set<std::string> visited;

    while (copies.count(current) && visited.insert(current).second) {
        current = copies.at(current);
    }

    return current;
}

void Copy_Prop::killRegister(CopyMap& copies,const std::string& reg) const {
    const std::string normalized = Instruction::normalizeRegister(reg);

    copies.erase(normalized);

    for (auto it = copies.begin(); it != copies.end();) {
        if (it->second == normalized) {
            it = copies.erase(it);
        } else {
            ++it;
        }
    }
}

static bool isXRegisterName(const std::string& token) {
    if (token.size() < 2 || token[0] != 'x') {
        return false;
    }

    for (std::size_t i = 1; i < token.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(token[i]))) {
            return false;
        }
    }

    return true;
}

std::string Copy_Prop::toXName(const std::string& reg) {
    static const std::unordered_map<std::string, std::string> names = [] {
        std::unordered_map<std::string, std::string> m;

        for (int i = 0; i < 32; ++i) {
            const std::string x = "x" + std::to_string(i);
            m[Instruction::normalizeRegister(x)] = x;
        }
        return m;
    }();

    const auto it = names.find(reg);
    return (it != names.end()) ? it->second : reg;
}

void Copy_Prop::killCallerSaved(CopyMap& copies) const {
    killRegister(copies, "ra");

    for (int i = 0; i <= 6; ++i) {
        killRegister(copies, "t" + std::to_string(i));
    }

    for (int i = 0; i <= 7; ++i) {
        killRegister(copies, "a" + std::to_string(i));
    }
}

std::string Copy_Prop::replaceSources(Instruction* instruction,const CopyMap& copies) const {
    if (instruction == nullptr || copies.empty()) {
        return instruction ? instruction->getRawLine() : "";
    }

    std::string line = instruction->getRawLine();

    // Preserve the mnemonic and destination. Rewrite only source registers.
    const std::string destination = instruction->getNormalizedDestination();

    const std::vector<std::string> sources = instruction->getSources();

    for (const std::string& rawSource : sources) {
        const std::string normalized = Instruction::normalizeRegister(rawSource);

        if (normalized.empty() || normalized == "zero") {
            continue;
        }

        const std::string replacement = resolve(copies, normalized);

        if (replacement == normalized) {
            continue;
        }

        // Replace register tokens, not substrings within other names.
        std::string rebuilt;
        rebuilt.reserve(line.size());

        for (std::size_t i = 0; i < line.size();) {
            if (std::isalpha(static_cast<unsigned char>(line[i]))) {
                std::size_t end = i + 1;

                while (end < line.size() && (std::isalnum(static_cast<unsigned char>(line[end])) || line[end] == '_')) {
                    ++end;
                }

                const std::string token = line.substr(i, end - i);
                const std::string tokenNormalized = Instruction::normalizeRegister(token);

                // Never rewrite the destination register.
                if (tokenNormalized == normalized && tokenNormalized != destination) {
                    // Keep the style of the operand being replaced: x6 -> x5, t1 -> t0.
                    rebuilt += isXRegisterName(token) ? toXName(replacement) : replacement;
                } else {
                    rebuilt += token;
                }

                i = end;
            } 
            else {
                rebuilt += line[i++];
            }
        }

        line = rebuilt;
    }

    return line;
}

void Copy_Prop::printChange(Instruction* oldInstruction,Instruction* newInstruction) const {

    if (oldInstruction == nullptr || newInstruction == nullptr) {
        return;
    }

    std::cout << "[Copy Propagation] Instruction changed\n";

    std::cout << "  Line: "
              << oldInstruction->getLineNumber() << '\n';

    std::cout << "  Before: "
              << oldInstruction->getRawLine() << '\n';

    std::cout << "  After:  "
              << newInstruction->getRawLine() << '\n';

    std::cout << "----------------------------------------\n";
}

void Copy_Prop::processBlock(BasicBlock* block,CopyMap& copies) const {
    if (block == nullptr) {
        return;
    }

    // Work on a snapshot because instructions may be replaced.
    const auto instructions = block->getInstructions();

    for (Instruction* instruction : instructions) {
        if (instruction == nullptr) {
            continue;
        }

        const std::string oldDestination = instruction->getNormalizedDestination();

        const std::string rewritten = replaceSources(instruction, copies);

        if (rewritten != instruction->getRawLine()) {
            // Use your project's Parser factory to preserve instruction type.
            Instruction* replacement = Parser::makeInstruction(rewritten, instruction->getLineNumber());

            if (replacement != nullptr) {
                printChange(instruction, replacement);
                block->changeInstruction(instruction, replacement);
                instruction = replacement;
            }
        }

        // A call may overwrite caller-saved registers.
        const std::string mnemonic = instruction->getMnemonic();
        const bool isCall = instruction->getIsCall() || mnemonic == "call" || mnemonic == "tail" || ((mnemonic == "jal" || mnemonic == "jalr") && instruction->getNormalizedDestination() == "ra");

        if (isCall) {
            killCallerSaved(copies);
            continue;
        }

        // An ecall returns its result in a0 (and a1 for some syscalls).
        if (mnemonic == "ecall") {
            killRegister(copies, "a0");
            killRegister(copies, "a1");
            continue;
        }

        // Overwriting a destination invalidates existing mappings.
        if (!oldDestination.empty()) {
            killRegister(copies, oldDestination);
        }

        // Record a copy after invalidating the previous destination value.
        std::string source;

        if (isRegisterCopy(instruction, source)) {
            const std::string destination = instruction->getNormalizedDestination();

            copies[destination] = resolve(copies, source);
        }
    }
}

void Copy_Prop::run(const std::vector<ExtendedBasicBlock>& ebbs) {
    DepthFirstSearch dfs;

    for (const ExtendedBasicBlock& ebb : ebbs) {
        BasicBlock* root = ebb.getLeader();

        if (root == nullptr) {
            continue;
        }

        // Each EBB starts with an empty copy environment.
        std::unordered_map<BasicBlock*, CopyMap> outCopies;

        dfs.runOverEBB(ebb);

        for (BasicBlock* block : dfs.getPreorder()) {
            if (block == nullptr) {
                continue;
            }

            CopyMap copies;

            if (block == root) {
                // The EBB leader starts with no available copies.
                copies.clear();
            }
            else {
                // Find the parent inside this EBB.
                BasicBlock* parent = nullptr;

                for (BasicBlock* pred : block->getPredecessors()) {
                    if (pred != nullptr && ebb.getBlocks().count(pred) > 0) {
                        parent = pred;
                        break;
                    }
                }

                if (parent != nullptr && outCopies.count(parent) > 0) {
                    // Inherit the parent's output copy environment.
                    copies = outCopies.at(parent);
                }
            }

            // Process this block using the inherited copy environment.
            processBlock(block, copies);

            // Save the environment for its child blocks.
            outCopies[block] = copies;
        }
    }

    // CFG and liveness recomputation will be handled in main().
}