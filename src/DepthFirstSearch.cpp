#include "DepthFirstSearch.h"

DepthFirstSearch::DepthFirstSearch(): preCounter(0),postCounter(0) {}

void DepthFirstSearch::dfs(BasicBlock* block) {

    if (block == nullptr){
        return;
    }

    if (visited.count(block)){
        return;
    }

    visited.insert(block);
    
    pre[block] = preCounter++;
    preorder.push_back(block);

    for (BasicBlock* successor : block->getSuccessors()) {
        if (!visited.count(successor)) {
            dfs(successor);
        }
    }

    post[block] = postCounter++;
    postorder.push_back(block);
}


void DepthFirstSearch::runOverCFG(ControlFlowGraph& cfg) {

    visited.clear();

    pre.clear();
    post.clear();

    preorder.clear();
    postorder.clear();
    reversePostorder.clear();

    preCounter = 0;
    postCounter = 0;

    const std::vector<BasicBlock*>& blocks = cfg.getBlocks();

    if (blocks.empty()){
        return;
    }

    BasicBlock* entry = cfg.getEntry();

    dfs(entry);

    // Everything finished so far was reached from the entry.
    size_t reachableCount = postorder.size();

    for (BasicBlock* block : blocks) {
        if (!visited.count(block)) {
            dfs(block);
        }
    }

    // Reachable blocks first (entry is first), then the unreachable ones,
    // each group in reverse postorder.
    reversePostorder.assign(postorder.rend() - reachableCount, postorder.rend());
    reversePostorder.insert(reversePostorder.end(),postorder.rbegin(), postorder.rend() - reachableCount);
}

void DepthFirstSearch::runReachability(ControlFlowGraph& cfg) {

    visited.clear();

    pre.clear();
    post.clear();

    preorder.clear();
    postorder.clear();
    reversePostorder.clear();

    preCounter = 0;
    postCounter = 0;

    const std::vector<BasicBlock*>& blocks = cfg.getBlocks();

    if (blocks.empty()) {
        return;
    }

    BasicBlock* entry = cfg.getEntry();

    dfs(entry);

    reversePostorder.assign(postorder.rbegin(), postorder.rend());
}

void DepthFirstSearch::dfsEBB(BasicBlock* block, const BlockSet& ebbBlocks) {

    if (block == nullptr) {
        return;
    }

    if (!ebbBlocks.count(block)) {
        return;
    }

    if (visited.count(block)) {
        return;
    }

    visited.insert(block);

    preorder.push_back(block);
    pre[block] = preCounter++;

    for (BasicBlock* successor : block->getSuccessors()) {
        if (ebbBlocks.count(successor) && !visited.count(successor)) {
            dfsEBB(successor, ebbBlocks);
        }
    }

    post[block] = postCounter++;
    postorder.push_back(block);
}

void DepthFirstSearch::runOverEBB(const ExtendedBasicBlock& ebb) {

    visited.clear();

    preorder.clear();
    postorder.clear();
    reversePostorder.clear();

    pre.clear();
    post.clear();

    preCounter = 0;
    postCounter = 0;

    BasicBlock* leader = ebb.getLeader();

    if (leader == nullptr){
        return;
    }

    const BlockSet& ebbBlocks = ebb.getBlocks();
    dfsEBB(leader, ebbBlocks);
    
    reversePostorder.assign(postorder.rbegin(), postorder.rend());
}

const std::vector<BasicBlock*>& DepthFirstSearch::getPreorder() const {
    return preorder;
}


const std::vector<BasicBlock*>& DepthFirstSearch::getPostorder() const {
    return postorder;
}


const std::vector<BasicBlock*>& DepthFirstSearch::getReversePostorder() const {
    return reversePostorder;
}


int DepthFirstSearch::getPre(BasicBlock* block) const {
    auto it = pre.find(block);
    if (it == pre.end()){
        return -1;
    }
    return it->second;
}


int DepthFirstSearch::getPost(BasicBlock* block) const {
    auto it = post.find(block);
    if (it == post.end()){
        return -1;
    }
    return it->second;
}