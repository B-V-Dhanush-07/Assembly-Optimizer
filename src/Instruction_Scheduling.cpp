#include "Instruction_Scheduling.h"

#include <algorithm>
#include <iostream>
#include <set>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

    using Latencies = Instruction_Scheduling::Latencies;

    // ------------------------------------------------------------------ helpers

    std::string trim(const std::string& s) {
        const std::size_t first = s.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) {
            return "";
        }
        const std::size_t last = s.find_last_not_of(" \t\r\n");
        return s.substr(first, last - first + 1);
    }

    bool startsWith(const std::string& s, const char* prefix) {
        return s.rfind(prefix, 0) == 0;
    }

    // "c.addi" -> "addi"
    std::string baseMnemonic(const std::string& m) {
        return startsWith(m, "c.") ? m.substr(2) : m;
    }

    bool isTerminator(const Instruction* in) {
        return in->getIsJump() || in->getIsReturn();
    }

    bool isCallLike(const Instruction* in) {
        const std::string& m = in->getMnemonic();
        return in->getIsCall() || m == "call" || m == "tail";
    }

    bool isConditionalBranch(const Instruction* in) {
        static const std::set<std::string> branches = {
            "beq", "bne", "blt", "bge", "bltu", "bgeu",
            "beqz", "bnez", "blez", "bgez", "bltz", "bgtz",
            "bgt", "ble", "bgtu", "bleu", "c.beqz", "c.bnez"
        };
        return branches.count(in->getMnemonic()) != 0;
    }

    // Plain integer computation that can neither trap nor touch memory or flags.
    // (RISC-V division by zero does not trap, so div/rem are allowed.)
    bool isSpeculationSafe(const Instruction* in) {
        if (typeid(*in) == typeid(Instruction) || isTerminator(in)) {
            return false;
        }
        static const std::set<std::string> safe = {
            "add", "addi", "sub", "and", "andi", "or", "ori", "xor", "xori",
            "sll", "slli", "srl", "srli", "sra", "srai", "slt", "slti", "sltu", "sltiu",
            "addw", "addiw", "subw", "sllw", "slliw", "srlw", "srliw", "sraw", "sraiw",
            "lui", "auipc", "li", "mv", "not", "neg", "negw", "sext.w",
            "seqz", "snez", "sltz", "sgtz", "la", "lla",
            "mul", "mulh", "mulhsu", "mulhu", "mulw",
            "div", "divu", "rem", "remu", "divw", "divuw", "remw", "remuw"
        };
        return safe.count(baseMnemonic(in->getMnemonic())) != 0;
    }

    // ------------------------------------------------------------ per-instruction facts

    enum class Mem { None, Load, Store, Barrier };

    struct Info {
        std::vector<std::string> reads;   // normalized (ABI) names, never "zero"
        std::string write;                // normalized, "" if none or zero
        Mem mem = Mem::None;
        bool addressKnown = false;        // base register + numeric offset
        std::string base;
        long long offset = 0;
        int width = 0;
        int baseVersion = 0;              // how often 'base' was written before this instruction
        int latency = 1;
    };

    bool parseNumber(const std::string& text, long long& value) {
        try {
            std::size_t used = 0;
            value = std::stoll(trim(text), &used, 0);
            return used == trim(text).size();
        }
        catch (...) {
            return false;
        }
    }

    int accessWidth(const std::string& m) {         // m without "c." and without sp suffix
        if (m == "lb" || m == "lbu" || m == "sb") return 1;
        if (m == "lh" || m == "lhu" || m == "sh") return 2;
        if (m == "lw" || m == "lwu" || m == "sw" || m == "flw" || m == "fsw") return 4;
        return 8;                                    // ld, sd, fld, fsd
    }

    void classifyMemory(Instruction* in, Info& info) {
        const std::string raw = in->getMnemonic();
        const bool compressed = startsWith(raw, "c.");
        std::string m = baseMnemonic(raw);

        if (typeid(*in) == typeid(Instruction) ||                // fence, csr*, wfi, unknown ...
            startsWith(m, "lr.") || startsWith(m, "sc.") || startsWith(m, "amo") ||
            isCallLike(in) || m == "ecall" || m == "ebreak") {
            info.mem = Mem::Barrier;
            return;
        }

        bool spForm = false;                         // c.lwsp / c.swsp ...
        if (compressed && m.size() > 2 && m.compare(m.size() - 2, 2, "sp") == 0 &&
            (m[0] == 'l' || m[0] == 's' || m[0] == 'f')) {
            spForm = true;
            m = m.substr(0, m.size() - 2);
        }

        static const std::set<std::string> loads  = {"lb","lh","lw","ld","lbu","lhu","lwu","flw","fld"};
        static const std::set<std::string> stores = {"sb","sh","sw","sd","fsw","fsd"};

        const bool isLoad  = loads.count(m)  != 0;
        const bool isStore = stores.count(m) != 0;
        if (!isLoad && !isStore) {
            return;                                   // not a memory instruction
        }

        info.mem = isLoad ? Mem::Load : Mem::Store;
        info.width = accessWidth(m);

        const std::vector<std::string>& ops = in->getOperands();
        if (ops.size() < 2) {
            return;                                   // symbol form: address unknown
        }

        if (spForm) {
            long long off = 0;
            if (parseNumber(ops[1], off)) {
                info.addressKnown = true;
                info.base = "sp";
                info.offset = off;
            }
            return;
        }

        const std::string& operand = ops[1];
        const std::size_t open  = operand.rfind('(');
        const std::size_t close = operand.rfind(')');
        if (open == std::string::npos || close == std::string::npos || close < open) {
            return;                                   // "lw rd, symbol"
        }

        const std::string offsetText = operand.substr(0, open);
        long long off = 0;
        if (offsetText.empty()) {
            off = 0;
        }
        else if (!parseNumber(offsetText, off)) {
            return;                                   // "%lo(sym)(a0)": offset not a number
        }
        info.addressKnown = true;
        info.base = Instruction::normalizeRegister(trim(operand.substr(open + 1, close - open - 1)));
        info.offset = off;
    }

    int latencyOf(Instruction* in, const Info& info, const Latencies& L) {
        if (info.mem == Mem::Load) {
            return L.load;
        }
        if (info.mem == Mem::Store) {
            return L.store;
        }

        const std::string m = baseMnemonic(in->getMnemonic());

        if (startsWith(m, "mul")) return L.mul;
        if (startsWith(m, "div") || startsWith(m, "rem")) return L.div;

        // Floating-point instructions are deliberately not modelled: they use the ALU latency.
        return L.alu;
    }

    bool mayAlias(const Info& a, const Info& b) {
        if (!a.addressKnown || !b.addressKnown) return true;
        if (a.base != b.base) return true;                   // no relation known between two bases
        if (a.baseVersion != b.baseVersion) return true;     // base register changed in between
        return a.offset < b.offset + b.width && b.offset < a.offset + a.width;
    }

    // ----------------------------------------------------------------- the DAG

    struct Edge { int node; int latency; };

    struct Dag {
        int n = 0;
        std::vector<Info> info;
        std::vector<std::vector<Edge>> succ;
        std::vector<std::vector<Edge>> pred;
        std::vector<int> priority;
    };

    // Latency that node j has to wait after node i, or -1 if they are independent.
    int dependence(const Info& a, const Info& b) {
        int lat = -1;

        if (!a.write.empty() &&                                              // RAW (true)
            std::find(b.reads.begin(), b.reads.end(), a.write) != b.reads.end()) {
            lat = std::max(lat, a.latency);
        }
        if (!b.write.empty() &&                                              // WAR (anti)
            std::find(a.reads.begin(), a.reads.end(), b.write) != a.reads.end()) {
            lat = std::max(lat, 0);
        }
        if (!a.write.empty() && a.write == b.write) {                        // WAW (output)
            lat = std::max(lat, std::max(1, a.latency - b.latency + 1));
        }

        if (a.mem == Mem::Barrier || b.mem == Mem::Barrier) {
            lat = std::max(lat, 1);
        }
        else if ((a.mem == Mem::Store && b.mem != Mem::None) ||
                 (b.mem == Mem::Store && a.mem != Mem::None)) {              // memory order
            if (mayAlias(a, b)) {
                lat = std::max(lat, a.mem == Mem::Store ? 1 : 0);
            }
        }
        return lat;
    }

    Dag buildDag(const std::vector<Instruction*>& ins, const Latencies& L) {
        Dag dag;
        dag.n = static_cast<int>(ins.size());
        dag.info.resize(dag.n);
        dag.succ.resize(dag.n);
        dag.pred.resize(dag.n);

        std::unordered_map<std::string, int> version;

        for (int i = 0; i < dag.n; ++i) {
            Instruction* in = ins[i];
            Info& info = dag.info[i];

            info.reads = in->getNormalizedSources(true);
            const std::string dest = in->getNormalizedDestination();
            info.write = (dest == "zero") ? "" : dest;

            classifyMemory(in, info);
            info.latency = latencyOf(in, info, L);

            if (info.addressKnown) {
                info.baseVersion = version[info.base];
            }
            if (!info.write.empty()) {
                version[info.write] += 1;
            }
        }

        const bool pinnedLast = dag.n > 0 && isTerminator(ins[dag.n - 1]);

        for (int j = 0; j < dag.n; ++j) {
            for (int i = 0; i < j; ++i) {
                int lat = dependence(dag.info[i], dag.info[j]);
                if (lat < 0 && pinnedLast && j == dag.n - 1) {
                    lat = 0;                                  // control: nothing may pass the branch
                }
                if (lat >= 0) {
                    dag.succ[i].push_back({j, lat});
                    dag.pred[j].push_back({i, lat});
                }
            }
        }

        // critical-path priority: longest latency-weighted path to the end of the block
        dag.priority.assign(dag.n, 0);
        for (int i = dag.n - 1; i >= 0; --i) {
            int best = dag.info[i].latency;
            for (const Edge& e : dag.succ[i]) {
                best = std::max(best, e.latency + dag.priority[e.node]);
            }
            dag.priority[i] = best;
        }
        return dag;
    }

    // Cycles an in-order, single-issue pipeline needs for 'order' (stalls included).
    int simulate(const Dag& dag, const std::vector<int>& order) {
        std::vector<int> issue(dag.n, 0);
        int current = -1;
        for (int node : order) {
            int t = current + 1;
            for (const Edge& e : dag.pred[node]) {
                t = std::max(t, issue[e.node] + e.latency);
            }
            issue[node] = t;
            current = t;
        }
        return current + 1;
    }

    // Greedy list scheduling. Returns the new order of node indices.
    std::vector<int> listSchedule(const Dag& dag) {
        std::vector<int> order;
        order.reserve(dag.n);

        std::vector<int> issue(dag.n, 0);
        std::vector<int> waiting(dag.n, 0);
        std::vector<int> ready;

        for (int i = 0; i < dag.n; ++i) {
            waiting[i] = static_cast<int>(dag.pred[i].size());
            if (waiting[i] == 0) {
                ready.push_back(i);
            }
        }

        int current = -1;

        while (!ready.empty()) {
            auto earliest = [&](int node) {
                int t = current + 1;
                for (const Edge& e : dag.pred[node]) {
                    t = std::max(t, issue[e.node] + e.latency);
                }
                return t;
            };

            int when = current + 1;
            std::vector<int> available;
            for (int node : ready) {
                if (earliest(node) <= when) available.push_back(node);
            }
            if (available.empty()) {                          // pipeline stall: wait for the first one
                when = earliest(ready.front());
                for (int node : ready) when = std::min(when, earliest(node));
                for (int node : ready) {
                    if (earliest(node) <= when) available.push_back(node);
                }
            }

            int best = available.front();
            for (int node : available) {
                const int a = dag.priority[node], b = dag.priority[best];
                if (a != b ? a > b
                           : (dag.succ[node].size() != dag.succ[best].size()
                                  ? dag.succ[node].size() > dag.succ[best].size()
                                  : node < best)) {
                    best = node;
                }
            }

            issue[best] = when;
            current = when;
            order.push_back(best);
            ready.erase(std::find(ready.begin(), ready.end(), best));

            for (const Edge& e : dag.succ[best]) {
                if (--waiting[e.node] == 0) ready.push_back(e.node);
            }
        }
        return order;
    }

    std::vector<int> identityOrder(int n) {
        std::vector<int> order(n);
        for (int i = 0; i < n; ++i) order[i] = i;
        return order;
    }

    // Best modelled cycle count we can reach for this instruction sequence.
    int bestCycles(const std::vector<Instruction*>& ins, const Latencies& L) {
        const Dag dag = buildDag(ins, L);
        return std::min(simulate(dag, identityOrder(dag.n)), simulate(dag, listSchedule(dag)));
    }

    std::string describeBlock(const BasicBlock* block) {
        std::string text = "block " + std::to_string(block->getId());
        if (!block->getLabels().empty()) {
            text += " (" + block->getLabels().front()->getName() + ")";
        }
        return text;
    }

} // namespace


