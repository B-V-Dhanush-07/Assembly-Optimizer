#ifndef ASSEMBLY_LINE_H
#define ASSEMBLY_LINE_H

#include <string>

using namespace std;

class AssemblyLine {
protected:
    string raw_line;
    int line_number;

public:
    AssemblyLine(const string& line, int line_number);
    virtual ~AssemblyLine();

    int getLineNumber() const;
    const string& getRawLine() const;

    virtual void printLineInfo() const;
};

#endif