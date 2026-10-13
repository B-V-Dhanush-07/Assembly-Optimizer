#include "CompressedtypeInstruction.h"
#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <unordered_set>

// Constructor: the parent already initialises mnemonic / operands / flags
CompressedInstruction::CompressedInstruction(const std::string& line, int line_number)
    : Instruction(line, line_number) {}

CompressedInstruction::~CompressedInstruction() {}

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

// Pulls every register out of the operand list, in order, exactly as written.
// Handles "offset(reg)" operands whether or not the parent split them already.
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

void CompressedInstruction::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "CompressedtypeInstruction"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}

std::string CompressedInstruction::getDestination() {
    const std::string& op = getMnemonic();
    const std::vector<std::string> regs = extractRegisters(getOperands());

    // No destination register
    if (op == "c.sw" || op == "c.swsp" || op == "c.sd" || op == "c.sdsp" || op == "c.fsw" || op == "c.fsd" ||
        op == "c.fswsp" || op == "c.fsdsp" ||
        op == "c.j" || op == "c.jr" || op == "c.beqz" || op == "c.bnez" ||
        op == "c.nop" || op == "c.ebreak") {
        return "";
    }

    // Implicit link register
    if (op == "c.jal" || op == "c.jalr") {
        return "ra";
    }

    // c.addi16sp sp, imm  (or written as just "c.addi16sp imm")
    if (op == "c.addi16sp") {
        return regs.empty() ? "sp" : regs[0];
    }

    // Everything else: first register operand is rd
    // (c.lw, c.lwsp, c.li, c.lui, c.mv, c.add, c.addi, c.addi4spn, c.slli, ...)
    return regs.empty() ? "" : regs[0];
}

std::vector<std::string> CompressedInstruction::getSources() {
    std::vector<std::string> sources;
    const std::string& op = getMnemonic();
    const std::vector<std::string> regs = extractRegisters(getOperands());

    // c.addi16sp sp, imm -> reads sp
    if (op == "c.addi16sp") {
        sources.push_back(regs.empty() ? "sp" : regs[0]);
    }
    // c.addi4spn rd, sp, uimm -> reads sp (2nd register if written)
    else if (op == "c.addi4spn") {
        sources.push_back(regs.size() >= 2 ? regs[1] : "sp");
    }
    // c.lwsp / c.flwsp / c.fldsp rd, off(sp) -> reads sp
    else if (op == "c.lwsp" || op == "c.ldsp" || op == "c.flwsp" || op == "c.fldsp") {
        sources.push_back(regs.size() >= 2 ? regs[1] : "sp");
    }
    // c.swsp / c.fswsp / c.fsdsp rs2, off(sp) -> reads rs2 and sp
    else if (op == "c.swsp" || op == "c.sdsp" || op == "c.fswsp" || op == "c.fsdsp") {
        if (!regs.empty()) sources.push_back(regs[0]);
        sources.push_back(regs.size() >= 2 ? regs[1] : "sp");
    }
    // c.lw / c.flw / c.fld rd, off(rs1) -> reads rs1
    else if (op == "c.lw" || op == "c.ld" || op == "c.flw" || op == "c.fld") {
        if (regs.size() >= 2) sources.push_back(regs[1]);
    }
    // c.sw / c.fsw / c.fsd rs2, off(rs1) -> reads both
    else if (op == "c.sw" || op == "c.sd" || op == "c.fsw" || op == "c.fsd") {
        sources = regs;
    }
    // c.mv rd, rs2 -> reads rs2
    else if (op == "c.mv") {
        if (regs.size() >= 2) sources.push_back(regs[1]);
    }
    // c.add/and/or/xor/sub rd, rs2  (rd is also read)
    else if (op == "c.add" || op == "c.and" || op == "c.or" ||
             op == "c.xor" || op == "c.sub" || op == "c.addw" || op == "c.subw") {
        if (regs.size() >= 3) {            // 3-operand form: rd, rs1, rs2
            sources.push_back(regs[1]);
            sources.push_back(regs[2]);
        } else {                           // 2-operand form: rd, rs2
            sources = regs;
        }
    }
    // c.addi/slli/srli/srai/andi rd, imm  (rd is also read)
    else if (op == "c.addi" || op == "c.addiw" || op == "c.slli" || op == "c.srli" ||
             op == "c.srai" || op == "c.andi") {
        if (regs.size() >= 2)      sources.push_back(regs[1]);  // rd, rs1, imm
        else if (!regs.empty())    sources.push_back(regs[0]);  // rd, imm
    }
    // c.jr / c.jalr rs1, c.beqz / c.bnez rs1, label -> reads rs1
    else if (op == "c.jr" || op == "c.jalr" || op == "c.beqz" || op == "c.bnez") {
        if (!regs.empty()) sources.push_back(regs[0]);
    }
    // c.j, c.jal, c.li, c.lui, c.nop, c.ebreak -> no register sources

    return sources;
}