Instruction_Scheduling::SequenceTiming
Instruction_Scheduling::timeSequence(const std::vector<Instruction*>& instructions, const Latencies& latencies) {
    SequenceTiming t;
    if (instructions.empty()) return t;
    const Dag dag = buildDag(instructions, latencies);
    std::vector<int> issue(dag.n, 0);
    int current = -1;
    for (int node = 0; node < dag.n; ++node) {
        int when = current + 1;
        for (const Edge& e : dag.pred[node]) when = std::max(when, issue[e.node] + e.latency);
        t.stallBefore.push_back(when - (current + 1));
        issue[node] = when;
        current = when;
    }
    t.cycles = current + 1;
    t.stalls = t.cycles - dag.n;
    return t;
}

Instruction_Scheduling::Instruction_Scheduling(ControlFlowGraph& cfg, const Parser& parser)
    : cfg(cfg), parser(parser), options(), reorderedBlocks(0), hoistedAcrossBranch(0), cyclesSaved(0) {}

Instruction_Scheduling::Instruction_Scheduling(ControlFlowGraph& cfg, const Parser& parser, const Options& options)
    : cfg(cfg), parser(parser), options(options), reorderedBlocks(0), hoistedAcrossBranch(0), cyclesSaved(0) {}

int Instruction_Scheduling::getReorderedBlocks() const { return reorderedBlocks; }
int Instruction_Scheduling::getHoistedCount() const    { return hoistedAcrossBranch; }
int Instruction_Scheduling::getCyclesSaved() const     { return cyclesSaved; }


