#include "AssemblyLine.h"

AssemblyLine::AssemblyLine(const string& line, int line_number) : raw_line(line), line_number(line_number) {}

AssemblyLine::~AssemblyLine() {}

string AssemblyLine::getRawLine() const {
    return raw_line;
}

int AssemblyLine::getLineNumber() const {
    return line_number;
}