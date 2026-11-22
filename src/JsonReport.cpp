#include "JsonReport.h"

#include <cmath>
#include <cstdio>
#include <sstream>

namespace JsonReport {

std::string quote(const std::string& text) {
    std::string out = "\"";
    for (unsigned char c : text) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) { char buf[8]; std::snprintf(buf, sizeof buf, "\\u%04x", c); out += buf; }
                else out += static_cast<char>(c);
        }
    }
    return out + "\"";
}

static std::string number(double value) {
    if (!std::isfinite(value)) return "0";
    std::ostringstream s;
    s.precision(10);
    s << value;
    return s.str();
}

static std::string boolean(bool value) { return value ? "true" : "false"; }

static std::string strings(const std::vector<std::string>& list) {
    std::string out = "[";
    for (size_t i = 0; i < list.size(); i++) out += (i ? "," : "") + quote(list[i]);
    return out + "]";
}

std::string estimate(const CycleEstimator::Estimate& e) {
    std::ostringstream s;
    s << "{\"ok\":" << boolean(e.ok) << ",\"error\":" << quote(e.error)
      << ",\"processor\":" << quote(e.processor)
      << ",\"loopIterations\":" << e.loopIterations << ",\"clockMHz\":" << number(e.clockMHz)
      << ",\"staticInstructions\":" << e.staticInstructions << ",\"nops\":" << e.nops
      << ",\"loops\":" << e.loops << ",\"knownTripCounts\":" << e.knownTripCounts
      << ",\"executed\":" << number(e.executed) << ",\"stallCycles\":" << number(e.stallCycles)
      << ",\"branchPenalty\":" << number(e.branchPenalty) << ",\"fill\":" << e.fill
      << ",\"cycles\":" << number(e.cycles) << ",\"cpi\":" << number(e.cpi)
      << ",\"microseconds\":" << number(e.microseconds) << ",\"blocks\":[";
    for (size_t i = 0; i < e.blocks.size(); i++) {
        const CycleEstimator::Block& b = e.blocks[i];
        s << (i ? "," : "") << "{\"id\":" << b.id << ",\"name\":" << quote(b.name)
          << ",\"instructions\":" << b.instructions << ",\"stalls\":" << b.stalls
          << ",\"runs\":" << number(b.runs) << ",\"loopDepth\":" << b.loopDepth
          << ",\"cycles\":" << number(b.cycles) << "}";
    }
    s << "]}";
    return s.str();
}

std::string run(const EquivalenceChecker::RunResult& r) {
    std::string out = "{\"ok\":" + boolean(r.ok) + ",\"error\":" + quote(r.error) +
                      ",\"output\":" + quote(r.output) + ",\"registers\":{";
    bool first = true;
    for (int i = 0; i < 32; i++) {                       // x0..x31 in order
        const auto it = r.registers.find("x" + std::to_string(i));
        if (it == r.registers.end()) continue;
        out += (first ? "" : ",") + quote(it->first) + ":" + quote(it->second);
        first = false;
    }
    return out + "}}";
}

std::string report(const EquivalenceChecker::Report& r, const std::string& vm) {
    std::vector<std::string> compared;
    for (const std::string& reg : r.compared)
        compared.push_back(EquivalenceChecker::abiName(reg) + " (" + reg + ")");
    return "{\"ran\":" + boolean(r.ran) + ",\"equivalent\":" + boolean(r.equivalent) +
           ",\"summary\":" + quote(r.summary) + ",\"differences\":" + strings(r.differences) +
           ",\"notes\":" + strings(r.notes) + ",\"compared\":" + strings(compared) +
           ",\"vm\":" + quote(vm) + ",\"original\":" + run(r.original) +
           ",\"optimized\":" + run(r.optimized) + "}";
}

std::string steps(const StepVerifier::Result& r) {
    std::string out = "[";
    for (size_t i = 0; i < r.steps.size(); i++) {
        const StepVerifier::Step& step = r.steps[i];
        out += std::string(i ? "," : "") + "{\"round\":" + std::to_string(step.round) +
               ",\"pass\":" + quote(step.pass) + ",\"equivalent\":" + boolean(step.equivalent) +
               ",\"summary\":" + quote(step.summary) + "}";
    }
    return out + "]";
}

}
