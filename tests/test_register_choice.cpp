// Register choice for the equivalence check (--regs / GUI "Registers").
#include "../src/EquivalenceChecker.h"
#include <cassert>
#include <iostream>
#include <set>
#include <string>

int main() {
    using namespace EquivalenceChecker;
    std::set<std::string> r;
    std::string error;

    assert(parseRegisterList("ret", &r) && r == (std::set<std::string>{"x10", "x11"}));
    assert(parseRegisterList("", &r) && r == (std::set<std::string>{"x10", "x11"}));
    assert(parseRegisterList("all", &r) && r.size() == 31 && !r.count("x0") && r.count("x31"));
    assert(parseRegisterList("a0, S1 ,x5,fp", &r) && r == (std::set<std::string>{"x10", "x9", "x5", "x8"}));
    assert(parseRegisterList("zero,a0", &r) && r == (std::set<std::string>{"x10"}));   // x0 is dropped
    assert(!parseRegisterList("a0,q9", &r, &error) && error.find("q9") != std::string::npos);
    assert(!parseRegisterList("x32", &r));

    Options o;
    assert(comparedRegisters(o) == (std::set<std::string>{"x10", "x11"}));   // default
    o.registers = {"x8"};
    assert(comparedRegisters(o) == (std::set<std::string>{"x8"}));

    assert(describeRegisters({"x11", "x10"}) == "a0, a1");
    parseRegisterList("all", &r);
    assert(describeRegisters(r) == "all registers (x1-x31)");
    assert(abiName("x2") == "sp" && abiName("pc") == "pc");

    std::cout << "Register choice tests passed.\n";
    return 0;
}
