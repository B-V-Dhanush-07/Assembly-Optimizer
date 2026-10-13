#include "FloatingtypeInstruction.h"
#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <unordered_set>

FloatingPointInstruction::FloatingPointInstruction(const std::string& line, int line_number)
    : Instruction(line, line_number) {}

FloatingPointInstruction::~FloatingPointInstruction() {}

// Integer + FP register names (both kinds can appear in F/D instructions,
// e.g. flw base reg, fcvt.w.s rd, fmv.x.w rd, feq.s rd)
static bool isRegister(const std::string& reg) {
    static const std::unordered_set<std::string> validRegisters = {
        "x0","x1","x2","x3","x4","x5","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15",
        "x16","x17","x18","x19","x20","x21","x22","x23","x24","x25","x26","x27","x28","x29","x30","x31",
        "zero","ra","sp","gp","tp","fp",
        "t0","t1","t2","t3","t4","t5","t6",
        "s0","s1","s2","s3","s4","s5","s6","s7","s8","s9","s10","s11",
        "a0","a1","a2","a3","a4","a5","a6","a7",
        "f0","f1","f2","f3","f4","f5","f6","f7","f8","f9","f10","f11","f12","f13","f14","f15",
        "f16","f17","f18","f19","f20","f21","f22","f23","f24","f25","f26","f27","f28","f29","f30","f31",
        "ft0","ft1","ft2","ft3","ft4","ft5","ft6","ft7","ft8","ft9","ft10","ft11",
        "fs0","fs1","fs2","fs3","fs4","fs5","fs6","fs7","fs8","fs9","fs10","fs11",
        "fa0","fa1","fa2","fa3","fa4","fa5","fa6","fa7"
    };
    return validRegisters.count(reg) > 0;
}

// All register tokens in operand order, exactly as written.
// Handles "offset(reg)" whether or not the parent already split it.
static std::vector<std::string> extractRegisters(const std::vector<std::string>& operands) {
    std::vector<std::string> regs;
    for (const std::string& operand : operands) {
        std::string cur;
        auto flush = [&]() {
            if (!cur.empty() && isRegister(cur)) regs.push_back(cur);
            cur.clear();
        };
        for (char ch : operand) {
            if (ch == ',' || ch == '(' || ch == ')' || ch == ' ' || ch == '\t') flush();
            else cur += ch;
        }
        flush();
    }
    return regs;
}

static bool isStore(const std::string& op) {
    return op == "fsw" || op == "fsd";
}

void FloatingPointInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "FloatingPointInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}

std::string FloatingPointInstruction::getDestination() {
    const std::string& op = getMnemonic();

    // fsw / fsd write to memory, not a register
    if (isStore(op)) return "";

    const std::vector<std::string> regs = extractRegisters(getOperands());
    return regs.empty() ? "" : regs[0];   // rd, exactly as written
}

std::vector<std::string> FloatingPointInstruction::getSources() {
    std::vector<std::string> sources;
    const std::string& op = getMnemonic();
    const std::vector<std::string> regs = extractRegisters(getOperands());

    if (isStore(op)) {
        // fsw rs2, off(rs1): both registers are read
        sources = regs;
    } else {
        // Everything else: rd is first, the rest are sources
        // flw rd, off(rs1)            -> rs1
        // fadd.s rd, rs1, rs2         -> rs1, rs2
        // fmadd.s rd, rs1, rs2, rs3   -> rs1, rs2, rs3
        // fsqrt.s / fcvt.* / fmv.* / fclass.s rd, rs1 -> rs1
        for (size_t i = 1; i < regs.size(); ++i) {
            sources.push_back(regs[i]);
        }
    }
    return sources;
}