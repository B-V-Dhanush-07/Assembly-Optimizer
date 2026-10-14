#include "Loop_Invariant_Motion.h"

#include "DominanceBuilder.h"
#include "Parser.h"

#include <algorithm>
#include <iostream>
#include <sstream>

namespace {

    bool isConditionalBranch(const std::string& m) {
        return m == "beq"  || m == "bne"  || m == "blt"  || m == "bge"  ||
               m == "bltu" || m == "bgeu" || m == "beqz" || m == "bnez" ||
               m == "blez" || m == "bgez" || m == "bltz" || m == "bgtz" ||
               m == "bgt"  || m == "ble"  || m == "bgtu" || m == "bleu" ||
               m == "c.beqz" || m == "c.bnez";
    }

    // Operations with no side effect and no fault: safe to run speculatively.
    bool isPureOperation(const std::string& op) {
        static const std::unordered_set<std::string> ops = {
            "add", "sub", "mul", "mulh", "mulhsu", "mulhu",
            "div", "divu", "rem", "remu",              // RISC-V division never traps
            "and", "or", "xor", "sll", "srl", "sra", "slt", "sltu",
            "addw", "subw", "mulw", "divw", "divuw", "remw", "remuw",
            "sllw", "srlw", "sraw",
            "addi", "xori", "ori", "andi", "slli", "srli", "srai",
            "slti", "sltiu", "addiw", "slliw", "srliw", "sraiw",
            "lui", "li", "mv", "la", "lla",
            "neg", "negw", "not", "sext.w", "seqz", "snez", "sltz", "sgtz"
            // auipc is NOT here: its value depends on the address of the instruction
        };
        return ops.count(op) != 0;
    }

    bool isLoadOp(const std::string& op) {
        return op == "lb" || op == "lh" || op == "lw" || op == "ld" ||
               op == "lbu" || op == "lhu" || op == "lwu";
    }

    bool writesMemory(const std::string& op) {
        return op == "sb" || op == "sh" || op == "sw" || op == "sd" ||
               op == "fsw" || op == "fsd" ||
               op.rfind("amo", 0) == 0 || op.rfind("sc.", 0) == 0 ||
               op == "fence" || op == "ecall";
    }

    bool isCallLike(Instruction* instruction) {
        const std::string& op = instruction->getMnemonic();
        return instruction->getIsCall() || op == "call" || op == "tail";
    }

    // Control can continue into the next block in program order.
    bool fallsThrough(Instruction* last) {
        if (!last->getIsJump()) {
            return true;
        }
        const std::string& m = last->getMnemonic();
        return isConditionalBranch(m) || m == "ecall";
    }

    // The block can never continue into the block placed after it.
    bool endsFlow(Instruction* last) {
        return last->getIsJump() && !last->getIsCall() && !isConditionalBranch(last->getMnemonic()) && last->getMnemonic() != "ecall";
    }

    // "j label" / "c.j label" style: leaves the block, no fall-through, no call.
    bool isUnconditionalJump(Instruction* last) {
        return endsFlow(last) && !last->getIsReturn() && !last->getJumpTarget().empty();
    }

    std::string joinOperands(const std::vector<std::string>& operands) {
        std::ostringstream out;
        for (std::size_t i = 0; i < operands.size(); ++i) {
            if (i > 0) {
                out << ", ";
            }
            out << operands[i];
        }
        return out.str();
    }

    Dominance* findDominance(const std::vector<Dominance*>& dominances, BasicBlock* block) {
        for (Dominance* d : dominances) {
            if (d->getBlock() == block) {
                return d;
            }
        }
        return nullptr;
    }

} // namespace


Loop_Invariant_Motion::Loop_Invariant_Motion(ControlFlowGraph& cfg)
    : cfg(cfg), options(), hoistedCount(0) {}

Loop_Invariant_Motion::Loop_Invariant_Motion(ControlFlowGraph& cfg, const Options& options)
    : cfg(cfg), options(options), hoistedCount(0) {}


Instruction* Loop_Invariant_Motion::makeOwnedInstruction(const std::string& line, int lineNumber) {
    Instruction* instruction = Parser::makeInstruction(line, lineNumber);
    ownedInstructions.emplace_back(instruction);
    return instruction;
}

std::string Loop_Invariant_Motion::makeUniqueLabelName(const std::string& base) const {
    std::set<std::string> used;

    for (BasicBlock* block : cfg.getBlocks()) {
        for (Label* label : block->getLabels()) {
            used.insert(label->getName());
        }
    }

    std::string name = base;
    int suffix = 1;

    while (used.count(name) != 0) {
        name = base + "_" + std::to_string(suffix++);
    }

    return name;
}


