#include "Elim_Common_SubExp.h"
#include "Parser.h"
#include "AssemblyLines/Instruction/ItypeInstruction.h"
#include "AssemblyLines/Instruction/UtypeInstruction.h"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <sstream>
#include <unordered_set>

namespace {

    std::string trimString(const std::string& str) {
        const std::size_t first = str.find_first_not_of(" \t\r\n");

        if (first == std::string::npos) {
            return "";
        }

        const std::size_t last = str.find_last_not_of(" \t\r\n");
        return str.substr(first, last - first + 1);
    }

    bool isRegisterToken(const std::string& token) {
        // Register aliases normalize to ABI names. Numeric register forms
        // normalize to ABI names too, while ordinary constants remain unchanged.
        const std::string normalized = Instruction::normalizeRegister(token);

        if (normalized != token) {
            return true;
        }

        static const std::unordered_set<std::string> aliases = {
            "zero", "ra", "sp", "gp", "tp", "fp",
            "t0", "t1", "t2", "t3", "t4", "t5", "t6",
            "s0", "s1", "s2", "s3", "s4", "s5",
            "s6", "s7", "s8", "s9", "s10", "s11",
            "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7",
            "ft0", "ft1", "ft2", "ft3", "ft4", "ft5",
            "ft6", "ft7", "ft8", "ft9", "ft10", "ft11",
            "fs0", "fs1", "fs2", "fs3", "fs4", "fs5",
            "fs6", "fs7", "fs8", "fs9", "fs10", "fs11",
            "fa0", "fa1", "fa2", "fa3", "fa4", "fa5", "fa6", "fa7"
        };

        return aliases.count(token) != 0;
    }

    bool isCallInstruction(Instruction* instruction) {
        if (instruction == nullptr) {
            return false;
        }

        const std::string& op = instruction->getMnemonic();

        return instruction->getIsCall() || op == "call" || op == "tail";
    }

    std::string getImmediateText(Instruction* instruction) {
        // I-type (addi, andi, slli, lw, ...): offset / immediate already parsed
        if (ITypeInstruction* itype = dynamic_cast<ITypeInstruction*>(instruction)) {
            return trimString(itype->getImmediate());
        }

        // U-type (lui)
        if (UTypeInstruction* utype = dynamic_cast<UTypeInstruction*>(instruction)) {
            return trimString(utype->getImmediate());
        }

        // Pseudo / floating-point forms (li rd, imm / lw rd, symbol / flw fa0, 8(a0)):
        // take the first non-register operand after the destination.
        const std::vector<std::string>& operands = instruction->getOperands();

        for (std::size_t i = 1; i < operands.size(); ++i) {
            const std::string operand = trimString(operands[i]);

            // "offset(base)": the constant is the part before the last '('
            const std::size_t open = operand.rfind('(');

            if (open != std::string::npos && operand.find(')') != std::string::npos) {
                return trimString(operand.substr(0, open));
            }

            if (!operand.empty() && !isRegisterToken(operand)) {
                return operand;
            }
        }

        return "";
    }

} 


bool Elim_Commom_SubExp::isLoad(Instruction* instruction) const {
    if (instruction == nullptr) {
        return false;
    }

    const std::string& op = instruction->getMnemonic();

    return op == "lb" || op == "lh" || op == "lw" || op == "ld" || op == "lbu" || op == "lhu" || op == "lwu" || op == "flw" || op == "fld";
}


bool Elim_Commom_SubExp::isStore(Instruction* instruction) const {
    if (instruction == nullptr) {
        return false;
    }

    const std::string& op = instruction->getMnemonic();

    return op == "sb" || op == "sh" || op == "sw" || op == "sd" || op == "fsw" || op == "fsd";
}


bool Elim_Commom_SubExp::isCommutative(const std::string& op) const {
    return op == "add" || op == "mul" || op == "and" || op == "or" || op == "xor" || op == "addw" || op == "mulw";
}


bool Elim_Commom_SubExp::isEligible(Instruction* instruction) const {
    if (instruction == nullptr) {
        return false;
    }

    const std::string& op = instruction->getMnemonic();
    const std::string destination = instruction->getNormalizedDestination();

    if (destination.empty() || destination == "zero") {
        return false;
    }

    if (isLoad(instruction)) {
        return true;
    }

    if (isStore(instruction) ||
        instruction->getIsJump() ||
        instruction->getIsCall() ||
        instruction->getIsReturn() ||
        op == "jal" || op == "jalr" ||
        op == "call" || op == "tail" ||
        op == "ecall" || op == "ebreak" ||
        op == "fence" ||
        op.rfind("amo", 0) == 0 ||
        op.rfind("lr.", 0) == 0 ||
        op.rfind("sc.", 0) == 0) {
        return false;
    }

    // auipc is not here: its result depends on the instruction's own address,
    // so two identical auipc lines never compute the same value.
    static const std::unordered_set<std::string> eligibleOps = {
        "add", "sub", "mul", "div", "divu", "rem", "remu",
        "and", "or", "xor", "sll", "srl", "sra", "slt", "sltu",
        "addw", "subw", "mulw", "divw", "divuw", "remw", "remuw",
        "sllw", "srlw", "sraw",
        "addi", "xori", "ori", "andi", "slli", "srli", "srai",
        "slti", "sltiu", "addiw", "slliw", "srliw", "sraiw",
        "lui", "li", "mv"
    };

    return eligibleOps.count(op) != 0;
}


