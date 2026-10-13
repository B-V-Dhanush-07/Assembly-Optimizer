#include "AssemblyLine.h"
#include <iostream>
#include <iomanip>

AssemblyLine::AssemblyLine(const string& line, int line_number) : raw_line(line), line_number(line_number) {}

AssemblyLine::~AssemblyLine() {}

const string& AssemblyLine::getRawLine() const {
    return raw_line;
}

int AssemblyLine::getLineNumber() const {
    return line_number;
}

void AssemblyLine::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "AssemblyLine"
            << ": LineNumber-"
            << std::left << std::setw(8) << line_number
            << "Line - \"" << raw_line << "\""
            << std::endl;
}