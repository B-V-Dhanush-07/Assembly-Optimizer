#include "Comment.h"
#include <iostream>
#include <iomanip>

Comment::Comment(const std::string& line,int line_number): AssemblyLine(line,line_number) {}

Comment::~Comment() {}

void Comment::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "Comment"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}