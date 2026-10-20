#include "AssemblyWriter.h"

#include "AssemblyLines/Comment.h"
#include "AssemblyLines/Directive.h"
#include "AssemblyLines/Instruction.h"
#include "AssemblyLines/Label.h"

#include <algorithm>
#include <climits>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

    std::string trim(const std::string& s) {
        const std::size_t first = s.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) {
            return "";
        }
        const std::size_t last = s.find_last_not_of(" \t\r\n");
        return s.substr(first, last - first + 1);
    }

    bool isDataSectionName(const std::string& name) {
        return name == ".data" || name == ".bss" || name == ".rodata" ||
               name == ".sdata" || name == ".sbss";
    }

    // Directives that are conventionally written in column 0.
    bool isColumnZeroDirective(const std::string& name) {
        return name == ".text" || isDataSectionName(name) || name == ".section" ||
               name == "section" || name == ".globl" || name == ".global" ||
               name == "globl" || name == "global" || name == ".option" ||
               name == ".file" || name == ".attribute";
    }

    struct NonCodeLine {
        int index;                // position in the parser's line list
        std::string text;         // fully formatted output (without newline)
    };

} // namespace


AssemblyWriter::AssemblyWriter(const Parser& parser, const ControlFlowGraph& cfg)
    : parser(parser), cfg(cfg), options() {}

AssemblyWriter::AssemblyWriter(const Parser& parser, const ControlFlowGraph& cfg, const Options& options)
    : parser(parser), cfg(cfg), options(options) {}