int Elim_Commom_SubExp::getValueNumber(const std::string& operand,ValueNumberMap& valueNumbers,int& nextValueNumber) const {
    const std::string token = trimString(operand);

    if (isRegisterToken(token)) {
        const std::string reg = Instruction::normalizeRegister(token);

        if (reg == "zero") {
            return 0;
        }

        auto it = valueNumbers.find(reg);

        if (it != valueNumbers.end()) {
            return it->second;
        }

        const int vn = nextValueNumber++;
        valueNumbers[reg] = vn;
        return vn;
    }

    // Constants use stable value numbers, separate from register names.
    const std::string constantKey = "#const:" + token;

    auto it = valueNumbers.find(constantKey);

    if (it != valueNumbers.end()) {
        return it->second;
    }

    const int vn = nextValueNumber++;
    valueNumbers[constantKey] = vn;
    return vn;
}



std::string Elim_Commom_SubExp::buildExpressionKey(Instruction* instruction,ValueNumberMap& valueNumbers,int& nextValueNumber) const {
    if (instruction == nullptr) {
        return "";
    }

    const std::string op = instruction->getMnemonic();

    // Keep the zero register (value number 0) so "sub x1, x0, x2" and sub x1, x2, x0" stay different expressions.
    std::vector<std::string> parts;

    for (const std::string& source : instruction->getSources()) {
        parts.push_back("VN" + std::to_string(getValueNumber(source, valueNumbers, nextValueNumber)));
    }

    // Constant part: offset / immediate / symbol.
    const std::string immediate = getImmediateText(instruction);

    // Canonicalize commutative expressions (only when both operands are registers).
    if (isCommutative(op) && parts.size() == 2 && immediate.empty() && parts[1] < parts[0]) {
        std::swap(parts[0], parts[1]);
    }

    std::ostringstream key;

    // Loads get a "LOAD|" prefix so killLoadExpressions() can drop them on a store, call or ecall.
    if (isLoad(instruction)) {
        key << "LOAD|";
    }

    key << op;

    for (const std::string& part : parts) {
        key << '|' << part;
    }

    if (!immediate.empty()) {
        key << "|IMM:" << immediate;
    }

    return key.str();
}



std::string Elim_Commom_SubExp::findExpression(const ScopeStack& scopes,const std::string& key) const {
    for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
        const auto found = it->find(key);

        if (found != it->end()) {
            return found->second;
        }
    }

    return "";
}


void Elim_Commom_SubExp::removeRegisterEntries(ScopeStack& scopes,const std::string& reg) const {
    const std::string normalized = Instruction::normalizeRegister(reg);

    for (ExpressionTable& scope : scopes) {
        for (auto it = scope.begin(); it != scope.end();) {
            if (Instruction::normalizeRegister(it->second) == normalized) {
                it = scope.erase(it);
            } else {
                ++it;
            }
        }
    }
}


void Elim_Commom_SubExp::killRegister(ScopeStack& scopes,ValueNumberMap& valueNumbers,const std::string& reg) const {
    if (reg.empty()) {
        return;
    }

    const std::string normalized = Instruction::normalizeRegister(reg);

    if (normalized == "zero") {
        return;
    }

    removeRegisterEntries(scopes, normalized);
    valueNumbers.erase(normalized);
}


void Elim_Commom_SubExp::killLoadExpressions(ScopeStack& scopes) const {
    for (ExpressionTable& scope : scopes) {
        for (auto it = scope.begin(); it != scope.end();) {
            if (it->first.rfind("LOAD|", 0) == 0) {
                it = scope.erase(it);
            } else {
                ++it;
            }
        }
    }
}


void Elim_Commom_SubExp::printChange(Instruction* oldInstruction,Instruction* newInstruction) const {
    if (oldInstruction == nullptr || newInstruction == nullptr) {
        return;
    }

    std::cout << "[Common Subexpression Elimination] Instruction changed\n"
              << "  Line: " << oldInstruction->getLineNumber() << '\n'
              << "  Before: " << oldInstruction->getRawLine() << '\n'
              << "  After:  " << newInstruction->getRawLine() << '\n'
              << "----------------------------------------\n";
}


