#include "PseudotypeInstruction.h"
#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <unordered_set>

PseudoInstruction::PseudoInstruction(const std::string& line, int line_number)
    : Instruction(line, line_number) {}

PseudoInstruction::~PseudoInstruction() {}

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

// Registers in operand order, exactly as written (handles "off(reg)" too)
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

// Mnemonic groups from the pseudo-instruction table
static bool isGlobalLoad(const std::string& op) {          // l{b,h,w,d} rd, symbol
    return op == "lb" || op == "lh" || op == "lw" || op == "ld";
}
static bool isGlobalStore(const std::string& op) {         // s{b,h,w,d} rd, symbol, rt
    return op == "sb" || op == "sh" || op == "sw" || op == "sd";
}
static bool isFpGlobalLoad(const std::string& op)  { return op == "flw" || op == "fld"; }
static bool isFpGlobalStore(const std::string& op) { return op == "fsw" || op == "fsd"; }

// rd, rs style: write rd, read rs
static bool isCopyLike(const std::string& op) {
    return op == "mv"   || op == "not"  || op == "neg"  || op == "negw" ||
           op == "sext.w" || op == "seqz" || op == "snez" ||
           op == "sltz" || op == "sgtz" ||
           op == "fmv.s" || op == "fabs.s" || op == "fneg.s" ||
           op == "fmv.d" || op == "fabs.d" || op == "fneg.d";
}

// branches that compare one register against zero
static bool isBranchZero(const std::string& op) {
    return op == "beqz" || op == "bnez" || op == "blez" ||
           op == "bgez" || op == "bltz" || op == "bgtz";
}

// branches that compare two registers
static bool isBranchTwoReg(const std::string& op) {
    return op == "bgt" || op == "ble" || op == "bgtu" || op == "bleu";
}

void PseudoInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "PseudoInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}

std::string PseudoInstruction::getDestination() {
    const std::string& op = getMnemonic();
    const std::vector<std::string> regs = extractRegisters(getOperands());
    const bool hasParen = raw_line.find('(') != std::string::npos;  // real "off(rs1)" form

    // No destination: nop, fence, j, jr, ret, all pseudo-branches
    if (op == "nop" || op == "fence" || op == "j" || op == "jr" || op == "ret" ||
        isBranchZero(op) || isBranchTwoReg(op)) {
        return "";
    }

    // Implicit link register (jal x1, jalr x1, call)
    if (op == "call") return "ra";
    if (op == "jal")  return regs.empty() ? "ra" : regs[0];   // "jal offset" or "jal rd, offset"
    if (op == "jalr") {
        if (regs.size() >= 2) return regs[0];                 // "jalr rd, off(rs1)"
        return "ra";                                          // "jalr rs"
    }

    // tail: auipc x6 is the scratch register that gets written
    if (op == "tail") return "t1";

    // Global stores: "sw rd, symbol, rt" writes the scratch register rt.
    // With "off(rs1)" it is a normal store: no destination.
    if (isGlobalStore(op) || isFpGlobalStore(op)) {
        if (hasParen) return "";
        return regs.size() >= 2 ? regs[1] : "";
    }

    // la, li, global loads (int and FP), mv/not/neg/..., fmv/fabs/fneg: first register is rd
    return regs.empty() ? "" : regs[0];
}

std::vector<std::string> PseudoInstruction::getSources() {
    std::vector<std::string> sources;
    const std::string& op = getMnemonic();
    const std::vector<std::string> regs = extractRegisters(getOperands());
    const bool hasParen = raw_line.find('(') != std::string::npos;

    // No register sources
    // nop, fence, j, jal offset, call, tail, la rd,symbol, li rd,imm
    if (op == "nop" || op == "fence" || op == "j" || op == "call" || op == "tail" ||
        op == "la"  || op == "lla" || op == "li") {
        return sources;
    }

    // ret reads ra
    if (op == "ret") {
        sources.push_back("ra");
        return sources;
    }

    // jal offset: nothing read. jal rd, offset: nothing read either
    if (op == "jal") return sources;

    // jr rs / jalr rs / jalr rd, off(rs1): reads rs
    if (op == "jr")   { if (!regs.empty()) sources.push_back(regs[0]); return sources; }
    if (op == "jalr") {
        if (regs.size() >= 2) sources.push_back(regs[1]);
        else if (!regs.empty()) sources.push_back(regs[0]);
        return sources;
    }

    // Branches: beqz/bnez/blez/bgez/bltz/bgtz rs, offset  -> rs
    if (isBranchZero(op)) {
        if (!regs.empty()) sources.push_back(regs[0]);
        return sources;
    }
    // bgt/ble/bgtu/bleu rs, rt, offset -> rs, rt (order as written)
    if (isBranchTwoReg(op)) {
        sources = regs;
        return sources;
    }

    // Global stores: "sw rd, symbol, rt" reads rd (value), rt is only scratch.
    // "sw rs2, off(rs1)" reads both registers.
    if (isGlobalStore(op) || isFpGlobalStore(op)) {
        if (hasParen) sources = regs;
        else if (!regs.empty()) sources.push_back(regs[0]);
        return sources;
    }

    // Global loads: "lw rd, symbol" and "flw rd, symbol, rt" read no register.
    // "lw rd, off(rs1)" reads rs1.
    if (isGlobalLoad(op) || isFpGlobalLoad(op)) {
        if (hasParen && regs.size() >= 2) sources.push_back(regs[1]);
        return sources;
    }

    // mv, not, neg, negw, sext.w, seqz, snez, sltz, sgtz, fmv/fabs/fneg: read rs
    if (isCopyLike(op)) {
        if (regs.size() >= 2) sources.push_back(regs[1]);
        return sources;
    }

    return sources;
}