#include "Instruction.h"
#include <iostream>
#include <iomanip>
#include <string>
#include <unordered_set>
#include <unordered_map>

Instruction::Instruction(const std::string& line,int line_number): AssemblyLine(line,line_number){
    mnemonic = findMnemonic();
    operands = findOperands();
    is_jump = false;
    is_call = false;
    is_return = false;
    jump_target = "";
}

Instruction::~Instruction() {}

static std::string trim(const std::string& str) {
    std::size_t start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return "";
    }
    std::size_t end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

std::string Instruction::findMnemonic() {
    std::string line = trim(raw_line);
    std::size_t space_position = line.find_first_of(" \t");
    if (space_position == std::string::npos){
        return line;
    }
    return line.substr(0, space_position);
}

std::vector<std::string> Instruction::findOperands() {
    std::vector<std::string> args;
    std::string line = trim(raw_line);
    std::size_t space_position = line.find_first_of(" \t");
    if (space_position == std::string::npos){
        return args;
    }

    std::string operand_part = line.substr(space_position + 1);
    std::size_t start = 0;
    while (start <= operand_part.length()) {
        std::size_t comma_position = operand_part.find(',', start);
        std::string operand;
        if (comma_position == std::string::npos) {
            operand = trim(operand_part.substr(start));
        } else {
            operand = trim(operand_part.substr(start, comma_position - start));
        }
        if (!operand.empty()) {
            args.push_back(operand);
        }
        if (comma_position == std::string::npos) {
            break;
        }
        start = comma_position + 1;
    }
    return args;
}

const std::string& Instruction::getMnemonic() const {
    return mnemonic;
}

const std::vector<std::string>& Instruction::getOperands() const {
    return operands;
}

bool Instruction::getIsJump() const {
    return is_jump;
}

bool Instruction::getIsCall() const {
    return is_call;
}

bool Instruction::getIsReturn() const {
    return is_return;
}

const std::string& Instruction::getJumpTarget() const {
    return jump_target;
}

void Instruction::setIsJump(bool value) {
    is_jump = value;
}

void Instruction::setIsCall(bool value) {
    is_call = value;
}

void Instruction::setIsReturn(bool value) {
    is_return = value;
}

void Instruction::setJumpTarget(const std::string& target) {
    jump_target = target;
}

const std::vector<Instruction*>& Instruction::getParents() const {
    return parents;
}

const std::vector<Instruction*>& Instruction::getChildren() const {
    return children;
}

void Instruction::addParent(Instruction* instruction) {
    parents.push_back(instruction);
}

void Instruction::addChild(Instruction* instruction) {
    children.push_back(instruction);
}

void Instruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "Instruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}

std::string Instruction::getDestination() {
    return "";
}

std::vector<std::string> Instruction::getSources() {
    return {};
}

std::string Instruction::normalizeRegister(const std::string& reg) {
    static const std::unordered_map<std::string, std::string> aliases = [] {
        std::unordered_map<std::string, std::string> m;

        static const char* intAbi[32] = {
            "zero","ra","sp","gp","tp","t0","t1","t2",
            "s0","s1","a0","a1","a2","a3","a4","a5",
            "a6","a7","s2","s3","s4","s5","s6","s7",
            "s8","s9","s10","s11","t3","t4","t5","t6"
        };
        static const char* fpAbi[32] = {
            "ft0","ft1","ft2","ft3","ft4","ft5","ft6","ft7",
            "fs0","fs1","fa0","fa1","fa2","fa3","fa4","fa5",
            "fa6","fa7","fs2","fs3","fs4","fs5","fs6","fs7",
            "fs8","fs9","fs10","fs11","ft8","ft9","ft10","ft11"
        };

        for (int i = 0; i < 32; ++i) {
            m["x" + std::to_string(i)] = intAbi[i];
            m["f" + std::to_string(i)] = fpAbi[i];
        }
        m["fp"] = "s0";
        return m;
    }();

    auto it = aliases.find(reg);
    return (it != aliases.end()) ? it->second : reg;
}

std::string Instruction::getNormalizedDestination() {
    return normalizeRegister(getDestination());
}

std::vector<std::string> Instruction::getNormalizedSources(bool withCallArgs) {
    std::vector<std::string> result;

    for (const std::string& source : getSources()) {
        const std::string reg = normalizeRegister(source);
        if (!reg.empty() && reg != "zero") {      // x0 is never a real dependency
            result.push_back(reg);
        }
    }

    // Implicit reads: the callee (or the kernel, for ecall) consumes the
    // argument registers, so their setup code must not be treated as dead.
    const bool isEcall = (mnemonic == "ecall");
    const bool isTail  = (mnemonic == "tail");

    if (isEcall || (withCallArgs && (is_call || isTail))) {
        for (int i = 0; i < 8; ++i) {
            result.push_back("a" + std::to_string(i));
        }
    }
    if (withCallArgs && (is_call || isTail)) {
        for (int i = 0; i < 8; ++i) {
            result.push_back("fa" + std::to_string(i));
        }
    }

    return result;
}