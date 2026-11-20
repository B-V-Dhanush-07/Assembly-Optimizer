#ifndef PROCESSOR_H
#define PROCESSOR_H

#include <string>
#include <vector>

#include "Instruction_Scheduling.h"

/* The processor the code is optimized for ("target processor"), and the Kites VMs.

   Target processor: only forwarding matters to the scheduler, so there are two:

     key     readable name                         latencies used by sched / schedx
     fwd     5-stage pipeline with forwarding      ALU 1, load 2 (1 stall), mul 3, div 20   (default)
     nofwd   5-stage pipeline without forwarding   ALU/load 3 (2 stalls), mul 5, div 22

   Forwarding decides how long a dependent instruction waits, so it changes the best order.
   Whether the pipeline has a hazard detection unit is not part of the target: it does not
   change the schedule, and the optimizer does not insert NOPs.

   The Kites names work for --cpu too: rv5-h-f / rv5-nh-f mean fwd, rv5-h-nf / rv5-nh-nf
   mean nofwd.

   Kites VMs: what the equivalence check (--verify) runs on. Shown as three choices only:
   single-cycle (rvss), 5-stage with forwarding (rv5-h-f), 5-stage without forwarding
   (rv5-h-nf). The hazard unit is always on and never shown; the rv5-nh-* names are still
   accepted on the command line and passed to Kites unchanged. */
namespace Processor {

struct Model {
    std::string key;               // "fwd" / "nofwd"
    std::string name;              // "5-stage pipeline with forwarding"
    bool        forwarding = true;
    std::string schedulingModel;   // one line: the latencies the scheduler assumes
};

const std::vector<Model>& all();
const Model* find(const std::string& name);       // key, "forwarding", "no-forwarding", Kites name; nullptr if unknown
const Model& defaultModel();                      // fwd: the table the scheduler always used
const std::string& defaultKey();

Instruction_Scheduling::Latencies latencies(const Model& model);
Instruction_Scheduling::Options   schedulingOptions(const Model& model, bool crossBranch);

std::string describe(const Model& model);         // "5-stage pipeline with forwarding (fwd)"
std::string listText();                           // "asmopt-cli --cpu list"
std::string knownNames();                         // for error messages

// ---- Kites VMs for the equivalence check
struct Vm {
    std::string key;     // Kites name: "rv5-h-nf"
    std::string alias;   // readable command-line name: "nofwd"
    std::string name;    // "5-stage without forwarding"
};
const std::vector<Vm>& kitesVms();                // the three that are shown
std::string vmKey(const std::string& name);       // Kites name for a readable or Kites name, "" if unknown
std::string vmLabel(const std::string& key);      // readable name for a Kites name
std::string vmNames();

}

#endif
