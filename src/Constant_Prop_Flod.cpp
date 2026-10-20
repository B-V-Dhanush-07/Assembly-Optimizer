#include "Constant_Prop_Flod.h"
#include "Parser.h"

#include "AssemblyLines/Instruction/RtypeInstruction.h"
#include "AssemblyLines/Instruction/ItypeInstruction.h"
#include "AssemblyLines/Instruction/UtypeInstruction.h"
#include "AssemblyLines/Instruction/PseudotypeInstruction.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <string>
#include <sstream>
#include <vector>
#include <unordered_map>
#include <iostream>

namespace {

    std::string trim(const std::string& s) {
        const auto first = s.find_first_not_of(" \t\r\n");

        if (first == std::string::npos) {
            return "";
        }

        const auto last = s.find_last_not_of(" \t\r\n");
        return s.substr(first, last - first + 1);
    }

    bool parseInteger(const std::string& text, int64_t& value) {
        const std::string s = trim(text);
        if (s.empty()){ 
            return false;
        }

        try {
            std::size_t consumed = 0;
            long long parsed = std::stoll(s, &consumed, 0);
            if (consumed != s.size()) {
                return false;
            }

            value = static_cast<int64_t>(parsed);
            return true;
        } 
        catch (...) {
            return false;
        }
    }

    std::string canonicalRegister(const std::string& reg) {
        return Instruction::normalizeRegister(trim(reg));
    }

    template <typename Map>
    bool lookupRegister(const Map& constants,const std::string& reg,int64_t& value) {
        if (reg.empty()) {
            return false;
        }

        const std::string key = canonicalRegister(reg);
        if (key.empty()) {
            return false;
        }

        const auto it = constants.find(key);
        if (it == constants.end()) {
            return false;
        }

        value = it->second;
        return true;
    }

    int64_t signExtend32(uint64_t value) {
        const uint32_t low = static_cast<uint32_t>(value);
        const int32_t signedLow = static_cast<int32_t>(low);
        return static_cast<int64_t>(signedLow);
    }

} 

void Constant_Prop_Flod::preserveZeroRegister(ConstantMap& constants) {
    constants[canonicalRegister("zero")] = 0;
}

void Constant_Prop_Flod::invalidateDestination(Instruction* instruction, ConstantMap& constants) {
    if (!instruction) {
        return;
    }
    const std::string destination = canonicalRegister(instruction->getNormalizedDestination());

    if (destination.empty()) {
        preserveZeroRegister(constants);
        return;
    }
    if (destination == canonicalRegister("zero")) {
        preserveZeroRegister(constants);
        return;
    }

    constants.erase(destination);
    preserveZeroRegister(constants);
}

void Constant_Prop_Flod::invalidateCallerSavedRegisters(ConstantMap& constants) {
    // Integer caller-saved registers in the standard RISC-V ABI.
    const std::vector<std::string> callerSaved = {
        "ra", "t0", "t1", "t2", "t3", "t4", "t5", "t6",
        "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7"
    };

    for (const auto& reg : callerSaved) {
        constants.erase(canonicalRegister(reg));
    }
    preserveZeroRegister(constants);
}

