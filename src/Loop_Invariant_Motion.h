#ifndef LOOP_INVARIANT_MOTION_H
#define LOOP_INVARIANT_MOTION_H

#include "BasicBlock.h"
#include "ControlFlowGraph.h"
#include "Dominance.h"
#include "LivenessAnalysis.h"
#include "Natural_Loopdetection.h"
#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"

#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

/*Step 16: Loop-Invariant Code Motion.

For every natural loop (innermost first) an instruction is moved to a preheader when
  1. it is a side-effect free operation (ALU / li / mv / la, ...),
  2. every register it reads is either not written in the loop, or is written
     only by an instruction that is itself being hoisted,
  3. it is the only instruction in the loop that writes its destination register,
  4. its destination is not live on entry to the loop header (no use can see the old value),
  5. it is safe to run it even if the loop body would not have: its block dominates
     every loop exit, OR its destination is dead on every exit edge.

The preheader is an existing block when the loop has one, otherwise a new block is
created, and every jump from outside the loop to the header is redirected to it.
The CFG is rebuilt after every change.

Loops that contain a call, an unresolved indirect jump, or a header that is entered
in a way that cannot be redirected (call edge, address taken with la) are skipped.

The pass owns the blocks, labels and instructions it creates, so the object must
outlive every use of the CFG after run().*/

class Loop_Invariant_Motion {
public:
    struct Options {
        // Loads can fault and may read memory that changes behind the program
        // (polling loops), so they are NOT hoisted unless this is set.
        bool hoistLoads = false;
        bool verbose = true;
    };

private:
    struct LoopContext {
        const NaturalLoop* loop = nullptr;
        BasicBlock* header = nullptr;

        std::vector<BasicBlock*> blocks;     // loop blocks, in program order
        std::vector<BasicBlock*> exitBlocks; // blocks with an edge leaving the loop (or no successor)
        std::vector<std::pair<BasicBlock*, BasicBlock*>> exitEdges;

        std::unordered_map<std::string, int> defCount;
        std::unordered_map<std::string, Instruction*> defInstruction;

        bool hasMemoryWrite = false;
    };

    enum class PredKind { Jump, Adjacent, Unsupported };

    ControlFlowGraph& cfg;
    Options options;

    int hoistedCount;

    std::vector<std::unique_ptr<BasicBlock>> ownedBlocks;
    std::vector<std::unique_ptr<Label>> ownedLabels;
    std::vector<std::unique_ptr<Instruction>> ownedInstructions;

    bool buildContext(const NaturalLoop& loop, LoopContext& context) const;

    bool isHoistable(Instruction* instruction, BasicBlock* block,const LoopContext& context,const std::unordered_set<Instruction*>& hoistSet,const std::vector<Dominance*>& dominances,const LivenessAnalysis& liveness) const;

    bool dominatesAllExits(BasicBlock* block, const LoopContext& context,const std::vector<Dominance*>& dominances) const;

    bool deadOnAllExits(const std::string& reg, const LoopContext& context,const LivenessAnalysis& liveness) const;

    bool processLoop(const NaturalLoop& loop,const std::vector<Dominance*>& dominances,const LivenessAnalysis& liveness);

    // Helpers that change the program.
    Instruction* makeOwnedInstruction(const std::string& line, int lineNumber);
    std::string makeUniqueLabelName(const std::string& base) const;
    void fixBlockAfterRemoval(BasicBlock* block);
    void replaceInstruction(BasicBlock* block, Instruction* oldInstruction, Instruction* newInstruction);

    void printHoist(Instruction* instruction, BasicBlock* from, BasicBlock* preheader, BasicBlock* header) const;

public:
    explicit Loop_Invariant_Motion(ControlFlowGraph& cfg);
    Loop_Invariant_Motion(ControlFlowGraph& cfg, const Options& options);

    // Prints the block before and after loop-invariant code motion.
    void printInfo(BasicBlock* block,const std::vector<Instruction*>& before,const std::string& transformation) const;

    // Returns how many instructions were moved out of loops.
    int run();
};

#endif