#include <algorithm>
#include <exception>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/BasicBlock.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/DepthFirstSearch.h"
#include "../../src/ExtendedBasicBlock.h"
#include "../../src/ExtendedBasicBlockBuilder.h"
#include "../../src/AssemblyLines/Label.h"

static int failures = 0;

static void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        ++failures;
    }
}

static std::string blockName(const BasicBlock* block) {
    std::string name = "B" + std::to_string(block->getId());

    if (!block->getLabels().empty()) {
        name += " (" + block->getLabels().front()->getName() + ")";
    }

    return name;
}

static void printOrder(const std::string& title, const std::vector<BasicBlock*>& order) {
    std::cout << title << ": ";

    for (const BasicBlock* block : order) {
        std::cout << 'B' << block->getId() << ' ';
    }

    std::cout << '\n';
}

// Blocks reachable from the entry, found without using DepthFirstSearch.
static std::set<BasicBlock*> reachableFromEntry(ControlFlowGraph& cfg) {
    std::set<BasicBlock*> seen;
    std::vector<BasicBlock*> worklist;

    if (cfg.getEntry() != nullptr) {
        seen.insert(cfg.getEntry());
        worklist.push_back(cfg.getEntry());
    }

    while (!worklist.empty()) {
        BasicBlock* current = worklist.back();
        worklist.pop_back();

        for (BasicBlock* successor : current->getSuccessors()) {
            if (seen.insert(successor).second) {
                worklist.push_back(successor);
            }
        }
    }

    return seen;
}