void AssemblyWriter::write(std::ostream& out) const {

    const std::vector<AssemblyLine*>& lines = parser.getLines();
    const std::vector<BasicBlock*>& blocks = cfg.getBlocks();
    const int total = static_cast<int>(lines.size());
    const std::string pad(static_cast<std::size_t>(std::max(0, options.indent)), ' ');

    // ---- 1. lookup tables ---------------------------------------------------

    std::unordered_map<const AssemblyLine*, int> indexOf;     // line object -> position
    std::map<int, int> firstIndexOfLineNumber;                // source line -> first position

    for (int i = 0; i < total; ++i) {
        indexOf[lines[i]] = i;
        firstIndexOfLineNumber.insert({lines[i]->getLineNumber(), i});
    }

    // Labels / instructions that are still part of the program.
    std::unordered_set<const Label*> labelsInBlocks;
    for (const BasicBlock* block : blocks) {
        for (const Label* label : block->getLabels()) {
            labelsInBlocks.insert(label);
        }
    }

    // Which source lines carry real content besides a comment?
    std::set<int> lineHasCode;       // instruction or directive on that line
    for (int i = 0; i < total; ++i) {
        if (dynamic_cast<const Instruction*>(lines[i]) != nullptr ||
            dynamic_cast<const Directive*>(lines[i]) != nullptr) {
            lineHasCode.insert(lines[i]->getLineNumber());
        }
    }

    // ---- 2. classify comments: whole-line vs inline -------------------------

    std::map<int, std::string> inlineComment;     // source line -> "# text"
    std::vector<bool> isInline(total, false);

    for (int i = 0; i < total; ++i) {
        const Comment* comment = dynamic_cast<const Comment*>(lines[i]);
        if (comment == nullptr) {
            continue;
        }
        const std::string text = trim(comment->getRawLine());
        // A comment that shares its source line with other content is an inline comment.
        const bool shares = (i > 0 && lines[i - 1]->getLineNumber() == comment->getLineNumber());
        if (shares && !text.empty()) {
            isInline[i] = true;
            inlineComment[comment->getLineNumber()] = text;
        }
    }

    std::set<int> usedInline;     // source lines whose inline comment was already printed

    auto takeInline = [&](int sourceLine) -> std::string {
        if (!options.keepInlineComments) {
            return "";
        }
        auto it = inlineComment.find(sourceLine);
        if (it == inlineComment.end() || usedInline.count(sourceLine) != 0) {
            return "";
        }
        usedInline.insert(sourceLine);
        return "  " + it->second;
    };

    // ---- 3. everything that is not an instruction or a block label ----------

    std::vector<NonCodeLine> nonCode;
    bool inData = false;

    for (int i = 0; i < total; ++i) {
        const AssemblyLine* line = lines[i];

        if (const Directive* directive = dynamic_cast<const Directive*>(line)) {
            const std::string& name = directive->getName();

            if (isDataSectionName(name)) {
                inData = true;
            }
            else if (name == ".text") {
                inData = false;
            }
            else if (name == ".section" || name == "section") {
                const std::vector<std::string>& args = directive->getArguments();
                const std::string section = args.empty() ? "" : trim(args[0]);
                inData = section.rfind(".text", 0) != 0;
            }

            std::string text = (isColumnZeroDirective(name) ? "" : pad) + trim(directive->getRawLine());
            text += takeInline(directive->getLineNumber());
            nonCode.push_back({i, text});
            continue;
        }

        if (const Label* label = dynamic_cast<const Label*>(line)) {
            if (labelsInBlocks.count(label) != 0) {
                continue;                       // printed together with its block
            }
            if (!inData && label->getNextInstruction() != nullptr) {
                continue;                       // label of a deleted block: drop it
            }

            // Data label (or a label at the very end of the text): keep it, and keep a
            // directive written on the same source line ("scratch: .word 0") together with it.
            std::string text = trim(label->getRawLine());

            if (i + 1 < total) {
                const Directive* next = dynamic_cast<const Directive*>(lines[i + 1]);
                if (next != nullptr && next->getLineNumber() == label->getLineNumber()) {
                    text += "    " + trim(next->getRawLine());
                    text += takeInline(next->getLineNumber());
                    nonCode.push_back({i, text});
                    ++i;                        // the directive is already printed
                    continue;
                }
            }
            text += takeInline(label->getLineNumber());
            nonCode.push_back({i, text});
            continue;
        }

        if (const Comment* comment = dynamic_cast<const Comment*>(line)) {
            if (isInline[i]) {
                if (options.keepOrphanComments && usedInline.count(comment->getLineNumber()) == 0 &&
                    lineHasCode.count(comment->getLineNumber()) == 0) {
                    nonCode.push_back({i, trim(comment->getRawLine())});
                }
                continue;
            }
            const std::string text = trim(comment->getRawLine());
            nonCode.push_back({i, text.empty() ? "" : (inData ? "" : pad) + text});
            continue;
        }
        // Instructions: printed from the blocks.
    }

    // ---- 4. where does each block belong in the original text? --------------

    auto positionOf = [&](const AssemblyLine* line) -> int {
        auto direct = indexOf.find(line);
        if (direct != indexOf.end()) {
            return direct->second;
        }
        // Replacement instructions keep the source line number of what they replaced.
        auto byLine = firstIndexOfLineNumber.find(line->getLineNumber());
        return (byLine != firstIndexOfLineNumber.end()) ? byLine->second : -1;
    };

    std::vector<int> anchor(blocks.size(), -1);

    for (std::size_t b = 0; b < blocks.size(); ++b) {
        int best = INT_MAX;

        for (const Label* label : blocks[b]->getLabels()) {
            auto it = indexOf.find(label);          // blocks created by a pass have unknown labels
            if (it != indexOf.end()) {
                best = std::min(best, it->second);
            }
        }
        if (best == INT_MAX) {
            for (const Instruction* instruction : blocks[b]->getInstructions()) {
                const int p = positionOf(instruction);
                if (p >= 0) {
                    best = std::min(best, p);
                }
            }
            // The block's original first instruction may have been moved out (hoisted above a
            // branch, scheduled elsewhere) or deleted: its source position still marks where
            // the block starts, so comments in front of it stay with this block.
            if (blocks[b]->getSourceLeader() != nullptr) {
                const int p = positionOf(blocks[b]->getSourceLeader());
                if (p >= 0) {
                    best = std::min(best, p);
                }
            }
        }
        anchor[b] = (best == INT_MAX) ? -1 : best;
    }

    std::vector<int> sortedAnchors;
    for (int a : anchor) {
        if (a >= 0) {
            sortedAnchors.push_back(a);
        }
    }
    std::sort(sortedAnchors.begin(), sortedAnchors.end());

    // ---- 5. emit -------------------------------------------------------------

    if (!options.header.empty()) {
        out << options.header << '\n';
    }

    // 'emitted' lets a comment/directive be printed ahead of its own instruction even when
    // a pass (e.g. instruction scheduling) moved that instruction away from its source order.
    std::vector<bool> emitted(nonCode.size(), false);
    std::size_t cursor = 0;

    auto flushUpTo = [&](int limit) {
        while (cursor < nonCode.size() && nonCode[cursor].index < limit) {
            if (!emitted[cursor]) {
                out << nonCode[cursor].text << '\n';
                emitted[cursor] = true;
            }
            ++cursor;
        }
    };

    for (std::size_t b = 0; b < blocks.size(); ++b) {
        const BasicBlock* block = blocks[b];

        int spanStart = anchor[b];
        int spanEnd = INT_MAX;
        if (spanStart >= 0) {
            auto next = std::upper_bound(sortedAnchors.begin(), sortedAnchors.end(), spanStart);
            if (next != sortedAnchors.end()) {
                spanEnd = *next;
            }
            flushUpTo(spanStart);
        }

        for (const Label* label : block->getLabels()) {
            out << trim(label->getRawLine()) << '\n';
        }

        const std::vector<Instruction*>& instructions = block->getInstructions();

        // Whole-line comments and directives that sit between this block's instructions
        // belong to the instruction that FOLLOWS them in the source. Work that out from the
        // source order, then print them right before that instruction wherever the pass
        // put it: a reordered/hoisted/removed instruction never strands its comments.
        std::vector<std::vector<std::size_t>> attached(instructions.size());

        if (spanStart >= 0) {
            std::vector<std::pair<int, std::size_t>> sourceOrder;       // (source position, slot)
            for (std::size_t k = 0; k < instructions.size(); ++k) {
                const int p = positionOf(instructions[k]);
                if (p >= spanStart && p < spanEnd) {
                    sourceOrder.push_back({p, k});
                }
            }
            std::stable_sort(sourceOrder.begin(), sourceOrder.end(),
                [](const std::pair<int, std::size_t>& a, const std::pair<int, std::size_t>& b) { return a.first < b.first; });

            int previous = spanStart - 1;
            std::size_t scan = cursor;
            for (const auto& entry : sourceOrder) {
                while (scan < nonCode.size() && nonCode[scan].index <= previous) {
                    ++scan;
                }
                for (std::size_t j = scan; j < nonCode.size() && nonCode[j].index < entry.first; ++j) {
                    if (!emitted[j]) {
                        attached[entry.second].push_back(j);
                    }
                }
                previous = std::max(previous, entry.first);
            }
        }

        for (std::size_t k = 0; k < instructions.size(); ++k) {
            const Instruction* instruction = instructions[k];

            for (std::size_t j : attached[k]) {
                if (!emitted[j]) {
                    out << nonCode[j].text << '\n';
                    emitted[j] = true;
                }
            }
            out << pad << trim(instruction->getRawLine())
                << takeInline(instruction->getLineNumber()) << '\n';
        }
    }

    flushUpTo(INT_MAX);
}


std::string AssemblyWriter::toString() const {
    std::ostringstream out;
    write(out);
    return out.str();
}


bool AssemblyWriter::writeToFile(const std::string& path, std::string* error) const {
    std::ofstream file(path);

    if (!file.is_open()) {
        if (error != nullptr) {
            *error = "Could not open output file: " + path;
        }
        return false;
    }

    write(file);
    file.flush();

    if (!file.good()) {
        if (error != nullptr) {
            *error = "Failed while writing output file: " + path;
        }
        return false;
    }
    return true;
}