// True if a directive (".option norvc", ".align", ...) sits between the two source lines.
bool Instruction_Scheduling::separatedByDirective(const Instruction* a, const Instruction* b) const {
    const int low  = std::min(a->getLineNumber(), b->getLineNumber());
    const int high = std::max(a->getLineNumber(), b->getLineNumber());
    auto it = std::upper_bound(directiveLines.begin(), directiveLines.end(), low);
    return it != directiveLines.end() && *it < high;
}


void Instruction_Scheduling::scheduleBlock(BasicBlock* block) {
    const std::vector<Instruction*> original = block->getInstructions();
    if (original.size() < 2) {
        return;
    }

    // Split into regions at directives; each region is scheduled on its own.
    std::vector<Instruction*> result;
    int cyclesBefore = 0;
    int cyclesAfter = 0;

    std::size_t begin = 0;
    while (begin < original.size()) {
        std::size_t end = begin + 1;
        while (end < original.size() && !separatedByDirective(original[end - 1], original[end])) {
            ++end;
        }

        const std::vector<Instruction*> region(original.begin() + begin, original.begin() + end);

        if (static_cast<int>(region.size()) < 2 || static_cast<int>(region.size()) > options.maxBlockSize) {
            result.insert(result.end(), region.begin(), region.end());
            cyclesBefore += static_cast<int>(region.size());
            cyclesAfter  += static_cast<int>(region.size());
        }
        else {
            const Dag dag = buildDag(region, options.activeLatencies());
            const int before = simulate(dag, identityOrder(dag.n));
            const std::vector<int> order = listSchedule(dag);
            const int after = simulate(dag, order);

            cyclesBefore += before;
            if (after < before) {
                for (int index : order) result.push_back(region[index]);
                cyclesAfter += after;
            }
            else {
                result.insert(result.end(), region.begin(), region.end());
                cyclesAfter += before;
            }
        }
        begin = end;
    }

    if (result == original) {
        return;
    }

    block->setInstructions(result);
    ++reorderedBlocks;
    cyclesSaved += cyclesBefore - cyclesAfter;

    if (options.verbose) {
        std::cout << "[Scheduling" << (options.label.empty() ? (options.forwarding ? "" : ", no forwarding")
                                                             : " for " + options.label)
                  << "] " << describeBlock(block) << ": " << cyclesBefore << " -> " << cyclesAfter << " cycles\n";
        for (std::size_t k = 0; k < result.size(); ++k) {
            if (result[k] != original[k]) {
                std::cout << "    slot " << k << ": line " << original[k]->getLineNumber() << " \""
                          << trim(original[k]->getRawLine()) << "\"  ->  line " << result[k]->getLineNumber()
                          << " \"" << trim(result[k]->getRawLine()) << "\"\n";
            }
        }
    }
}


