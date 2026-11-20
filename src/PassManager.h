#ifndef PASSMANAGER_H
#define PASSMANAGER_H


#include <functional>
#include <set>
#include <string>
#include <vector>

/* Runs the chosen passes over a .s file and keeps repeating the whole sequence
   (unreach -> cpf -> cp -> ecs -> po -> dce -> licm -> lu -> sched) until a round
   produces exactly the same code as the round before, or maxRounds is reached.

   Used by both the command-line tool (main.cpp) and the GUI (gui/Optimizer.cpp). */
   
namespace PassManager {

// Called after a pass changed the code. 'pass' is the pass key ("cpf", "sched", ...),
// 'round' counts from 1 and 'codePath' is a file holding the code right after that pass.
// Return false to stop the whole run (PassManager::run then returns false).
using AfterPassHook = std::function<bool(const std::string& pass, int round, const std::string& codePath)>;

struct Options {
    std::string header;      // first line of the final file ("" = none)
    int         maxRounds = 10;

    // Target processor (Processor.h): "fwd" (pipeline with forwarding, the default) or
    // "nofwd". Decides the latencies 'sched' / 'schedx' use.
    std::string processor = "fwd";

    // Optional. When set, every pass is run as its own step (parse -> pass -> write) so
    // the code can be looked at between passes, e.g. to check it is still equivalent.
    AfterPassHook afterPass;
};

// Every pass key in the order a round runs them ("sched" and "schedx" share a slot).
const std::vector<std::string>& passOrder();

// Returns false and fills 'error' on failure (also for an unknown processor).
// Progress/changes are printed to std::cout.
bool run(const std::string& inputPath,
         const std::string& outputPath,
         const std::set<std::string>& passes,
         const Options& options,
         std::string* error);

}

#endif