// Prints the block before and after loop-invariant code motion.
void Loop_Invariant_Motion::printInfo(
    BasicBlock* block,
    const std::vector<Instruction*>& before,
    const std::string& transformation) const {

    if (!options.verbose) {
        return;
    }

    std::cout << "\n========================================\n";
    std::cout << "      Loop-Invariant Code Motion\n";
    std::cout << "========================================\n";

    std::cout << "Block B" << block->getId() << "\n";
    std::cout << "Transformation : " << transformation << "\n";

    std::cout << "\n----- BEFORE -----\n";

    if (before.empty()) {
        std::cout << "  <empty>\n";
    } else {
        for (Instruction* instruction : before) {
            std::cout << "  " << instruction->getRawLine() << "\n";
        }
    }

    std::cout << "\n----- AFTER -----\n";

    const std::vector<Instruction*>& after = block->getInstructions();

    if (after.empty()) {
        std::cout << "  <empty>\n";
    } else {
        for (Instruction* instruction : after) {
            std::cout << "  " << instruction->getRawLine() << "\n";
        }
    }

    std::cout << "----------------------------------------\n";
}


// A block that lost instructions must stay non-empty (the CFG ignores empty blocks, which
// would cut its fall-through edge) and its leader must still be one of its instructions.
void Loop_Invariant_Motion::fixBlockAfterRemoval(BasicBlock* block) {
    if (block->getInstructions().empty()) {
        const int line = block->getLabels().empty()
                       ? 0
                       : block->getLabels().front()->getLineNumber();

        block->addInstruction(makeOwnedInstruction("nop", line));
    }

    const std::vector<Instruction*>& instructions = block->getInstructions();

    if (std::find(instructions.begin(), instructions.end(), block->getLeader()) == instructions.end()) {
        block->setLeader(instructions.front());

        for (Label* label : block->getLabels()) {
            label->setNextInstruction(instructions.front());
        }
    }
}

void Loop_Invariant_Motion::replaceInstruction(
    BasicBlock* block,
    Instruction* oldInstruction,
    Instruction* newInstruction) {

    const bool wasLeader = (block->getLeader() == oldInstruction);

    block->changeInstruction(oldInstruction, newInstruction);

    if (wasLeader) {
        for (Label* label : block->getLabels()) {
            label->setNextInstruction(newInstruction);
        }
    }
}

void Loop_Invariant_Motion::printHoist(
    Instruction* instruction,
    BasicBlock* from,
    BasicBlock* preheader,
    BasicBlock* header) const {

    if (!options.verbose) {
        return;
    }

    std::cout << "[Loop Invariant Code Motion] Instruction hoisted\n"
              << "  Line: " << instruction->getLineNumber() << '\n'
              << "  Instruction: " << instruction->getRawLine() << '\n'
              << "  From block: B" << from->getId()
              << "   To preheader: B" << preheader->getId()
              << "   (loop header: B" << header->getId() << ")\n"
              << "----------------------------------------\n";
}


// Collects the loop's blocks, exits and register definitions.
// Returns false when the loop must not be touched.
bool Loop_Invariant_Motion::buildContext(
    const NaturalLoop& loop,
    LoopContext& context) const {

    context.loop = &loop;
    context.header = loop.header;

    for (BasicBlock* block : cfg.getBlocks()) {
        if (loop.blocks.count(block) != 0) {
            context.blocks.push_back(block);
        }
    }

    for (BasicBlock* block : context.blocks) {
        for (Instruction* instruction : block->getInstructions()) {

            // A call drags the callee's blocks into the loop (the CFG links call and
            // return edges), and hoisting out of a callee would change every other caller.
            if (isCallLike(instruction)) {
                return false;
            }

            // Indirect jump whose targets are unknown.
            if (instruction->getIsJump() &&
                !instruction->getIsReturn() &&
                instruction->getJumpTarget().empty() &&
                instruction->getMnemonic() != "ecall") {
                return false;
            }

            const std::string& op = instruction->getMnemonic();

            if (writesMemory(op)) {
                context.hasMemoryWrite = true;
            }

            // ecall returns its result in a0 (and a1): unknown definitions.
            if (op == "ecall") {
                context.defCount["a0"] += 1;
                context.defCount["a1"] += 1;
                context.defInstruction["a0"] = nullptr;
                context.defInstruction["a1"] = nullptr;
                continue;
            }

            const std::string destination =
                instruction->getNormalizedDestination();

            if (!destination.empty() && destination != "zero") {
                context.defCount[destination] += 1;
                context.defInstruction[destination] = instruction;
            }
        }
    }

    for (BasicBlock* block : context.blocks) {
        const std::vector<BasicBlock*>& successors =
            block->getSuccessors();

        bool exits = successors.empty();

        for (BasicBlock* successor : successors) {
            if (loop.blocks.count(successor) == 0) {
                context.exitEdges.push_back({block, successor});
                exits = true;
            }
        }

        if (exits) {
            context.exitBlocks.push_back(block);
        }
    }

    return true;
}


