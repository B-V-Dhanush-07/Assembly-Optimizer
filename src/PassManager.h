#ifndef PASSMANAGER_H
#define PASSMANAGER_H


#include <set>
#include <string>

/* Runs the chosen passes over a .s file and keeps repeating the whole sequence
   (unreach -> cpf -> cp -> ecs -> po -> dce -> licm -> lu -> sched) until a round
   produces exactly the same code as the round before, or maxRounds is reached.

   Used by both the command-line tool (main.cpp) and the GUI (gui/Optimizer.cpp). */
   
namespace PassManager {

struct Options {
    std::string header;      // first line of the final file ("" = none)
    int         maxRounds = 10;
};

// Returns false and fills 'error' on failure. Progress/changes are printed to std::cout.
bool run(const std::string& inputPath,
         const std::string& outputPath,
         const std::set<std::string>& passes,
         const Options& options,
         std::string* error);

}

#endif