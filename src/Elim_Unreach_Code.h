#ifndef ELIM_UNREACH_CODE_H
#define ELIM_UNREACH_CODE_H

#include "ControlFlowGraph.h"
#include "BasicBlock.h"
#include "DepthFirstSearch.h"

class Elim_Unreach_Code {
private:
    ControlFlowGraph& cfg;
    
    void printBlockInfo(BasicBlock* block);
    void delete_block(BasicBlock* block);

public:
    Elim_Unreach_Code(ControlFlowGraph& cfg);

    void run();
};

#endif