bool Loop_Invariant_Motion::dominatesAllExits(
    BasicBlock* block,
    const LoopContext& context,
    const std::vector<Dominance*>& dominances) const {

    for (BasicBlock* exitBlock : context.exitBlocks) {
        Dominance* d = findDominance(dominances, exitBlock);

        if (d == nullptr || d->getDominators().count(block) == 0) {
            return false;
        }
    }

    return true;
}


// The register must not be needed after leaving the loop, on any exit.
bool Loop_Invariant_Motion::deadOnAllExits(
    const std::string& reg,
    const LoopContext& context,
    const LivenessAnalysis& liveness) const {

    for (const auto& edge : context.exitEdges) {
        if (liveness.getIN(edge.second).count(reg) != 0) {
            return false;
        }
    }

    // Blocks that leave the function without any successor (exit ecall, ...).
    for (BasicBlock* exitBlock : context.exitBlocks) {
        if (exitBlock->getSuccessors().empty() &&
            liveness.getOUT(exitBlock).count(reg) != 0) {
            return false;
        }
    }

    return true;
}


bool Loop_Invariant_Motion::isHoistable(
    Instruction* instruction,
    BasicBlock* block,
    const LoopContext& context,
    const std::unordered_set<Instruction*>& hoistSet,
    const std::vector<Dominance*>& dominances,
    const LivenessAnalysis& liveness) const {

    const std::string& op = instruction->getMnemonic();
    const bool isLoad = options.hoistLoads && isLoadOp(op);

    if (!isPureOperation(op) && !isLoad) {
        return false;
    }

    const std::string destination =
        instruction->getNormalizedDestination();

    if (destination.empty() ||
        destination == "zero" ||
        destination == "sp" ||
        destination == "ra" ||
        destination == "gp" ||
        destination == "tp") {
        return false;
    }

    // (3) the only definition of the destination inside the loop
    const auto definitions = context.defCount.find(destination);

    if (definitions == context.defCount.end() ||
        definitions->second != 1 ||
        context.defInstruction.at(destination) != instruction) {
        return false;
    }

    if (isLoad && context.hasMemoryWrite) {
        return false;
    }

    // (2) every source is defined outside the loop, or by an already hoisted instruction
    for (const std::string& source : instruction->getSources()) {
        const std::string reg =
            Instruction::normalizeRegister(source);

        if (reg.empty() || reg == "zero") {
            continue;
        }

        const auto def = context.defCount.find(reg);

        if (def == context.defCount.end() || def->second == 0) {
            continue;
        }

        if (def->second == 1 &&
            hoistSet.count(context.defInstruction.at(reg)) != 0) {
            continue;
        }

        return false;
    }

    // (4) nothing in the loop reads the value the register has on entry
    if (liveness.getIN(context.header).count(destination) != 0) {
        return false;
    }

    // (5) executing it once before the loop must be harmless
    if (dominatesAllExits(block, context, dominances)) {
        return true;
    }

    if (isLoad) {
        return false;   // a load may fault: never run it speculatively
    }

    return deadOnAllExits(destination, context, liveness);
}


