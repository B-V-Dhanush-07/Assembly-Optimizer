#ifndef STEP_VERIFIER_H
#define STEP_VERIFIER_H

#include <set>
#include <string>
#include <vector>

#include "EquivalenceChecker.h"
#include "PassManager.h"

/* Optimizes a file and checks equivalence after EVERY pass, not only at the end.

   The original program is run on Kites once. Then the pass manager runs pass by pass
   (see PassManager::Options::afterPass) and, every time a pass changes the code, that
   version is run on Kites and compared with the original. The first pass that breaks
   equivalence stops the run, so you know exactly which pass (and which round) is wrong.

   A pass that does not change the code is not run on Kites (nothing to check). */
namespace StepVerifier {

struct Step {
    int         round = 0;
    std::string pass;          // "cpf", "dce", ...
    bool        equivalent = false;
    std::string summary;       // the one-line Kites summary for this step
};

struct Result {
    bool optimized  = false;   // the output file was written
    bool ran        = false;   // the original ran on Kites, so the steps could be checked
    bool equivalent = false;   // every checked step was equivalent
    std::string error;         // why it could not optimize / could not check
    std::string vm;            // Kites VM used
    std::vector<Step> steps;   // one per pass that changed the code, in order

    // Only when a step was NOT equivalent:
    EquivalenceChecker::Report failure;   // the full report for that step
    std::string failedCode;               // the code right after the bad pass

    std::string toText() const;
};

// Runs the passes on inputPath, checking after every pass. On success the result is in
// outputPath, exactly as PassManager::run would write it. When a pass breaks equivalence
// nothing is written to outputPath.
Result run(const std::string& inputPath, const std::string& outputPath,
           const std::set<std::string>& passes,
           PassManager::Options passOptions,
           const EquivalenceChecker::Options& checkOptions);

}

#endif