// ------------------------------------------------------------ EBB extension

bool Instruction_Scheduling::hoistFromChild(BasicBlock* parent, BasicBlock* child, BasicBlock* other, LivenessAnalysis& liveness) {
    const std::vector<Instruction*> parentInstructions = parent->getInstructions();
    const std::vector<Instruction*> childInstructions  = child->getInstructions();

    Instruction* branch = parentInstructions.back();
    std::vector<Instruction*> body(parentInstructions.begin(), parentInstructions.end() - 1);

    std::set<std::string> branchReads;
    for (const std::string& r : branch->getNormalizedSources(true)) branchReads.insert(r);

    const int baseline = bestCycles(parentInstructions, options.activeLatencies());
    const auto& liveOnOtherPath = liveness.getIN(other);

    std::set<std::string> keptReads, keptWrites;      // instructions that stay in the child
    std::vector<Instruction*> hoisted;

    for (std::size_t k = 0; k < childInstructions.size(); ++k) {
        Instruction* in = childInstructions[k];

        const std::vector<std::string> reads = in->getNormalizedSources(true);
        std::string dest = in->getNormalizedDestination();
        if (dest == "zero") dest.clear();

        bool eligible =
            hoisted.size() + 1 < childInstructions.size() &&      // the child keeps at least one instruction
            isSpeculationSafe(in) &&
            !dest.empty() && dest != "sp" && dest != "ra" && dest != "gp" && dest != "tp" &&
            liveOnOtherPath.count(dest) == 0 &&                    // result is dead if the branch goes the other way
            branchReads.count(dest) == 0 &&                        // the branch must still see the old value
            keptWrites.count(dest) == 0 && keptReads.count(dest) == 0;

        if (eligible) {
            for (const std::string& r : reads) {
                if (keptWrites.count(r) != 0) { eligible = false; break; }   // needs a value made by a staying instruction
            }
        }

        if (eligible) {
            std::vector<Instruction*> trial = body;
            trial.insert(trial.end(), hoisted.begin(), hoisted.end());
            trial.push_back(in);
            trial.push_back(branch);

            if (bestCycles(trial, options.activeLatencies()) <= baseline) {   // fits into an idle slot
                hoisted.push_back(in);
                continue;
            }
        }

        for (const std::string& r : reads) keptReads.insert(r);
        if (!dest.empty()) keptWrites.insert(dest);
    }

    if (hoisted.empty()) {
        return false;
    }

    std::vector<Instruction*> newParent = body;
    newParent.insert(newParent.end(), hoisted.begin(), hoisted.end());
    newParent.push_back(branch);

    std::vector<Instruction*> newChild;
    for (Instruction* in : childInstructions) {
        if (std::find(hoisted.begin(), hoisted.end(), in) == hoisted.end()) newChild.push_back(in);
    }

    parent->setInstructions(newParent);
    child->setInstructions(newChild);
    hoistedAcrossBranch += static_cast<int>(hoisted.size());

    if (options.verbose) {
        for (Instruction* in : hoisted) {
            std::cout << "[Scheduling] hoisted line " << in->getLineNumber() << " \"" << trim(in->getRawLine())
                      << "\" from " << describeBlock(child) << " above the branch in " << describeBlock(parent) << "\n";
        }
    }
    return true;
}