bool Loop_Invariant_Motion::processLoop(
    const NaturalLoop& loop,
    const std::vector<Dominance*>& dominances,
    const LivenessAnalysis& liveness) {

    LoopContext context;

    if (!buildContext(loop, context)) {
        return false;
    }

    // ---- 1. find the invariant instructions (in dependency order) ----
    std::vector<Instruction*> hoist;
    std::unordered_set<Instruction*> hoistSet;
    std::unordered_map<Instruction*, BasicBlock*> owner;

    bool progress = true;

    while (progress) {
        progress = false;

        for (BasicBlock* block : context.blocks) {
            for (Instruction* instruction : block->getInstructions()) {

                if (hoistSet.count(instruction) != 0) {
                    continue;
                }

                if (isHoistable(
                        instruction,
                        block,
                        context,
                        hoistSet,
                        dominances,
                        liveness)) {

                    hoist.push_back(instruction);
                    hoistSet.insert(instruction);
                    owner[instruction] = block;
                    progress = true;
                }
            }
        }
    }

    if (hoist.empty()) {
        return false;
    }

    // ---- Save BEFORE state for printing ----
    std::unordered_map<BasicBlock*, std::vector<Instruction*>> beforeBlocks;

    for (BasicBlock* block : context.blocks) {
        beforeBlocks[block] = block->getInstructions();
    }

    // ---- 2. decide where the hoisted code goes ----
    BasicBlock* header = context.header;
    const std::vector<BasicBlock*>& allBlocks = cfg.getBlocks();

    std::set<std::string> headerLabels;

    for (Label* label : header->getLabels()) {
        headerLabels.insert(label->getName());
    }

    if (headerLabels.empty()) {
        return false;
    }

    // If the header's address is taken, control may reach it in ways we cannot redirect.
    for (BasicBlock* block : allBlocks) {
        for (Instruction* instruction : block->getInstructions()) {

            const std::string& op = instruction->getMnemonic();

            if ((op == "la" || op == "lla") &&
                instruction->getOperands().size() >= 2 &&
                headerLabels.count(instruction->getOperands()[1]) != 0) {
                return false;
            }
        }
    }

    std::vector<BasicBlock*> outsidePreds;

    for (BasicBlock* predecessor : header->getPredecessors()) {
        if (loop.blocks.count(predecessor) == 0) {
            outsidePreds.push_back(predecessor);
        }
    }

    if (outsidePreds.empty()) {
        return false;    // the loop starts the program: nowhere to put a preheader
    }

    const auto headerPosition =
        std::find(allBlocks.begin(), allBlocks.end(), header);

    BasicBlock* previous =
        (headerPosition != allBlocks.begin())
        ? *(headerPosition - 1)
        : nullptr;

    const bool previousFallsIntoHeader =
        previous != nullptr &&
        !previous->getInstructions().empty() &&
        (fallsThrough(previous->getInstructions().back()) ||
         previous->getInstructions().back()->getIsCall());

    const bool previousEndsWithCall =
        previous != nullptr &&
        !previous->getInstructions().empty() &&
        previous->getInstructions().back()->getIsCall();

    // Every outside predecessor must be either an explicit jump to the header (we can
    // redirect it) or reach the header by adjacency (the preheader is placed in between).
    std::vector<BasicBlock*> jumpPreds;

    for (BasicBlock* predecessor : outsidePreds) {

        const std::vector<Instruction*>& instructions =
            predecessor->getInstructions();

        if (instructions.empty()) {
            return false;
        }

        Instruction* last = instructions.back();

        if (last->getIsJump() &&
            !last->getIsCall() &&
            !last->getJumpTarget().empty() &&
            headerLabels.count(last->getJumpTarget()) != 0) {

            jumpPreds.push_back(predecessor);
            continue;
        }

        const bool adjacent =
            (predecessor == previous && previousFallsIntoHeader);

        const bool returnIntoHeader =
            previousEndsWithCall && last->getIsReturn();

        if (!adjacent && !returnIntoHeader) {
            return false;   // reached through a call edge or an indirect jump
        }
    }

    // Does any outside edge rely on the header sitting right after another block?
    bool needsAdjacency = false;

    for (BasicBlock* predecessor : outsidePreds) {
        if (std::find(
                jumpPreds.begin(),
                jumpPreds.end(),
                predecessor) == jumpPreds.end() ||
            predecessor == previous) {

            needsAdjacency = true;
        }
    }

    // ---- 3a. reuse an existing preheader ----
    if (outsidePreds.size() == 1 &&
        outsidePreds[0]->getSuccessors().size() == 1 &&
        outsidePreds[0]->getSuccessors()[0] == header) {

        BasicBlock* existing = outsidePreds[0];
        Instruction* last = existing->getInstructions().back();

        const bool endsInJump =
            isUnconditionalJump(last) &&
            headerLabels.count(last->getJumpTarget()) != 0;

        const bool fallsIn =
            (existing == previous) && !last->getIsJump();

        if (endsInJump || fallsIn) {

            for (Instruction* instruction : hoist) {
                owner[instruction]->removeInstruction(instruction);
            }

            std::set<BasicBlock*> touched;

            for (Instruction* instruction : hoist) {
                touched.insert(owner[instruction]);
            }

            if (endsInJump) {
                existing->removeInstruction(last);
            }

            for (Instruction* instruction : hoist) {
                printHoist(
                    instruction,
                    owner[instruction],
                    existing,
                    header);

                existing->addInstruction(instruction);
            }

            if (endsInJump) {
                existing->addInstruction(last);
            }

            for (BasicBlock* block : touched) {
                fixBlockAfterRemoval(block);
            }

            // Print the changed loop block.
            for (BasicBlock* block : context.blocks) {
                printInfo(
                    block,
                    beforeBlocks[block],
                    "Hoisted invariant code to preheader B" +
                    std::to_string(existing->getId()));
            }

            hoistedCount += static_cast<int>(hoist.size());
            return true;
        }
    }

    // ---- 3b. create a new preheader ----
    const bool append =
        previousFallsIntoHeader &&
        previous != nullptr &&
        loop.blocks.count(previous) != 0;

    if (append) {
        // The block before the header belongs to the loop and falls into it: the
        // preheader cannot sit in between, so it goes at the end and jumps to the header.
        if (needsAdjacency) {
            return false;
        }

        BasicBlock* lastBlock = allBlocks.back();

        if (lastBlock->getInstructions().empty() ||
            !endsFlow(lastBlock->getInstructions().back())) {

            return false;   // the end of the program could fall into the new block
        }
    }

    int newId = 0;

    for (BasicBlock* block : allBlocks) {
        newId = std::max(newId, block->getId() + 1);
    }

    const int line =
        header->getLabels().front()->getLineNumber();

    const std::string labelName =
        makeUniqueLabelName(".L_preheader_" +
                            std::to_string(header->getId()));

    ownedLabels.emplace_back(
        new Label(labelName + ":", line));

    Label* label = ownedLabels.back().get();

    for (BasicBlock* predecessor : jumpPreds) {

        Instruction* last =
            predecessor->getInstructions().back();

        std::vector<std::string> operands =
            last->getOperands();

        for (std::size_t i = operands.size(); i-- > 0;) {

            if (operands[i] == last->getJumpTarget()) {
                operands[i] = labelName;
                break;
            }
        }

        Instruction* redirected =
            makeOwnedInstruction(
                last->getMnemonic() + " " +
                joinOperands(operands),
                last->getLineNumber());

        replaceInstruction(
            predecessor,
            last,
            redirected);
    }

    ownedBlocks.emplace_back(
        new BasicBlock(newId, hoist.front()));

    BasicBlock* preheader =
        ownedBlocks.back().get();

    preheader->addLabel(label);

    label->setNextInstruction(
        hoist.front());

    std::set<BasicBlock*> touched;

    for (Instruction* instruction : hoist) {

        owner[instruction]->removeInstruction(instruction);

        touched.insert(owner[instruction]);
    }

    for (Instruction* instruction : hoist) {

        printHoist(
            instruction,
            owner[instruction],
            preheader,
            header);

        preheader->addInstruction(instruction);
    }

    if (append) {

        preheader->addInstruction(
            makeOwnedInstruction(
                "j " + *headerLabels.begin(),
                line));

        cfg.insertBlock(
            preheader,
            nullptr);
    }
    else {

        cfg.insertBlock(
            preheader,
            header);
    }

    for (BasicBlock* block : touched) {
        fixBlockAfterRemoval(block);
    }

    // Print the original loop blocks after transformation.
    for (BasicBlock* block : context.blocks) {
        printInfo(
            block,
            beforeBlocks[block],
            "Hoisted invariant code to new preheader B" +
            std::to_string(preheader->getId()));
    }

    hoistedCount += static_cast<int>(hoist.size());

    return true;
}