// pre[i] / post[i] must be the position of the block in the matching order.
static void checkNumbering(const DepthFirstSearch& dfs, const std::string& tag) {
    const auto& preorder = dfs.getPreorder();
    const auto& postorder = dfs.getPostorder();

    check(preorder.size() == postorder.size(), tag + ": preorder and postorder differ in size");

    for (size_t i = 0; i < preorder.size(); ++i) {
        check(dfs.getPre(preorder[i]) == static_cast<int>(i),
              tag + ": getPre(" + blockName(preorder[i]) + ") is not its preorder position");
    }

    for (size_t i = 0; i < postorder.size(); ++i) {
        check(dfs.getPost(postorder[i]) == static_cast<int>(i),
              tag + ": getPost(" + blockName(postorder[i]) + ") is not its postorder position");
    }
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_DFS/Assembly_DFS.s";
    const std::string filePath = (argc > 1) ? argv[1] : defaultPath;

    try {
        std::cout << "Input assembly: " << filePath << '\n';

        // 1. Parse -> basic blocks -> CFG.
        Parser parser;
        parser.parse(filePath);

        BasicBlockBuilder blockBuilder(parser.getLines());
        blockBuilder.build();

        ControlFlowGraph cfg(blockBuilder.getBlocks());
        cfg.build();

        const std::vector<BasicBlock*>& blocks = cfg.getBlocks();
        const std::set<BasicBlock*> reachable = reachableFromEntry(cfg);

        std::cout << "\n========== DFS TEST ==========\n";
        std::cout << "Basic blocks: " << blocks.size() << '\n';
        std::cout << "Entry block:  B" << cfg.getEntry()->getId() << '\n';
        std::cout << "Reachable:    " << reachable.size() << " blocks\n";

        // ------------------------------------------------------------
        // 2. DFS over the whole CFG (unreachable blocks are visited last).
        // ------------------------------------------------------------
        DepthFirstSearch dfs;
        dfs.runOverCFG(cfg);

        std::cout << "\n---------- runOverCFG ----------\n";
        printOrder("Preorder         ", dfs.getPreorder());
        printOrder("Postorder        ", dfs.getPostorder());
        printOrder("Reverse postorder", dfs.getReversePostorder());

        std::cout << "\nBlock                              pre  post  reachable\n";
        for (const BasicBlock* block : blocks) {
            std::cout << std::left << std::setw(34) << blockName(block) << std::right
                      << std::setw(4) << dfs.getPre(const_cast<BasicBlock*>(block))
                      << std::setw(6) << dfs.getPost(const_cast<BasicBlock*>(block))
                      << "  " << (reachable.count(const_cast<BasicBlock*>(block)) ? "yes" : "NO") << '\n';
        }

        // Classify every edge with the pre/post numbers.
        std::cout << "\nEdges:\n";
        for (BasicBlock* from : blocks) {
            for (BasicBlock* to : from->getSuccessors()) {
                const int preFrom = dfs.getPre(from), postFrom = dfs.getPost(from);
                const int preTo = dfs.getPre(to), postTo = dfs.getPost(to);

                std::string kind;
                if (from == to || (preTo <= preFrom && postTo > postFrom)) {
                    kind = "back";                       // self-loop, or target is an ancestor
                } else if (preTo > preFrom && postTo < postFrom) {
                    kind = "tree/forward";               // target is a descendant
                } else if (preTo < preFrom && postTo < postFrom) {
                    kind = "cross";                      // target finished earlier
                } else {
                    kind = "IMPOSSIBLE";
                }

                std::cout << "  B" << from->getId() << " -> B" << to->getId() << "   " << kind << '\n';

                check(kind != "IMPOSSIBLE",
                      "edge B" + std::to_string(from->getId()) + " -> B" + std::to_string(to->getId()) +
                      " has intervals that cross (not a valid DFS numbering)");
            }
        }

        // --- checks for runOverCFG ---
        const auto& rpo = dfs.getReversePostorder();

        check(dfs.getPreorder().size() == blocks.size(), "runOverCFG: preorder must contain every block");
        check(dfs.getPostorder().size() == blocks.size(), "runOverCFG: postorder must contain every block");
        check(rpo.size() == blocks.size(), "runOverCFG: reverse postorder must contain every block");
        check(!dfs.getPreorder().empty() && dfs.getPreorder().front() == cfg.getEntry(), "runOverCFG: preorder must start at the entry");
        check(!rpo.empty() && rpo.front() == cfg.getEntry(), "runOverCFG: reverse postorder must start at the entry");
        checkNumbering(dfs, "runOverCFG");

        // Reachable blocks come first in reverse postorder, unreachable ones after.
        for (size_t i = 0; i < rpo.size(); ++i) {
            const bool shouldBeReachable = i < reachable.size();
            check(reachable.count(rpo[i]) == (shouldBeReachable ? 1u : 0u),
                  "runOverCFG: reverse postorder must list reachable blocks first (position " + std::to_string(i) + ")");
        }

        // For every edge that is not a back edge, the source comes before the target in RPO.
        std::map<const BasicBlock*, int> rpoIndex;
        for (size_t i = 0; i < rpo.size(); ++i) {
            rpoIndex[rpo[i]] = static_cast<int>(i);
        }

        for (BasicBlock* from : blocks) {
            if (!reachable.count(from)) {
                continue;
            }

            for (BasicBlock* to : from->getSuccessors()) {
                const bool back = (from == to) ||
                                  (dfs.getPre(to) <= dfs.getPre(from) && dfs.getPost(to) > dfs.getPost(from));

                if (!back) {
                    check(rpoIndex[from] < rpoIndex[to],
                          "runOverCFG: RPO must put B" + std::to_string(from->getId()) +
                          " before B" + std::to_string(to->getId()));
                }
            }
        }

        // ------------------------------------------------------------
        // 3. DFS from the entry only.
        // ------------------------------------------------------------
        DepthFirstSearch reach;
        reach.runReachability(cfg);

        std::cout << "\n------- runReachability --------\n";
        printOrder("Preorder         ", reach.getPreorder());
        printOrder("Postorder        ", reach.getPostorder());
        printOrder("Reverse postorder", reach.getReversePostorder());

        std::set<BasicBlock*> visitedByReach(reach.getPreorder().begin(), reach.getPreorder().end());

        check(visitedByReach == reachable, "runReachability: visited set must equal the reachable set");
        check(reach.getReversePostorder().size() == reachable.size(), "runReachability: wrong reverse postorder size");
        checkNumbering(reach, "runReachability");

        for (const BasicBlock* block : blocks) {
            if (!reachable.count(const_cast<BasicBlock*>(block))) {
                check(reach.getPre(const_cast<BasicBlock*>(block)) == -1,
                      "runReachability: unreachable " + blockName(block) + " must have pre = -1");
            }
        }

        // runOverCFG and runReachability agree on the reachable part.
        std::vector<BasicBlock*> rpoReachablePart(rpo.begin(), rpo.begin() + std::min(rpo.size(), reachable.size()));
        check(rpoReachablePart == reach.getReversePostorder(),
              "the reachable part of runOverCFG's reverse postorder must equal runReachability's");

        // ------------------------------------------------------------
        // 4. DFS inside each extended basic block.
        // ------------------------------------------------------------
        ExtendedBasicBlockBuilder ebbBuilder;
        ebbBuilder.build(cfg);

        std::cout << "\n---------- runOverEBB ----------\n";

        int ebbNumber = 0;

        for (const ExtendedBasicBlock& ebb : ebbBuilder.getEBBs()) {
            DepthFirstSearch ebbDfs;
            ebbDfs.runOverEBB(ebb);

            std::cout << "EBB " << ebbNumber << " (leader " << blockName(ebb.getLeader()) << ")\n";
            printOrder("  Preorder         ", ebbDfs.getPreorder());
            printOrder("  Postorder        ", ebbDfs.getPostorder());
            printOrder("  Reverse postorder", ebbDfs.getReversePostorder());

            const std::string tag = "EBB " + std::to_string(ebbNumber);

            check(!ebbDfs.getPreorder().empty() && ebbDfs.getPreorder().front() == ebb.getLeader(),
                  tag + ": preorder must start at the leader");
            check(!ebbDfs.getReversePostorder().empty() && ebbDfs.getReversePostorder().front() == ebb.getLeader(),
                  tag + ": reverse postorder must start at the leader");

            std::set<BasicBlock*> visitedInEbb(ebbDfs.getPreorder().begin(), ebbDfs.getPreorder().end());
            const std::set<BasicBlock*> ebbBlocks(ebb.getBlocks().begin(), ebb.getBlocks().end());

            check(visitedInEbb == ebbBlocks, tag + ": DFS must visit exactly the blocks of the EBB");
            checkNumbering(ebbDfs, tag);

            // A block outside the EBB must never get a number.
            for (const BasicBlock* block : blocks) {
                if (!ebbBlocks.count(const_cast<BasicBlock*>(block))) {
                    check(ebbDfs.getPre(const_cast<BasicBlock*>(block)) == -1,
                          tag + ": " + blockName(block) + " is outside the EBB but was visited");
                }
            }

            ++ebbNumber;
        }

        std::cout << '\n';

        if (failures == 0) {
            std::cout << "All DFS checks passed.\n";
        } else {
            std::cerr << failures << " DFS check(s) failed.\n";
        }

        std::cout << "\n====== DFS TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "DFS test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
