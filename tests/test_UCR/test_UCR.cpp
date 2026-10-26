#include <algorithm>
#include <cctype>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "../../src/Parser.h"
#include "../../src/BasicBlockBuilder.h"
#include "../../src/BasicBlock.h"
#include "../../src/ControlFlowGraph.h"
#include "../../src/Elim_Unreach_Code.h"
#include "../../src/AssemblyWriter.h"
#include "../../src/AssemblyLines/Directive.h"
#include "../../src/AssemblyLines/Instruction.h"
#include "../../src/AssemblyLines/Label.h"

static int failures = 0;
static int warnings = 0;

static void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        ++failures;
    }
}

static void warn(const std::string& message) {
    std::cout << "WARNING: " << message << '\n';
    ++warnings;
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

static std::vector<std::string> tokens(const std::string& text) {
    std::vector<std::string> result;
    std::string current;

    for (char c : text) {
        if (c == ',' || c == '(' || c == ')' || std::isspace(static_cast<unsigned char>(c))) {
            if (!current.empty()) {
                result.push_back(current);
                current.clear();
            }
        } else {
            current += c;
        }
    }

    if (!current.empty()) {
        result.push_back(current);
    }

    return result;
}

// Blocks reachable from the entry along the CFG edges (plain graph search).
static std::set<const BasicBlock*> plainReachable(const BasicBlock* entry) {
    std::set<const BasicBlock*> seen;
    std::vector<const BasicBlock*> worklist;

    if (entry != nullptr) {
        seen.insert(entry);
        worklist.push_back(entry);
    }

    while (!worklist.empty()) {
        const BasicBlock* current = worklist.back();
        worklist.pop_back();

        for (const BasicBlock* successor : current->getSuccessors()) {
            if (seen.insert(successor).second) {
                worklist.push_back(successor);
            }
        }
    }

    return seen;
}

static bool isRealReturn(const Instruction* last) {
    const std::string& m = last->getMnemonic();
    return last->getIsReturn() && m != "ecall" && m != "ebreak" && m != "c.ebreak";
}

// A more precise reachability than the CFG's own edges give: a "ret -> return site"
// edge only counts when the call block that owns that return site is itself reachable.
static std::set<const BasicBlock*> preciseReachable(const std::vector<BasicBlock*>& order,
                                                    const BasicBlock* entry) {
    std::map<const BasicBlock*, const BasicBlock*> callOwnerOfReturnSite;

    for (size_t i = 1; i < order.size(); ++i) {
        const std::vector<Instruction*>& previous = order[i - 1]->getInstructions();

        if (!previous.empty() && previous.back()->getIsCall()) {
            callOwnerOfReturnSite[order[i]] = order[i - 1];
        }
    }

    std::set<const BasicBlock*> seen;
    seen.insert(entry);

    bool changed = true;
    while (changed) {
        changed = false;

        const std::set<const BasicBlock*> snapshot = seen;
        for (const BasicBlock* u : snapshot) {
            const std::vector<Instruction*>& ins = u->getInstructions();
            const bool returns = !ins.empty() && isRealReturn(ins.back());

            for (const BasicBlock* v : u->getSuccessors()) {
                if (seen.count(v)) {
                    continue;
                }

                if (returns) {
                    auto owner = callOwnerOfReturnSite.find(v);
                    if (owner != callOwnerOfReturnSite.end() && snapshot.count(owner->second) == 0) {
                        continue;       // the call that would return here is itself dead
                    }
                }

                seen.insert(v);
                changed = true;
            }
        }
    }

    return seen;
}

struct Snapshot {
    std::vector<BasicBlock*> order;
    std::map<const BasicBlock*, std::vector<Instruction*>> instructions;
    std::map<const BasicBlock*, std::vector<Label*>> labels;
    std::map<const BasicBlock*, std::vector<BasicBlock*>> preds;
    std::map<const BasicBlock*, std::vector<BasicBlock*>> succs;
};

static Snapshot takeSnapshot(const std::vector<BasicBlock*>& blocks) {
    Snapshot s;
    s.order = blocks;

    for (const BasicBlock* block : blocks) {
        s.instructions[block] = block->getInstructions();
        s.labels[block] = block->getLabels();
        s.preds[block] = block->getPredecessors();
        s.succs[block] = block->getSuccessors();
    }

    return s;
}

int main(int argc, char* argv[]) {
    const std::string defaultPath = "tests/test_UCR/Assembly_UCR.s";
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

        BasicBlock* entry = cfg.getEntry();
        const Snapshot before = takeSnapshot(cfg.getBlocks());

        // What the pass SHOULD remove: blocks the entry cannot reach.
        const std::set<const BasicBlock*> reachable = plainReachable(entry);

        std::set<int> expectedRemoved;
        for (const BasicBlock* block : before.order) {
            if (!reachable.count(block)) {
                expectedRemoved.insert(block->getId());
            }
        }

        // Every label name and every symbol the ORIGINAL program refers to.
        std::set<std::string> originalLabels;
        for (const AssemblyLine* line : parser.getLines()) {
            if (const Label* label = dynamic_cast<const Label*>(line)) {
                originalLabels.insert(label->getName());
            }
        }

        std::cout << "\n========== UNREACHABLE CODE REMOVAL TEST ==========\n";
        std::cout << "Basic blocks:        " << before.order.size() << '\n';
        std::cout << "Entry block:         B" << entry->getId() << '\n';
        std::cout << "Reachable blocks:    " << reachable.size() << '\n';
        std::cout << "Unreachable blocks:  " << idList(expectedRemoved) << '\n';

        // 2. Run the pass, capturing what it prints.
        std::ostringstream captured;
        std::streambuf* oldBuffer = std::cout.rdbuf(captured.rdbuf());

        Elim_Unreach_Code(cfg).run();

        std::cout.rdbuf(oldBuffer);

        // The ids the pass reported as removed.
        std::set<int> reported;
        {
            std::istringstream in(captured.str());
            std::string line;
            while (std::getline(in, line)) {
                if (line.rfind("Block ID:", 0) == 0) {
                    reported.insert(std::stoi(line.substr(9)));
                }
            }
        }

        const std::vector<BasicBlock*> after = cfg.getBlocks();
        std::set<const BasicBlock*> afterSet(after.begin(), after.end());

        std::set<int> removed;
        for (const BasicBlock* block : before.order) {
            if (!afterSet.count(block)) {
                removed.insert(block->getId());
            }
        }

        std::cout << "\n---------- after the pass ----------\n";
        std::cout << "Removed blocks:      " << idList(removed) << '\n';
        std::cout << "Remaining blocks:    " << after.size() << '\n';

        // 3. The set of removed blocks is exactly the unreachable set.
        check(removed == expectedRemoved,
              "removed blocks are " + idList(removed) + "but the unreachable blocks are " + idList(expectedRemoved));
        check(reported == removed,
              "the pass reported " + idList(reported) + "but removed " + idList(removed));
        check(cfg.getEntry() == entry && afterSet.count(entry) == 1, "the entry block must never be removed");

        // 4. Remaining blocks keep their order, instructions, labels and successors.
        std::vector<BasicBlock*> expectedOrder;
        for (BasicBlock* block : before.order) {
            if (reachable.count(block)) {
                expectedOrder.push_back(block);
            }
        }
        check(after == expectedOrder, "remaining blocks must keep their original order");

        for (const BasicBlock* block : after) {
            check(block->getInstructions() == before.instructions.at(block),
                  blockName(block) + ": instructions must not change");
            check(block->getLabels() == before.labels.at(block),
                  blockName(block) + ": labels must not change");
            check(block->getSuccessors() == before.succs.at(block),
                  blockName(block) + ": successors must not change");

            // Predecessors: the same list minus the removed blocks.
            std::vector<BasicBlock*> expectedPreds;
            for (BasicBlock* predecessor : before.preds.at(block)) {
                if (afterSet.count(predecessor)) {
                    expectedPreds.push_back(predecessor);
                }
            }
            check(block->getPredecessors() == expectedPreds,
                  blockName(block) + ": predecessors must be the old ones minus the removed blocks");

            // Nothing may still point at a removed block.
            for (const BasicBlock* p : block->getPredecessors()) {
                check(afterSet.count(p) == 1, blockName(block) + ": has a removed predecessor");
            }
            for (const BasicBlock* s : block->getSuccessors()) {
                check(afterSet.count(s) == 1, blockName(block) + ": has a removed successor");
            }
        }

        // 5. Removed blocks are fully unlinked.
        for (const BasicBlock* block : before.order) {
            if (!afterSet.count(block)) {
                check(block->getPredecessors().empty() && block->getSuccessors().empty(),
                      "removed " + blockName(block) + " must have no edges left");
            }
        }

        // 6. Everything left is reachable.
        const std::set<const BasicBlock*> reachableAfter = plainReachable(entry);
        check(reachableAfter.size() == after.size(), "every remaining block must be reachable from the entry");

        // 8. Precision: a block kept only because of a return edge from a DEAD call site.
        const std::set<const BasicBlock*> precise = preciseReachable(before.order, entry);
        int imprecise = 0;

        for (const BasicBlock* block : after) {
            if (!precise.count(block)) {
                ++imprecise;
                warn(blockName(block) + " was kept only because a function it can return from "
                     "is also called from dead code (the CFG links every ret to every call site)");
            }
        }

        // 7. Running the pass again changes nothing, and rebuilding the edges gives the same graph.
        {
            std::ostringstream sink;
            std::streambuf* saved = std::cout.rdbuf(sink.rdbuf());
            Elim_Unreach_Code(cfg).run();
            std::cout.rdbuf(saved);
        }
        check(cfg.getBlocks() == after, "a second run must not remove anything");

        std::map<const BasicBlock*, std::pair<std::vector<BasicBlock*>, std::vector<BasicBlock*>>> edgesBefore;
        for (const BasicBlock* block : after) {
            edgesBefore[block] = {block->getPredecessors(), block->getSuccessors()};
        }

        cfg.rebuild();

        for (const BasicBlock* block : after) {
            const bool same = edgesBefore[block].first == block->getPredecessors() &&
                              edgesBefore[block].second == block->getSuccessors();
            if (imprecise > 0 && !same) {
                warn(blockName(block) + ": edges change when the CFG is rebuilt (consequence of the imprecise return edges)");
            } else {
                check(same, blockName(block) + ": rebuilding the CFG must give the same edges");
            }
        }

        // 9. End to end: write the program, read it back, check the text.
        const std::filesystem::path outPath =
            std::filesystem::temp_directory_path() / "ucr_test_output.s";

        AssemblyWriter::Options writerOptions;
        writerOptions.header = "# Optimized by Assembly-Optimizer";
        AssemblyWriter writer(parser, cfg, writerOptions);

        std::string writeError;
        check(writer.writeToFile(outPath.string(), &writeError), "could not write the output: " + writeError);

        Parser outParser;
        outParser.parse(outPath.string());

        BasicBlockBuilder outBuilder(outParser.getLines());
        outBuilder.build();

        ControlFlowGraph outCfg(outBuilder.getBlocks());
        outCfg.build();

        size_t expectedInstructions = 0;
        for (const BasicBlock* block : after) {
            expectedInstructions += block->getInstructions().size();
        }

        size_t outInstructions = 0;
        std::set<std::string> outLabels;
        for (const AssemblyLine* line : outParser.getLines()) {
            if (dynamic_cast<const Instruction*>(line) != nullptr) {
                ++outInstructions;
            }
            if (const Label* label = dynamic_cast<const Label*>(line)) {
                outLabels.insert(label->getName());
            }
        }

        std::cout << "\n---------- written program ----------\n";
        std::cout << "Output file:         " << outPath.string() << '\n';
        std::cout << "Instructions:        " << outInstructions << " (expected " << expectedInstructions << ")\n";
        std::cout << "Basic blocks:        " << outCfg.getBlocks().size() << '\n';

        check(outInstructions == expectedInstructions,
              "the written program has " + std::to_string(outInstructions) + " instructions, expected " +
              std::to_string(expectedInstructions));

        // Labels: every remaining block's label is written, every removed block's label is gone.
        for (const BasicBlock* block : after) {
            for (const Label* label : block->getLabels()) {
                check(outLabels.count(label->getName()) == 1,
                      "label " + label->getName() + " of " + blockName(block) + " is missing from the output");
            }
        }
        for (const BasicBlock* block : before.order) {
            if (!afterSet.count(block)) {
                for (const Label* label : block->getLabels()) {
                    check(outLabels.count(label->getName()) == 0,
                          "label " + label->getName() + " of removed " + blockName(block) +
                          " is still in the output");
                }
            }
        }

        // The written program has no unreachable block left (a second run would remove nothing).
        int outUnreachable = 0;
        {
            const std::set<const BasicBlock*> outReach = plainReachable(outCfg.getEntry());
            for (const BasicBlock* block : outCfg.getBlocks()) {
                if (!outReach.count(block)) {
                    ++outUnreachable;
                }
            }
        }
        std::cout << "Unreachable blocks left in the output: " << outUnreachable << '\n';

        if (outUnreachable > 0) {
            if (imprecise > 0) {
                warn("the written program still contains " + std::to_string(outUnreachable) +
                     " unreachable block(s); a second run of the pass would remove them");
            } else {
                check(false, "the written program still contains " + std::to_string(outUnreachable) +
                             " unreachable block(s)");
            }
        }

        // 10. Symbol integrity: a symbol the program still uses must still be defined.
        //     (This is what the assembler would complain about.)
        auto checkReference = [&](const std::string& where, const std::string& token) {
            if (originalLabels.count(token) && outLabels.count(token) == 0) {
                check(false, "'" + token + "' is still used by " + where +
                             " but its label was removed (the assembler would report an undefined symbol)");
            }
        };

        for (const BasicBlock* block : after) {
            for (const Instruction* instruction : block->getInstructions()) {
                for (const std::string& operand : instruction->getOperands()) {
                    for (const std::string& token : tokens(operand)) {
                        checkReference("`" + instruction->getRawLine().substr(0, instruction->getRawLine().find_last_not_of(" \t") + 1) + "`", token);
                    }
                }
            }
        }

        for (const AssemblyLine* line : parser.getLines()) {
            if (const Directive* directive = dynamic_cast<const Directive*>(line)) {
                for (const std::string& argument : directive->getArguments()) {
                    for (const std::string& token : tokens(argument)) {
                        checkReference("the directive `" + directive->getRawLine() + "`", token);
                    }
                }
            }
        }

        // 11. Fixed expected result for the default input.
        if (usingDefault) {
            const std::set<int> expected = {1, 2, 3, 4, 11, 13, 16, 17, 18, 20};

            check(removed == expected, "default input: expected to remove B1 B2 B3 B4 B11 B13 B16 B17 B18 B20");
            check(after.size() == 11, "default input: expected 11 remaining blocks");
            check(imprecise == 0, "default input: expected no imprecision warnings");

            // Blocks that must NOT be touched.
            for (const BasicBlock* block : before.order) {
                for (const Label* label : block->getLabels()) {
                    const std::string& name = label->getName();
                    if (name == "early_helper" || name == ".L_after_write" || name == ".L_never_executed" ||
                        name == ".L_loop_header" || name == ".L_indirect_target" || name == "late_helper") {
                        check(afterSet.count(block) == 1, name + " must be kept");
                    }
                }
            }

            std::cout << "\nExpected removal list checked for the default input.\n";
        }

        std::cout << '\n';

        if (failures == 0) {
            std::cout << "All unreachable-code-removal checks passed";
            if (warnings > 0) {
                std::cout << " (" << warnings << " warning(s))";
            }
            std::cout << ".\n";
        } else {
            std::cerr << failures << " unreachable-code-removal check(s) failed.\n";
        }

        std::cout << "\n====== UNREACHABLE CODE REMOVAL TEST COMPLETED ======\n";

        std::cout << "\n--- what the pass printed ---" << captured.str();

        std::error_code ignored;
        std::filesystem::remove(outPath, ignored);
    } catch (const std::exception& e) {
        std::cerr << "Unreachable code removal test failed: " << e.what() << '\n';
        return 1;
    }

    return failures == 0 ? 0 : 1;
}
