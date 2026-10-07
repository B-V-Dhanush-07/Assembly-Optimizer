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
    std::string file_path;

    std::vector<AssemblyLine*> lines;

    Instruction* createInstruction(const std::string& line,int line_number);

    int findLabelEnd(const std::string& line);
    bool isDirective(const std::string& line);
    bool isCommentOrBlank(const std::string& line);
    int findInlineComment(const std::string& line);

public:
    Parser(const std::string& file_path);

    ~Parser();

    void parse();
    void setControlFlowInfo(Instruction* instruction);

    const std::vector<AssemblyLine*>& getLines() const;
    std::vector<Instruction*> getInstructions() const;
    std::vector<Label*> getLabels() const;
    std::vector<Directive*> getDirectives() const;
    std::vector<Comment*> getComments() const;
};

#endif