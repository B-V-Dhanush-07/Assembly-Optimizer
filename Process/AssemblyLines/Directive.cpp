#include "Directive.h"
#include <iostream>
#include <iomanip>

Directive::Directive(const std::string& line,int line_number): AssemblyLine(line,line_number){
    name = findName();
    arguments = findArguments();
}

Directive::~Directive() {}

std::string Directive::findName() {
    std::size_t space_position = raw_line.find_first_of(" \t");
    if (space_position == std::string::npos){
        return raw_line;
    }
    return raw_line.substr(0, space_position);
}

std::vector<std::string> Directive::findArguments() {
    std::vector<std::string> args;
    std::size_t space_position = raw_line.find_first_of(" \t");
    if (space_position == std::string::npos){
        return args;
    }
    std::string argument_part = raw_line.substr(space_position + 1);
    std::size_t start = 0;
    while (start < argument_part.length()) {
        std::size_t comma_position = argument_part.find(',', start);
        if (comma_position == std::string::npos){
            std::string argument = argument_part.substr(start);
            if (!argument.empty()){
                args.push_back(argument);
            }
            break;
        }
        std::string argument = argument_part.substr(start, comma_position - start);

        if (!argument.empty()){
            args.push_back(argument);
        }
        start = comma_position + 1;
    }
    return args;
}

std::string Directive::getName() const {
    return name;
}

std::vector<std::string> Directive::getArguments() const {
    return arguments;
}

void Directive::printLineInfo() const {
    std::cout << std::left << std::setw(26) << "Directive"
              << ": LineNumber-"
              << std::left << std::setw(8) << line_number
              << "Line - \"" << raw_line << "\""
              << std::endl;
}