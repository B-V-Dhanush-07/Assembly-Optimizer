#ifndef JSON_REPORT_H
#define JSON_REPORT_H

#include <string>

#include "CycleEstimator.h"
#include "EquivalenceChecker.h"
#include "StepVerifier.h"

/* Machine-readable results for scripts and the web front end (asmopt-cli --json FILE,
   web/server.py). Small hand-written JSON writer: no external library. The field names are
   documented in web/API.md. */
namespace JsonReport {

std::string quote(const std::string& text);                       // "..." with escapes
std::string estimate(const CycleEstimator::Estimate& e);
std::string run(const EquivalenceChecker::RunResult& r);
std::string report(const EquivalenceChecker::Report& r, const std::string& vm);
std::string steps(const StepVerifier::Result& r);                 // [ {round, pass, equivalent, summary} ]

}

#endif