void Instruction_Scheduling::hoistAcrossBranches() {
    LivenessAnalysis liveness(cfg);
    liveness.run();

    const std::vector<BasicBlock*> blocks = cfg.getBlocks();

    for (BasicBlock* parent : blocks) {
        if (parent->getInstructions().empty() || !isConditionalBranch(parent->getInstructions().back())) {
            continue;
        }
        const std::vector<BasicBlock*> successors = parent->getSuccessors();
        if (successors.size() != 2 || successors[0] == successors[1]) {
            continue;
        }

        for (int side = 0; side < 2; ++side) {
            BasicBlock* child = successors[side];
            BasicBlock* other = successors[1 - side];

            // Only a block that no one else can enter belongs to the EBB below this branch.
            if (child == parent || child->getPredecessors().size() != 1 || child->getInstructions().size() < 2) {
                continue;
            }
            if (hoistFromChild(parent, child, other, liveness)) {
                liveness.run();                         // the def/use sets of both blocks changed
            }
        }
    }
}


void Instruction_Scheduling::run() {
    directiveLines.clear();
    for (const Directive* directive : parser.getDirectives()) {
        directiveLines.push_back(directive->getLineNumber());
    }
    std::sort(directiveLines.begin(), directiveLines.end());

    reorderedBlocks = 0;
    hoistedAcrossBranch = 0;
    cyclesSaved = 0;

    if (options.crossBranch) {
        hoistAcrossBranches();
    }

    for (BasicBlock* block : cfg.getBlocks()) {
        scheduleBlock(block);
    }
}
