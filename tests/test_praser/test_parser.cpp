#include <iostream>
#include <string>
#include <vector>
#include <exception>

#include "../../src/Parser.h"
#include "../../src/AssemblyLine.h"

using namespace std;

int main(int argc, char* argv[]) {
    // Default assembly file path relative to project root.
    string filePath = "tests/test_praser/Assembly_Parser.s";

    // Allow a custom assembly file path from the command line.
    if (argc >= 2) {
        filePath = argv[1];
    }

    try {
        Parser parser;

        cout << "Parsing file: " << filePath << '\n';

        parser.parse(filePath);

        const vector<AssemblyLine*>& lines = parser.getLines();

        cout << "\n========================================\n";
        cout << "             PARSER TEST\n";
        cout << "========================================\n";

        cout << "Total lines: " << lines.size() << "\n\n";

        // Use the existing function to print information.
        for (AssemblyLine* line : lines) {
            line->printLineInfo();
        }

        cout << "\n========================================\n";
        cout << "          PARSER TEST PASSED\n";
        cout << "========================================\n";
    }
    catch (const exception& e) {
        cerr << "\nPARSER TEST FAILED\n";
        cerr << "Error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}