bool Constant_Prop_Flod::evaluateConstant(Instruction* instruction,const ConstantMap& constants,int64_t& result) const {
    if (!instruction) {
        return false;
    }

    const std::string op = instruction->getMnemonic();

    // Pseudo-instruction: li rd, immediate
    if (op == "li") {
        const auto& operands = instruction->getOperands();
        return operands.size() >= 2 && parseInteger(operands[1], result);
    }

    // U-type constant construction.
    if (auto* u = dynamic_cast<UTypeInstruction*>(instruction)) {
        int64_t imm = 0;
        if (!parseInteger(u->getImmediate(), imm)) return false;

        if (op == "lui") {
            // LUI places the 20-bit immediate in bits 31:12 and sign-extends.
            result = signExtend32(static_cast<uint64_t>(imm) << 12);
            return true;
        }
        if (op == "auipc") {
            // The current PC is not represented in this pass.
            return false;
        }
        return false;
    }

    // R-type operations: both inputs must currently be known constants.
    if (auto* r = dynamic_cast<RTypeInstruction*>(instruction)) {
        int64_t a = 0, b = 0;

        if (!lookupRegister(constants, r->getRs1(), a) || !lookupRegister(constants, r->getRs2(), b)) {
            return false;
        }

        const uint64_t ua = static_cast<uint64_t>(a);
        const uint64_t ub = static_cast<uint64_t>(b);

        if (op == "add") result = static_cast<int64_t>(ua + ub);
        else if (op == "sub") result = static_cast<int64_t>(ua - ub);
        else if (op == "and") result = static_cast<int64_t>(ua & ub);
        else if (op == "or") result = static_cast<int64_t>(ua | ub);
        else if (op == "xor") result = static_cast<int64_t>(ua ^ ub);
        else if (op == "sll") result = static_cast<int64_t>(ua << (ub & 63));
        else if (op == "srl") result = static_cast<int64_t>(ua >> (ub & 63));
        else if (op == "sra") result = a >> (ub & 63);
        else if (op == "slt") result = (a < b) ? 1 : 0;
        else if (op == "sltu") result = (ua < ub) ? 1 : 0;
        else if (op == "addw") result = signExtend32(ua + ub);
        else if (op == "subw") result = signExtend32(ua - ub);
        else if (op == "sllw") result = signExtend32(static_cast<uint32_t>(ua) << (ub & 31));
        else if (op == "srlw") result = signExtend32(static_cast<uint32_t>(ua) >> (ub & 31));
        else if (op == "sraw") result = signExtend32(static_cast<uint32_t>(static_cast<int32_t>(a) >> (ub & 31)));
        else return false;

        return true;
    }

    // I-type operations: source register plus immediate.
    if (auto* i = dynamic_cast<ITypeInstruction*>(instruction)) {
        int64_t a = 0, imm = 0;
        if (!lookupRegister(constants, i->getRs1(), a) || !parseInteger(i->getImmediate(), imm)) {
            return false;
        }

        const uint64_t ua = static_cast<uint64_t>(a);
        const uint64_t ui = static_cast<uint64_t>(imm);

        if (op == "addi") result = static_cast<int64_t>(ua + ui);
        else if (op == "addiw") result = signExtend32(ua + ui);
        else if (op == "andi") result = static_cast<int64_t>(ua & ui);
        else if (op == "ori") result = static_cast<int64_t>(ua | ui);
        else if (op == "xori") result = static_cast<int64_t>(ua ^ ui);
        else if (op == "slti") result = (a < imm) ? 1 : 0;
        else if (op == "sltiu") result = (ua < ui) ? 1 : 0;
        else if (op == "slli") result = static_cast<int64_t>(ua << (ui & 63));
        else if (op == "srli") result = static_cast<int64_t>(ua >> (ui & 63));
        else if (op == "srai") result = a >> (ui & 63);
        else if (op == "slliw") result = signExtend32(static_cast<uint32_t>(ua) << (ui & 31));
        else if (op == "srliw") result = signExtend32(static_cast<uint32_t>(ua) >> (ui & 31));
        else if (op == "sraiw") result = signExtend32(static_cast<uint32_t>(static_cast<int32_t>(a) >> (ui & 31)));
        else {
            // Loads (including lw/ld) are not constant without memory analysis.
            return false;
        }

        return true;
    }

    return false;
}

void Constant_Prop_Flod::printChange(Instruction* oldInstruction,Instruction* newInstruction) const {

    if (oldInstruction == nullptr || newInstruction == nullptr) {
        return;
    }

    std::cout << "[Constant Propagation] Instruction changed\n";

    std::cout << "  Line: "
              << oldInstruction->getLineNumber() << '\n';

    std::cout << "  Before: "
              << oldInstruction->getRawLine() << '\n';

    std::cout << "  After:  "
              << newInstruction->getRawLine() << '\n';

    std::cout << "----------------------------------------\n";
}

