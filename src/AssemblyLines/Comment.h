#ifndef COMMENT_H
#define COMMENT_H

#include "../AssemblyLine.h"

class Comment : public AssemblyLine {
public:
    Comment(const std::string& line,int line_number);
    ~Comment() override;

    void printLineInfo() const override;
};

#endif