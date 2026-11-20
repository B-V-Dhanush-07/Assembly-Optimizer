#include "HelpDialog.h"

#include <QDialogButtonBox>
#include <QTabWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

#include "Optimizer.h"

namespace {
QTextBrowser* page(const QString& html) {
    auto* b = new QTextBrowser;
    b->setOpenExternalLinks(true);
    b->setHtml(html);
    return b;
}
}

HelpDialog::HelpDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Help - RISC-V Assembly Optimizer"));
    setModal(false);

    const QString quick = tr(
        "<h2>Quick start</h2>"
        "<ol>"
        "<li><b>Load</b> a RISC-V <code>.s</code> file with <i>Load file</i> above the input box (or Ctrl+O), "
        "or paste assembly straight into the input box.</li>"
        "<li>Tick the <b>passes</b> you want in the left column (<i>Select all</i> = every pass of "
        "<code>all</code>) and pick the <b>Target processor</b> the code will run on.</li>"
        "<li>Press <b>Optimize</b> (Ctrl+R or F5). The optimized code appears on the right and every "
        "line that differs is coloured (see <i>Reading the colours</i> below).</li>"
        "<li><b>Copy</b> or <b>Save</b> the result with the buttons above the output box.</li>"
        "<li><b>Clear all</b> (left column, Ctrl+Shift+L) empties the input, output, pass log and check result.</li>"
        "</ol>"
        "<h3>Reading the colours</h3>"
        "<table cellpadding='3'>"
        "<tr><td style='color:#dc3c3c'><b>&#9632; Removed</b></td><td><code>&minus;</code></td>"
        "<td>input line that is gone from the output</td></tr>"
        "<tr><td style='color:#e19614'><b>&#9632; Changed</b></td><td><code>~12</code></td>"
        "<td>rewritten in place: the new text is output line 12 (and the other way round)</td></tr>"
        "<tr><td style='color:#3c78e6'><b>&#9632; Moved</b></td><td><code>&rarr;12</code> / <code>&larr;5</code></td>"
        "<td>the very same instruction, reordered (scheduling, loop-invariant motion): input line 5 is now "
        "output line 12</td></tr>"
        "<tr><td style='color:#32aa50'><b>&#9632; Added</b></td><td><code>+</code></td>"
        "<td>new in the output (unrolling, a rewrite)</td></tr></table>"
        "<p>The tag is drawn in the line-number column next to the coloured strip. Hover it for a sentence "
        "explaining the change; click a <code>&rarr;N</code> / <code>~N</code> tag to jump to the matching line in "
        "the other box. Only the smallest set of lines is marked as moved: if two instructions swap places, one "
        "of them is shown as moved.</p>"
        "<p>The whole pass sequence repeats until the code stops changing (at most 10 rounds). "
        "The <i>Pass log</i> tab below lists what every pass changed.</p>"
        "<h3>How much did it improve?</h3>"
        "<p>After Optimize, the tiles above the code boxes show instructions, estimated cycles (and the speed-up), "
        "stall cycles, run time, changed lines and how many passes did something. The <b>Analytics</b> tab shows "
        "the same as charts - before vs after, changes per pass, instruction mix; hover a bar for its numbers.</p>"
        "<h3>Cycles and run time</h3>"
        "<p>The <b>Cycles &amp; time</b> tab estimates how long the input and the output take on the target "
        "processor: executed instructions, stall cycles, branch penalty, total cycles, CPI and the run time at a "
        "clock you choose. The summary under Optimize shows the result in one line "
        "(<i>Est. cycles: 71 &rarr; 30 (2.37x faster)</i>). It is a static estimate - nothing is run - so loops whose "
        "trip count cannot be worked out are assumed to run the number of times set in the tab (10 by default). "
        "<i>How is this estimated?</i> in the tab explains the model.</p>"
        "<h3>Bottom panel</h3>"
        "<p>The buttons at the right of the tabs (Collapse, Normal, Expand) shrink the panel to its tab bar, "
        "restore it, or let it fill the window. Clicking a tab opens a collapsed panel; double-clicking a tab "
        "switches between normal and full height.</p>"
        "<h3>Checking the result</h3>"
        "<p>After Optimize, press <b>Evaluate</b> in the <i>Equivalence check</i> box (left column, Ctrl+E) "
        "to run the original and the optimized program on the Kites simulator and compare them. It runs only "
        "when you press it. Pick which registers must match right there, or open "
        "<b>Settings</b> (Ctrl+,) for the full register list, the processor model, the time-out and the "
        "<code>kites-cli</code> path. Settings can be changed at any time, even while a check is running.</p>");

    QString passes = tr("<h2>Passes</h2><table cellspacing='0' cellpadding='5' border='1'>"
                        "<tr><th>Key</th><th>Pass</th><th>What it does</th><th>In <i>all</i></th></tr>");
    for (const Optimizer::PassInfo& p : Optimizer::passes())
        passes += QStringLiteral("<tr><td><code>%1</code></td><td>%2</td><td>%3</td><td align='center'>%4</td></tr>")
                      .arg(QString::fromUtf8(p.key), QString::fromUtf8(p.title),
                           QString::fromUtf8(p.description).toHtmlEscaped(),
                           p.inAll ? QStringLiteral("&#10003;") : QString());
    passes += QStringLiteral("</table>") +
              tr("<p><code>sched</code> and <code>schedx</code> are alternatives: ticking one unticks the other.</p>");

    const QString equivalence = tr(
        "<h2>Equivalence check (Kites)</h2>"
        "<p>Both programs are run on <code>kites-cli</code>. They are <b>equivalent</b> when both finish "
        "without an error or time-out and they have:</p>"
        "<ul><li>the same program output (print / exit syscalls),</li>"
        "<li>the same data memory (from <code>0x10000000</code>, size set in Settings),</li>"
        "<li>the same values in the <b>compared registers</b>.</li></ul>"
        "<h3>Which registers?</h3>"
        "<ul><li><b>Return (a0/x10, a1/x11)</b> - the default. The optimizer may change registers that are dead at "
        "the end (that is what dead code elimination does), so only the results are compared.</li>"
        "<li><b>All (x1-x31)</b> - strict. Every register must end with the same value; passes that drop "
        "dead writes will usually fail this.</li>"
        "<li><b>Custom</b> - any set, for example the saved registers s0-s11 your caller relies on.</li></ul>"
        "<p>Registers that are not compared but differ are still listed as notes in the report.</p>"
        "<h3>After every pass</h3>"
        "<p>Checks the code after each pass that changed it and stops at the first one that breaks "
        "equivalence, so you can see exactly which pass (and which round) is wrong.</p>"
        "<h3>Kites processor (VM)</h3>"
        "<p>Single-cycle, 5-stage with forwarding or 5-stage without forwarding. On the 5-stage ones Kites does not "
        "print, so program output is not compared there (data memory and registers still are).</p>"
        "<p>Registers are shown by alias and number, e.g. <code>a0 (x10)</code>.</p>"
        "<p>Command line: <code>asmopt-cli in.s out.s all --cpu fwd --verify --vm fwd --regs a0,a1,s0</code></p>");

    const QString processors = tr(
        "<h2>Target processor</h2>"
        "<p>The <b>Target processor</b> box (left column, also in Settings) says which pipeline the optimized "
        "code is for. Scheduling (<code>sched</code>, <code>schedx</code>) reorders instructions to avoid that "
        "pipeline's stalls, using its latencies:</p>"
        "<table cellspacing='0' cellpadding='4' border='1'>"
        "<tr><th>Processor</th><th>Scheduler latencies</th></tr>"
        "<tr><td>5-stage pipeline with forwarding (default)</td><td>ALU 1, load 2 (1 stall), mul 3, div 20</td></tr>"
        "<tr><td>5-stage pipeline without forwarding</td><td>ALU/load 3 (2 stalls), mul 5, div 22</td></tr>"
        "</table>"
        "<p>With forwarding a result is usable by the very next instruction; without it every result goes "
        "through the register file first, so the scheduler puts more independent instructions between a "
        "producer and its user.</p>"
        "<p>Command line: <code>asmopt-cli in.s out.s all --cpu nofwd</code> "
        "(<code>asmopt-cli --cpu list</code> explains the names).</p>");

    const QString keys = tr(
        "<h2>Keyboard shortcuts</h2><table cellpadding='5'>"
        "<tr><td><b>Ctrl+O</b></td><td>Load a file</td></tr>"
        "<tr><td><b>Ctrl+R</b> / <b>F5</b></td><td>Optimize</td></tr>"
        "<tr><td><b>Ctrl+E</b></td><td>Evaluate on Kites (after Optimize)</td></tr>"
        "<tr><td><b>Ctrl+Shift+L</b></td><td>Clear all</td></tr>"
        "<tr><td><b>Ctrl+J</b></td><td>Collapse / open the bottom panel</td></tr>"
        "<tr><td><b>Ctrl+Shift+J</b></td><td>Bottom panel full height / back</td></tr>"
        "<tr><td><b>Ctrl+S</b></td><td>Save the output</td></tr>"
        "<tr><td><b>Ctrl+Shift+C</b></td><td>Copy the output</td></tr>"
        "<tr><td><b>Ctrl+,</b></td><td>Settings</td></tr>"
        "<tr><td><b>F1</b></td><td>This help</td></tr>"
        "<tr><td><b>Ctrl+Q</b></td><td>Quit</td></tr></table>"
        "<p>(On macOS use Cmd instead of Ctrl.)</p>");

    tabs_ = new QTabWidget;
    tabs_->addTab(page(quick),       tr("Quick start"));
    tabs_->addTab(page(passes),      tr("Passes"));
    tabs_->addTab(page(processors),  tr("Processor"));
    tabs_->addTab(page(equivalence), tr("Equivalence check"));
    tabs_->addTab(page(keys),        tr("Shortcuts"));

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(tabs_);
    layout->addWidget(buttons);
    resize(680, 560);
}

void HelpDialog::showPage(Page p) { tabs_->setCurrentIndex(static_cast<int>(p)); }