int Loop_Invariant_Motion::run() {

    hoistedCount = 0;

    std::set<BasicBlock*> done;   // loop headers already handled

    while (true) {

        // Everything is recomputed after each change: hoisting moves instructions and may add a preheader block.
        cfg.rebuild();

        DominanceBuilder dominanceBuilder(cfg);
        dominanceBuilder.build();

        Natural_Loopdetection detector(
            cfg,
            dominanceBuilder.getDominances());

        detector.detect();

        LivenessAnalysis liveness(cfg);
        liveness.run();

        // Innermost loops first: what they hoists may then move out of the outer loop.
        std::vector<const NaturalLoop*> loops;

        for (const NaturalLoop& loop : detector.getLoops()) {
            loops.push_back(&loop);
        }

        std::stable_sort(
            loops.begin(),
            loops.end(),
            [](const NaturalLoop* a, const NaturalLoop* b) {
                return a->blocks.size() < b->blocks.size();
            });

        const NaturalLoop* next = nullptr;

        for (const NaturalLoop* loop : loops) {

            if (done.count(loop->header) == 0) {
                next = loop;
                break;
            }
        }

        if (next == nullptr) {
            break;
        }

        done.insert(next->header);

        processLoop(
            *next,
            dominanceBuilder.getDominances(),
            liveness);
    }

    cfg.rebuild();

    return hoistedCount;
}