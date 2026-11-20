#ifndef OPTIMIZER_H
#define OPTIMIZER_H

#include <set>
#include <string>
#include <vector>


namespace Optimizer {

struct PassInfo {
    const char* key;          
    const char* title;        
    const char* description;  
    bool        inAll;        
};

const std::vector<PassInfo>& passes();

std::set<std::string> allPasses();

std::set<std::string> parsePassList(const std::string& list,std::vector<std::string>* unknown = nullptr);

struct Result {
    bool  ok = false;
    std::string error; 
    std::string log;  
};


// processor: Processor.h key, "fwd" (with forwarding) or "nofwd".
Result run(const std::string& inputPath,const std::string& outputPath,const std::set<std::string>& chosenPasses,
           const std::string& processor = "fwd");

} 

#endif
