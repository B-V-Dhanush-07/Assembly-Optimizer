#include "Processor.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace Processor {

namespace {
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
}

const std::vector<Model>& all() {
    static const std::vector<Model> list = {
        {"fwd",   "5-stage pipeline with forwarding",    true,  "ALU 1, load 2 (1 stall), mul 3, div 20 cycles"},
        {"nofwd", "5-stage pipeline without forwarding", false, "ALU/load 3 (2 stalls), mul 5, div 22 cycles"},
    };
    return list;
}

const Model* find(const std::string& rawName) {
    const std::string n = lower(rawName);
    if (n == "fwd" || n == "f" || n == "forwarding" || n == "rv5-h-f" || n == "rv5-nh-f") return &all()[0];
    if (n == "nofwd" || n == "nf" || n == "no-forwarding" || n == "noforwarding" ||
        n == "rv5-h-nf" || n == "rv5-nh-nf") return &all()[1];
    return nullptr;
}

const Model& defaultModel() { return all()[0]; }
const std::string& defaultKey() { return defaultModel().key; }

Instruction_Scheduling::Latencies latencies(const Model& model) {
    return model.forwarding ? Instruction_Scheduling::Latencies() : Instruction_Scheduling::Latencies::withoutForwarding();
}

Instruction_Scheduling::Options schedulingOptions(const Model& model, bool crossBranch) {
    Instruction_Scheduling::Options o;
    o.crossBranch = crossBranch;
    o.forwarding  = model.forwarding;     // picks latencies / noForwardingLatencies
    o.label       = model.forwarding ? "forwarding" : "no forwarding";
    return o;
}

std::string describe(const Model& model) { return model.name + " (" + model.key + ")"; }

std::string listText() {
    std::ostringstream out;
    out << "Target processors (--cpu NAME):\n\n"
           "  NAME    MEANING                               SCHEDULER LATENCIES\n";
    out << "  fwd     5-stage pipeline with forwarding      " << all()[0].schedulingModel << "   [default]\n";
    out << "  nofwd   5-stage pipeline without forwarding   " << all()[1].schedulingModel << "\n";
    out << "\nWith forwarding a result is usable by the next instruction (a load needs one stall);\n"
           "without it every result goes through the register file first (two stalls), so the\n"
           "scheduler has to put more independent instructions between a producer and its user.\n"
           "\nKites VMs for --verify (--vm NAME, default single-cycle):\n";
    for (const Vm& v : kitesVms()) {
        std::string alias = v.alias;
        alias.resize(std::max<std::size_t>(alias.size(), 14), ' ');
        out << "  " << alias << v.name << '\n';
    }
    return out.str();
}

std::string knownNames() { return "fwd (with forwarding), nofwd (without forwarding)"; }

const std::vector<Vm>& kitesVms() {
    static const std::vector<Vm> list = {
        {"rvss",     "single-cycle", "Single-cycle"},
        {"rv5-h-f",  "fwd",          "5-stage with forwarding"},
        {"rv5-h-nf", "nofwd",        "5-stage without forwarding"},
    };
    return list;
}

std::string vmKey(const std::string& rawName) {
    const std::string n = lower(rawName);
    if (n == "single" || n == "single-cycle" || n == "rvss") return "rvss";
    if (n == "fwd" || n == "f" || n == "forwarding" || n == "rv5-h-f") return "rv5-h-f";
    if (n == "nofwd" || n == "nf" || n == "no-forwarding" || n == "noforwarding" || n == "rv5-h-nf") return "rv5-h-nf";
    if (n == "rv5-nh-f" || n == "rv5-nh-nf") return n;    // still understood, not advertised
    return "";
}

std::string vmLabel(const std::string& key) {
    for (const Vm& v : kitesVms()) if (v.key == key) return v.name;
    if (key == "rv5-nh-f")  return "5-stage with forwarding";
    if (key == "rv5-nh-nf") return "5-stage without forwarding";
    return key;
}

std::string vmNames() { return "single-cycle, fwd (forwarding), nofwd (no forwarding)"; }

}
