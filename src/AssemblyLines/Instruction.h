#ifndef INSTRUCTION_H
#define INSTRUCTION_H

#include "../AssemblyLine.h"
#include <string>
#include <vector>

class Instruction : public AssemblyLine {
protected:
    std::string mnemonic;
    std::vector<std::string> operands;

    bool is_jump;
    bool is_call;
    bool is_return;

    std::string jump_target;

    std::vector<Instruction*> parents;
    std::vector<Instruction*> children;

    std::string findMnemonic();
    std::vector<std::string> findOperands();

public:
    Instruction(const std::string& line,int line_number);

    virtual ~Instruction();

    const std::string& getMnemonic() const;
    const std::vector<std::string>& getOperands() const;

    bool getIsJump() const;
    bool getIsCall() const;
    bool getIsReturn() const;

    const std::string& getJumpTarget() const;

    void setIsJump(bool value);
    void setIsCall(bool value);
    void setIsReturn(bool value);
    void setJumpTarget(const std::string& target);

    const std::vector<Instruction*>& getParents() const;
    const std::vector<Instruction*>& getChildren() const;

    void addParent(Instruction* instruction);
    void addChild(Instruction* instruction);

    void printLineInfo() const override;

    virtual std::string getDestination();
    virtual std::vector<std::string> getSources();

    // Canonical (ABI-name) register: x10 -> a0, fp -> s0, f10 -> fa0, ...
    static std::string normalizeRegister(const std::string& reg);

    std::string getNormalizedDestination();

    // withCallArgs=false skips the a0-a7/fa0-fa7 reads of a call or tail call
    // (use it when the callee is a block in the CFG). ecall always reads a0-a7.
    std::vector<std::string> getNormalizedSources(bool withCallArgs = true);

    // ---- register naming style (numeric x1/f10 versus ABI ra/fa0) ----------------
    // The style is detected once from the input file (Parser::parse). Every
    // instruction a pass builds afterwards goes through Parser::makeInstruction,
    // which calls applyRegisterStyle() so new/rewritten code is spelled the way
    // the original program was.
    enum class RegisterStyle { Abi, Numeric };

    struct RegisterStyles {
        bool detected = false;                       // false: leave text untouched
        RegisterStyle integer = RegisterStyle::Abi;  // x0-x31 versus zero/ra/sp/t0/a0/s0...
        RegisterStyle floating = RegisterStyle::Abi; // f0-f31 versus ft0/fa0/fs0...
    };

    static bool isRegisterName(const std::string& token);            // any spelling
    static bool isNumericRegisterName(const std::string& token);     // x0-x31, f0-f31
    static bool isFloatRegisterName(const std::string& token);       // f0-f31 or ft/fa/fs
    static std::string formatRegister(const std::string& reg, const RegisterStyles& styles);

    // Counts how the registers of one instruction are spelled (used for detection).
    static void countRegisterForms(const std::string& line, int& intAbi, int& intNumeric, int& fpAbi, int& fpNumeric);

    static void setRegisterStyles(const RegisterStyles& styles);
    static const RegisterStyles& getRegisterStyles();

    // Re-spells every register of an instruction line in the detected style.
    // Labels, immediates and the mnemonic are left alone. No-op if nothing was detected.
    static std::string applyRegisterStyle(const std::string& line);
};

#endif