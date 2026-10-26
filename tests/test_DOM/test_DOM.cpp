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
#include "../../src/Dominance.h"
#include "../../src/DominanceBuilder.h"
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

static std::string idList(const std::set<int>& ids) {
    if (ids.empty()) {
        return "-";
    }

    std::string text;
    for (int id : ids) {
        text += "B" + std::to_string(id) + " ";
    }
    return text;
}

// ---------------------------------------------------------------------------
// Oracle: dominance computed straight from the definition, with no data-flow
// iteration. A dominates B  <=>  A == B, or B cannot be reached from the entry
// once A is removed from the graph.
// ---------------------------------------------------------------------------
static std::set<int> reachableWithout(const BasicBlock* entry, const BasicBlock* removed) {
    std::set<int> seen;
    std::vector<const BasicBlock*> worklist;

    if (entry == removed) {
        return seen;
    }

    seen.insert(entry->getId());
    worklist.push_back(entry);

    while (!worklist.empty()) {
        const BasicBlock* current = worklist.back();
        worklist.pop_back();

        for (const BasicBlock* successor : current->getSuccessors()) {
            if (successor == removed) {
                continue;
            }
            if (seen.insert(successor->getId()).second) {
                worklist.push_back(successor);
            }
        }
    }

    return seen;
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_DOM/Assembly_DOM.s";
    const bool usingDefault = (argc <= 1);
    const std::string filePath = usingDefault ? defaultPath : argv[1];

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
        BasicBlock* entry = cfg.getEntry();

        // 2. Dominance computation (the code being tested).
        DominanceBuilder dominanceBuilder(cfg);
        dominanceBuilder.build();

        const std::vector<Dominance*>& dominances = dominanceBuilder.getDominances();

        std::map<int, BasicBlock*> byId;
        std::map<int, const Dominance*> domOf;

        for (BasicBlock* block : blocks) {
            byId[block->getId()] = block;
        }
        for (const Dominance* dominance : dominances) {
            domOf[dominance->getBlock()->getId()] = dominance;
        }

        // 3. Oracle.
        const std::set<int> reachable = reachableWithout(entry, nullptr);

        std::map<int, std::set<int>> oracleDom;   // block -> its dominators
        for (int b : reachable) {
            oracleDom[b].insert(b);
        }
        for (int a : reachable) {
            const std::set<int> without = reachableWithout(entry, byId[a]);

            for (int b : reachable) {
                if (a != b && without.count(b) == 0) {
                    oracleDom[b].insert(a);        // removing A cuts B off: A dominates B
                }
            }
        }

        std::map<int, int> oracleIdom;            // -1 = none
        for (int b : reachable) {
            oracleIdom[b] = -1;

            // idom = the strict dominator that every other strict dominator also dominates.
            for (int s : oracleDom[b]) {
                if (s == b) {
                    continue;
                }

                bool closest = true;
                for (int t : oracleDom[b]) {
                    if (t != b && t != s && oracleDom[s].count(t) == 0) {
                        closest = false;
                    }
                }

                if (closest) {
                    oracleIdom[b] = s;
                }
            }
        }

        std::cout << "\n========== DOMINANCE TEST ==========\n";
        std::cout << "Basic blocks: " << blocks.size() << '\n';
        std::cout << "Entry block:  B" << entry->getId() << '\n';
        std::cout << "Reachable:    " << reachable.size() << " blocks\n";

        check(dominances.size() == blocks.size(),
              "one Dominance object per block expected");

        // 4. Print every block.
        std::cout << "\nBlock                              idom   dominators\n";

        for (const BasicBlock* block : blocks) {
            const Dominance* d = domOf[block->getId()];

            std::set<int> doms;
            for (const BasicBlock* dominator : d->getDominators()) {
                doms.insert(dominator->getId());
            }

            const std::string idom =
                d->getIdom() ? "B" + std::to_string(d->getIdom()->getId()) : "-";

            std::cout << std::left << std::setw(34) << blockName(block) << std::right
                      << std::setw(5) << idom << "   " << idList(doms);

            if (!reachable.count(block->getId())) {
                std::cout << " (unreachable)";
            }

            std::cout << '\n';
        }

        // 5. Compare with the oracle.
        for (const BasicBlock* block : blocks) {
            const int id = block->getId();
            const Dominance* d = domOf[id];

            std::set<int> actual;
            for (const BasicBlock* dominator : d->getDominators()) {
                actual.insert(dominator->getId());
            }

            if (reachable.count(id)) {
                check(actual == oracleDom[id],
                      blockName(block) + ": dominator set is " + idList(actual) +
                      "but the definition gives " + idList(oracleDom[id]));

                const int idomId = d->getIdom() ? d->getIdom()->getId() : -1;
                check(idomId == oracleIdom[id],
                      blockName(block) + ": idom is B" + std::to_string(idomId) +
                      " but the definition gives B" + std::to_string(oracleIdom[id]));
            } else {
                // Documented behaviour: unreachable blocks have no dominators and no idom.
                check(actual.empty(), blockName(block) + ": unreachable block must have no dominators");
                check(d->getIdom() == nullptr, blockName(block) + ": unreachable block must have no idom");
            }
        }

        // 6. Properties every correct dominator relation has.
        check(domOf[entry->getId()]->getDominators().size() == 1 &&
              domOf[entry->getId()]->getDominators().count(entry) == 1,
              "the entry must be dominated only by itself");
        check(domOf[entry->getId()]->getIdom() == nullptr, "the entry must have no idom");

        for (int b : reachable) {
            const BlockSet& dom = domOf[b]->getDominators();

            check(dom.count(byId[b]) == 1, "B" + std::to_string(b) + " must dominate itself");
            check(dom.count(entry) == 1, "the entry must dominate B" + std::to_string(b));

            for (const BasicBlock* a : dom) {
                const BlockSet& domA = domOf[a->getId()]->getDominators();

                // Antisymmetry: A dom B and B dom A only when they are the same block.
                if (a != byId[b]) {
                    check(domA.count(byId[b]) == 0,
                          "B" + std::to_string(a->getId()) + " and B" + std::to_string(b) +
                          " dominate each other");
                }

                // Transitivity: whoever dominates A also dominates B.
                for (const BasicBlock* t : domA) {
                    check(dom.count(const_cast<BasicBlock*>(t)) == 1,
                          "dominance is not transitive: B" + std::to_string(t->getId()) +
                          " dom B" + std::to_string(a->getId()) + " dom B" + std::to_string(b));
                }
            }

            // The idom is a strict dominator, and every other strict dominator dominates it.
            if (b != entry->getId()) {
                const BasicBlock* idom = domOf[b]->getIdom();
                check(idom != nullptr && idom != byId[b] && dom.count(const_cast<BasicBlock*>(idom)) == 1,
                      "B" + std::to_string(b) + ": idom must be a strict dominator");
            }
        }

        // 7. The dominator tree (idom links).
        std::map<int, std::vector<int>> children;
        for (int b : reachable) {
            if (domOf[b]->getIdom()) {
                children[domOf[b]->getIdom()->getId()].push_back(b);
            }
        }

        std::cout << "\nDominator tree:\n";

        std::set<int> inTree;
        std::vector<std::pair<int, int>> stack;     // (block, depth)
        stack.push_back({entry->getId(), 0});

        while (!stack.empty()) {
            const std::pair<int, int> top = stack.back();
            stack.pop_back();

            inTree.insert(top.first);
            std::cout << "  " << std::string(top.second * 2, ' ') << blockName(byId[top.first]) << '\n';

            std::vector<int>& kids = children[top.first];
            for (auto it = kids.rbegin(); it != kids.rend(); ++it) {
                stack.push_back({*it, top.second + 1});
            }
        }

        check(inTree == reachable, "the dominator tree must contain exactly the reachable blocks");

        // 8. Back edges: u -> v where v dominates u. Compare with the DFS view.
        DepthFirstSearch dfs;
        dfs.runReachability(cfg);

        std::cout << "\nEdges to a dominating block (back edges):\n";

        int backEdges = 0;
        int retreatingOnly = 0;

        for (int u : reachable) {
            for (const BasicBlock* successor : byId[u]->getSuccessors()) {
                const int v = successor->getId();

                const bool dominates = oracleDom[u].count(v) == 1;
                // A self-loop (u == v) counts as retreating: both ends have the same numbers.
                const bool retreating = (u == v) ||
                                        (dfs.getPre(byId[v]) <= dfs.getPre(byId[u]) &&
                                         dfs.getPost(byId[v]) > dfs.getPost(byId[u]));

                if (dominates) {
                    ++backEdges;
                    std::cout << "  B" << u << " -> B" << v << '\n';
                    check(retreating, "B" + std::to_string(u) + " -> B" + std::to_string(v) +
                          ": an edge to a dominator must be a DFS back edge");
                } else if (retreating) {
                    ++retreatingOnly;
                }
            }
        }

        std::cout << "Back edges: " << backEdges << '\n';
        std::cout << "DFS retreating edges whose target does NOT dominate the source "
                     "(irreducible control flow): " << retreatingOnly << '\n';

        // 9. Fixed expected result for the default input.
        if (usingDefault) {
            const std::map<int, int> expectedIdom = {
                {0, -1}, {1, 0}, {2, 0}, {3, 0}, {4, 3}, {5, 4}, {6, 5}, {7, 6}, {8, 5},
                {9, 4}, {10, 4}, {11, 10}, {12, 11}, {13, 12}, {14, 11}, {15, 11},
                {16, 21}, {17, 21}, {21, 15}, {22, 21}, {23, 21}
            };
            const std::set<int> expectedUnreachable = {18, 19, 20};

            std::set<int> unreachable;
            for (const BasicBlock* block : blocks) {
                if (!reachable.count(block->getId())) {
                    unreachable.insert(block->getId());
                }
            }

            check(unreachable == expectedUnreachable, "unreachable blocks must be B18 B19 B20");
            check(backEdges == 2, "expected 2 back edges (B7 -> B4 and B16 -> B21)");
            check(retreatingOnly == 1, "expected 1 retreating edge that is not a back edge (B12 -> B14)");

            for (const auto& entryPair : expectedIdom) {
                const Dominance* d = domOf[entryPair.first];
                const int actual = d->getIdom() ? d->getIdom()->getId() : -1;

                check(actual == entryPair.second,
                      "B" + std::to_string(entryPair.first) + ": expected idom B" +
                      std::to_string(entryPair.second) + " but got B" + std::to_string(actual));
            }

            std::cout << "\nExpected idom table checked for the default input.\n";
        }

        std::cout << '\n';

        if (failures == 0) {
            std::cout << "All dominance checks passed.\n";
        } else {
            std::cerr << failures << " dominance check(s) failed.\n";
        }

        std::cout << "\n====== DOMINANCE TEST COMPLETED ======\n";
    } catch (const std::exception& e) {
        std::cerr << "Dominance test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
