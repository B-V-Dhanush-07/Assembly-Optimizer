#include "../src/EquivalenceChecker.h"
#include <cassert>
#include <iostream>
#include <string>

int main() {
    using EquivalenceChecker::prepareForKites;
    const std::string simple = prepareForKites(".text\nli a0, 1\n", "rv5-h-f");
    assert(simple.find("addi a0, zero, 1") != std::string::npos);
    assert(simple.find("addiw") == std::string::npos);
    assert(simple.find("__asmopt_end:") != std::string::npos);

    // RV64 sign-extension case: a positive stack pointer near INT32_MAX.
    // The 3-instruction sequence avoids Kites' unsupported addiw.
    assert(simple.find("lui sp, 524287") != std::string::npos);
    assert(simple.find("addi sp, sp, 2047") != std::string::npos);
    assert(simple.find("addi sp, sp, 2033") != std::string::npos);

    // Labels at EOF must precede the generated tail and point to actual code.
    const std::string trailing = prepareForKites(".text\nmain:\nli a0, 12\nj done\ndone:\n", "rv5-h-f");
    assert(trailing.find("done:\n    # ---- added by the equivalence checker") != std::string::npos);
    assert(trailing.find("addiw") == std::string::npos);

    // The single-cycle dialect should remain unchanged apart from the startup stub.
    const std::string rvss = prepareForKites(".text\nli a0, 7\n", "rvss");
    assert(rvss.find("li a0, 7") != std::string::npos);

    // Test both integer boundaries and a 64-bit literal for unsupported mnemonics.
    const std::string boundaries = prepareForKites(
        ".text\nli a0, 2147483647\nli a1, -2147483648\nli a2, 4294967296\n", "rv5-nh-nf");
    assert(boundaries.find("addiw") == std::string::npos);
    assert(boundaries.find("addi a0, a0, 1") != std::string::npos); // last 1 of 4095
    assert(boundaries.find("# hazard padding") != std::string::npos);
    std::cout << "Kites preparation regression tests passed.\n";
}