void Elim_Commom_SubExp::replaceWithMove(BasicBlock* block,Instruction* instruction,const std::string& sourceRegister) const {
    if (block == nullptr || instruction == nullptr || sourceRegister.empty()) {
        return;
    }

    const std::string destination = instruction->getDestination();

    if (destination.empty()) {
        return;
    }

    // This replacement is for integer-register operations only.
    const std::string moveLine = "mv " + destination + ", " + sourceRegister;

    Instruction* replacement = Parser::makeInstruction(moveLine, instruction->getLineNumber());

    if (replacement == nullptr) {
        return;
    }

    printChange(instruction, replacement);
    block->changeInstruction(instruction, replacement);
}


void Elim_Commom_SubExp::processBlock(BasicBlock* block,ScopeStack& scopes,ValueNumberMap& valueNumbers,int& nextValueNumber) const {
    if (block == nullptr) {
        return;
    }

    const std::vector<Instruction*> instructions = block->getInstructions();

    for (Instruction* instruction : instructions) {
        if (instruction == nullptr) {
            continue;
        }

        const std::string op = instruction->getMnemonic();
        const std::string destination = instruction->getNormalizedDestination();

        const bool call = isCallInstruction(instruction);
        const bool store = isStore(instruction);
        const bool eligible = isEligible(instruction);

        if (store || call || op == "ecall") {
            killLoadExpressions(scopes);
        }

        if (call) {
            killRegister(scopes, valueNumbers, "ra");

            for (int i = 0; i <= 6; ++i) {
                killRegister(scopes, valueNumbers, "t" + std::to_string(i));
            }

            for (int i = 0; i <= 7; ++i) {
                killRegister(scopes, valueNumbers, "a" + std::to_string(i));
            }

            continue;
        }

        if (op == "ecall") {
            killRegister(scopes, valueNumbers, "a0");
            killRegister(scopes, valueNumbers, "a1");
            continue;
        }

        std::string key;

        if (eligible) {
            key = buildExpressionKey(instruction, valueNumbers, nextValueNumber);
        }

        if (eligible && !key.empty()) {
            const std::string earlierRegister = findExpression(scopes, key);

            if (!earlierRegister.empty() && Instruction::normalizeRegister(earlierRegister) != destination) {

                const int sourceVN = getValueNumber(earlierRegister, valueNumbers, nextValueNumber);

                killRegister(scopes, valueNumbers, destination);

                replaceWithMove(block, instruction, earlierRegister);

                if (!destination.empty()) {
                    valueNumbers[destination] = sourceVN;
                }

                continue;
            }
        }

        if (!destination.empty()) {
            killRegister(scopes, valueNumbers, destination);
        }

        if (!eligible || destination.empty()) {
            continue;
        }

        if (op == "mv" && instruction->getOperands().size() >= 2) {
            valueNumbers[destination] = getValueNumber(instruction->getOperands()[1],valueNumbers,nextValueNumber);
        } 
        else if (op == "li" && instruction->getOperands().size() >= 2) {
            valueNumbers[destination] = getValueNumber(instruction->getOperands()[1],valueNumbers,nextValueNumber);
        } 
        else {
            valueNumbers[destination] = nextValueNumber++;
        }

        if (!scopes.empty()) {
            scopes.back()[key] = destination;
        }
    }
}


void Elim_Commom_SubExp::run(const std::vector<ExtendedBasicBlock>& ebbs) {
    DepthFirstSearch dfs;

    for (const ExtendedBasicBlock& ebb : ebbs) {
        BasicBlock* root = ebb.getLeader();

        if (root == nullptr) {
            continue;
        }

        dfs.runOverEBB(ebb);

        std::unordered_map<BasicBlock*, ScopeStack> outScopes;
        std::unordered_map<BasicBlock*, ValueNumberMap> outValueNumbers;

        for (BasicBlock* block : dfs.getPreorder()) {
            if (block == nullptr) {
                continue;
            }

            ScopeStack scopes;
            ValueNumberMap valueNumbers;

            if (block != root) {
                // Copy the state of a previously processed predecessor.
                // The copy prevents one branch from mutating another's state.
                for (BasicBlock* pred : block->getPredecessors()) {
                    if (pred != nullptr && outScopes.find(pred) != outScopes.end()) {
                        scopes = outScopes[pred];
                        valueNumbers = outValueNumbers[pred];
                        break;
                    }
                }
            }

            scopes.push_back(ExpressionTable{});

            int nextValueNumber = 1;

            for (const auto& entry : valueNumbers) {
                nextValueNumber = std::max(nextValueNumber, entry.second + 1);
            }

            processBlock(block, scopes, valueNumbers, nextValueNumber);

            outScopes[block] = scopes;
            outValueNumbers[block] = valueNumbers;
        }
    }
}