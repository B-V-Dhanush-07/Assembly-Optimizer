#include "ExtendedBasicBlocks.h"


void ExtendedBasicBlocks::Add_Bbs(BasicBlock* r,std::set<BasicBlock*>& Ebb){
    Ebb.insert(r);

    for (BasicBlock* x : r->getSuccessors()){
        if (x->getPredecessors().size() == 1 && Ebb.find(x) == Ebb.end()){
            Add_Bbs(x, Ebb);
        }
        else if (EbbRoots.find(x) == EbbRoots.end()){
            EbbRoots.insert(x);
        }
    }
}


std::set<BasicBlock*> ExtendedBasicBlocks::Build_Ebb(BasicBlock* r){
    std::set<BasicBlock*> Ebb;
    Add_Bbs(r, Ebb);
    return Ebb;
}


void ExtendedBasicBlocks::Build_All_Ebbs(BasicBlock* entry){
    EbbRoots.clear();
    EbbRoots.insert(entry);

    AllEbbs.clear();

    while (!EbbRoots.empty()){
        BasicBlock* x = *EbbRoots.begin();
        EbbRoots.erase(x);

        if (AllEbbs.find(x) == AllEbbs.end()){
            AllEbbs[x] = Build_Ebb(x);
        }
    }
}


const std::set<BasicBlock*>& ExtendedBasicBlocks::getEbbRoots() const{
    return EbbRoots;
}


const std::map<BasicBlock*,std::set<BasicBlock*>>& ExtendedBasicBlocks::getAllEbbs() const{
    return AllEbbs;
}