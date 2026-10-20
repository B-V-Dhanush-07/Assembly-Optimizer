#ifndef ASSEMBLY_WRITER_H
#define ASSEMBLY_WRITER_H

#include "Parser.h"
#include "ControlFlowGraph.h"

#include <iosfwd>
#include <string>

/* Writes the (optimized) program back out as a RISC-V .s file.

   Where the text comes from
   - Instructions and code labels : the CFG's blocks, in program order. Anything a
     pass deleted is therefore gone, anything it replaced or hoisted is where the
     pass put it, and blocks a pass created (e.g. LICM preheaders) are included.
   - Directives, data labels, comments : the Parser's original lines, re-emitted in
     their original order and interleaved with the blocks.
   - Inline comments ("add x1,x2,x3  # note") stay attached to their instruction.

   Comments/directives that sit between the instructions of a block are attached to the
   instruction that follows them in the source and are printed right before that
   instruction, wherever a pass (e.g. instruction scheduling) moved it. Comments of an
   instruction that was deleted fall to the next surviving one; text before a label or
   after the last instruction stays with its block.

   The Parser and the CFG must both still be alive (see Loop_Invariant_Motion and
   Loop_Unrolling, which own the blocks/instructions they create). */
class AssemblyWriter {
public:
    struct Options {
        int  indent = 4;                    // spaces before instructions
        bool keepInlineComments = true;     // re-attach "# ..." to its instruction
        bool keepOrphanComments = false;    // inline comments whose instruction was deleted
        std::string header;                 // optional first line, e.g. "# optimized by Assembly-Optimizer"
    };

private:
    const Parser& parser;
    const ControlFlowGraph& cfg;
    Options options;

public:
    AssemblyWriter(const Parser& parser, const ControlFlowGraph& cfg);
    AssemblyWriter(const Parser& parser, const ControlFlowGraph& cfg, const Options& options);

    // Writes the program to a stream.
    void write(std::ostream& out) const;

    // Returns the program as a string.
    std::string toString() const;

    // Writes the program to a file. Returns false (and fills 'error') on failure.
    bool writeToFile(const std::string& path, std::string* error = nullptr) const;
};

#endif