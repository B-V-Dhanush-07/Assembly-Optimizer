// Usage: test_AW <input.s> <output.s> [passes]
//   passes = comma list of: unreach,cpf,cp,ecs,po,dce,licm,lu,sched,schedx   (default: none = plain round trip)
//   "all" runs every pass in roadmap order, and the whole sequence repeats until the code stops changing.
//   sched  = instruction scheduling inside basic blocks
//   schedx = sched + hoisting above branches inside an EBB (opt-in, not part of "all")
#include <iostream>
#include <set>
#include <sstream>
#include <string>

#include "src/PassManager.h"


int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: " << argv[0] << " <input.s> <output.s> [unreach,cpf,cp,ecs,po,dce,licm,lu,sched,schedx | all]\n";
        return 1;
    }

    std::set<std::string> passes;
    if (argc >= 4) {
        std::string list = argv[3];
        if (list == "all") {
            list = "unreach,cpf,cp,ecs,po,dce,licm,lu,sched";
        }
        std::stringstream ss(list);
        std::string item;
        while (std::getline(ss, item, ',')) {
            passes.insert(item);
        }
    }
    try {
        PassManager::Options options;
        options.header = "# Optimized by Assembly-Optimizer";

        std::string error;
        if (!PassManager::run(argv[1], argv[2], passes, options, &error)) {
            std::cerr << error << '\n';
            return 1;
        }
        std::cout << "Wrote " << argv[2] << '\n';
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}