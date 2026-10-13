#ifndef DIRECTIVE_H
#define DIRECTIVE_H

#include "../AssemblyLine.h"
#include <string>
#include <vector>

class Directive : public AssemblyLine {
private:
    std::string name;
    std::vector<std::string> arguments;

    std::string findName();
    std::vector<std::string> findArguments();

public:
    Directive(const std::string& line,int line_number);

    ~Directive() override;

    const std::string& getName() const;
    const std::vector<std::string>& getArguments() const;

    void printLineInfo() const override;
};

#endif