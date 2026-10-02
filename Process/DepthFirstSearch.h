#ifndef DEPTH_FIRST_SEARCH_H
#define DEPTH_FIRST_SEARCH_H

#include "BasicBlock.h"
#include "ControlFlowGraph.h"
#include "ExtendedBasicBlock.h"

#include <vector>
#include <map>
#include <set>

class DepthFirstSearch {
private:
    std::set<BasicBlock*> visited;

    std::map<BasicBlock*, int> pre;
    std::map<BasicBlock*, int> post;

    int preCounter;
    int postCounter;

    std::vector<BasicBlock*> preorder;
    std::vector<BasicBlock*> postorder;
    std::vector<BasicBlock*> reversePostorder;

    void dfs(BasicBlock* block);

    void dfsEBB(BasicBlock* block,const std::set<BasicBlock*>& ebbBlocks);

public:
    DepthFirstSearch();

    void runOverCFG(ControlFlowGraph& cfg);

    void runReachability(ControlFlowGraph& cfg);

    void runOverEBB(const ExtendedBasicBlock& ebb);

    const std::vector<BasicBlock*>& getPreorder() const;
    const std::vector<BasicBlock*>& getPostorder() const;
    const std::vector<BasicBlock*>& getReversePostorder() const;

    int getPre(BasicBlock* block) const;
    int getPost(BasicBlock* block) const;
};

#endif