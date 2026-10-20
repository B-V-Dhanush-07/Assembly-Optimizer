#ifndef PARSER_H
#define PARSER_H

#include <string>
#include <vector>

#include "AssemblyLine.h"
#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"
#include "AssemblyLines/Comment.h"
#include "AssemblyLines/Directive.h"

class Parser {
private:
    std::vector<AssemblyLine*> lines;

    int findLabelEnd(const std::string& line);
    bool isDirective(const std::string& line);
    bool isCommentOrBlank(const std::string& line);
    int findInlineComment(const std::string& line);
    void detectRegisterStyle();
public:
    Parser() = default;

    ~Parser();

    void parse(const std::string& file_path);

    // Usable without a Parser object, e.g. Parser::makeInstruction("li x7, 15", 10).
    // makeInstruction re-spells the registers in the style the parsed file used
    // (x1/f10 or ABI names), so new/rewritten code matches the original.
    static Instruction* createInstruction(const std::string& line, int line_number);
    static void setControlFlowInfo(Instruction* instruction);
    static Instruction* makeInstruction(const std::string& line, int line_number);

    const std::vector<AssemblyLine*>& getLines() const;
    std::vector<Instruction*> getInstructions() const;
    std::vector<Label*> getLabels() const;
    std::vector<Directive*> getDirectives() const;
    std::vector<Comment*> getComments() const;
};

#endif