bool Constant_Prop_Flod::change_check(Instruction* oldInstruction,Instruction* newInstruction) const {

    if (!oldInstruction || !newInstruction) {
        return false;
    }

    // Normalize whitespace.
    auto normalizeWhitespace = [](const std::string& line) {
        std::stringstream ss(line);
        std::string token;
        std::string result;

        while (ss >> token) {
            if (!result.empty()) {
                result += " ";
            }
            result += token;
        }

        return result;
    };

    // If normalized text is identical, there is no change.
    if (normalizeWhitespace(oldInstruction->getRawLine()) == normalizeWhitespace(newInstruction->getRawLine())) {
        return false;
    }

    // Different mnemonics mean different instructions.
    if (oldInstruction->getMnemonic() != newInstruction->getMnemonic()) {
        return true;
    }

    // Compare normalized destinations.
    const std::string oldDest = Instruction::normalizeRegister(oldInstruction->getDestination());

    const std::string newDest = Instruction::normalizeRegister(newInstruction->getDestination());

    if (oldDest != newDest) {
        return true;
    }

    // Compare source operands.
    const auto oldSources = oldInstruction->getSources();
    const auto newSources = newInstruction->getSources();

    if (oldSources.size() != newSources.size()) {
        return true;
    }

    for (std::size_t i = 0; i < oldSources.size(); ++i) {
        const std::string oldSource = Instruction::normalizeRegister(oldSources[i]);

        const std::string newSource = Instruction::normalizeRegister(newSources[i]);

        if (oldSource != newSource) {
            return true;
        }
    }

    // Same mnemonic, destination and sources.
    return false;
}
void Constant_Prop_Flod::foldInstruction(BasicBlock* block,Instruction* instruction,int64_t value) {

    if (!block || !instruction) {
        return;
    }

    const std::string destination = trim(instruction->getNormalizedDestination());

    if (destination.empty() ||
        canonicalRegister(destination) == canonicalRegister("zero")) {
        return;
    }

    const std::string replacementText = "li " + destination + ", " + std::to_string(value);

    Instruction* replacement = Parser::makeInstruction(replacementText,instruction->getLineNumber());

    // Check whether this is a meaningful change.
    if (!change_check(instruction, replacement)) {
        delete replacement;
        return;
    }

    // Report and apply only meaningful changes.
    printChange(instruction, replacement);
    block->changeInstruction(instruction, replacement);
}

void Constant_Prop_Flod::processBlock(BasicBlock* block, ConstantMap& constants) {
    if (!block) {
        return;
    }

    // Copy because folding replaces pointers in the block's instruction vector.
    const std::vector<Instruction*> instructions = block->getInstructions();

    for (Instruction* instruction : instructions) {
        if (!instruction) {
            continue;
        }

        const std::string op = instruction->getMnemonic();

        // A call may alter caller-saved registers. Do not infer constants across it.
        if (instruction->getIsCall() || op == "call" || op == "jal" || op == "jalr") {
            invalidateDestination(instruction, constants);
            invalidateCallerSavedRegisters(constants);
            continue;
        }

        int64_t value = 0;

        if (evaluateConstant(instruction, constants, value)) {
            const std::string dest = canonicalRegister(instruction->getNormalizedDestination());

            if (!dest.empty() && dest != canonicalRegister("zero")) {
                foldInstruction(block, instruction, value);
                constants[dest] = value;
            } else {
                preserveZeroRegister(constants);
            }
            continue;
        }

        // If this instruction writes a register but could not be evaluated,
        // any previous constant for that destination is no longer valid.
        invalidateDestination(instruction, constants);
    }

    preserveZeroRegister(constants);
}

void Constant_Prop_Flod::run(const std::vector<ExtendedBasicBlock>& ebbs) {

    for (const ExtendedBasicBlock& ebb : ebbs) {
        BasicBlock* root = ebb.getLeader();

        if (root == nullptr) {
            continue;
        }

        // Each EBB starts with a fresh constant environment.
        ConstantMap initial;
        preserveZeroRegister(initial);

        std::unordered_map<BasicBlock*, ConstantMap> outConstants;

        dfs.runOverEBB(ebb);

        for (BasicBlock* block : dfs.getPreorder()) {
            if (block == nullptr) {
                continue;
            }

            ConstantMap constants;

            if (block == root) {
                // Root gets a fresh map.
                constants = initial;
            } 
            else {
                // a non-leader block.
                BasicBlock* parent = nullptr;

                for (BasicBlock* pred : block->getPredecessors()) {
                    if (pred != nullptr && ebb.getBlocks().count(pred) > 0) {
                        parent = pred;
                        break;
                    }
                }

                if (parent != nullptr && outConstants.count(parent) > 0) {
                    // Copy the parent's output facts.
                    constants = outConstants.at(parent);
                } else {
                    // Defensive fallback for an unexpected CFG.
                    preserveZeroRegister(constants);
                }
            }

            preserveZeroRegister(constants);
            processBlock(block, constants);

            // Save the environment after processing this block.
            outConstants[block] = constants;
        }
    }
}