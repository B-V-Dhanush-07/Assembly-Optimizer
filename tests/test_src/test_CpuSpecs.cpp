#include "../../src/CpuSpecs/CpuSpecs.h"

#include <cstdio>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    bool json = false, all_flags = false;

    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        if (a == "--json") json = true;
        else if (a == "--flags") all_flags = true;
        else if (a == "-h" || a == "--help") {
            puts("Usage: cpuspecs [--flags] [--json]\n"
                 "  (no option)  readable summary of the CPU\n"
                 "  --flags      also list every CPU feature flag\n"
                 "  --json       output everything as JSON");
            return 0;
        } else {
            fprintf(stderr, "Unknown option '%s' (try --help)\n", a.c_str());
            return 2;
        }
    }

    CpuSpecs cpu;   // detects the CPU in the constructor

    if (json) cout << cpu.toJson();
    else cpu.printSpecs(cout, all_flags);

    return 0;
}
