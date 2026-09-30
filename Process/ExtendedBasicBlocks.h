#ifndef EXTENDEDBASICBLOCKS_H
#define EXTENDEDBASICBLOCKS_H

#include "BasicBlock.h"

#include <set>
#include <map>

class ExtendedBasicBlocks {
private:
    std::set<BasicBlock*> EbbRoots;
    std::map<BasicBlock*, std::set<BasicBlock*>> AllEbbs;

    void Add_Bbs(BasicBlock* r,std::set<BasicBlock*>& Ebb);

    std::set<BasicBlock*> Build_Ebb(BasicBlock* r);

public:

    void Build_All_Ebbs(BasicBlock* entry);

    const std::set<BasicBlock*>& getEbbRoots() const;

    const std::map<BasicBlock*,std::set<BasicBlock*>>& getAllEbbs() const;
};

#endif