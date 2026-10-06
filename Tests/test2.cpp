#include <iostream>
#include <string>
#include <vector>

#include "../Process/Parser.h"
#include "../Process/AssemblyLines/Instruction.h"

using namespace std;

// "t1, x3" or "-" when empty
static string joinRegs(const vector<string>& regs) {
    if (regs.empty()) return "-";
    string out;
    for (size_t i = 0; i < regs.size(); ++i) {
        if (i) out += ", ";
        out += regs[i];
    }
    return out;
}

int main(int argc, char* argv[]) {

    string filePath = "Tests/Assembly.s";

    // Optional: ./test2 other_file.s
    if (argc > 1) filePath = argv[1];

    // ============================================================
    // 1. Parse assembly file
    // ============================================================

    Parser parser(filePath);

    try {
        parser.parse();
    } catch (const exception& e) {
        cerr << "Error: " << e.what() << "\n";
        return 1;
    }

    cout << "Total lines: "
         << parser.getLines().size()
         << "\n\n";

    // ============================================================
    // 2. Print every line with printLineInfo().
    //    For instructions, also print destination and sources.
    // ============================================================

    for (AssemblyLine* line : parser.getLines()) {

        line->printLineInfo();

        Instruction* inst = dynamic_cast<Instruction*>(line);
        if (inst == nullptr) continue;   // label, comment, directive

        string dest = inst->getDestination();

        cout << "    Destination : " << (dest.empty() ? "-" : dest) << "\n"
             << "    Sources     : " << joinRegs(inst->getSources()) << "\n";
    }

    return 0;
}