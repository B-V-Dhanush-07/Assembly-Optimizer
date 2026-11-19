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
        "<code>all</code>).</li>"
        "<li>Press <b>Optimize</b> (Ctrl+R or F5). The optimized code appears on the right. "
        "<span style='color:#d03c3c'>Red</span> lines were removed or changed in the input, "
        "<span style='color:#2e9a46'>green</span> lines are new or changed in the output.</li>"
        "<li><b>Copy</b> or <b>Save</b> the result with the buttons above the output box.</li>"
        "<li><b>Clear all</b> (left column, Ctrl+Shift+L) empties the input, output, pass log and check result.</li>"
        "</ol>"
        "<p>Both code boxes show <b>line numbers</b>. The <b>RISC-V reference card</b> button (F2) opens the "
        "card inside this program; zoom with the buttons or Ctrl+mouse wheel.</p>"
        "<p>The whole pass sequence repeats until the code stops changing (at most 10 rounds). "
        "The <i>Pass log</i> tab below lists what every pass changed.</p>"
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
        "<h3>Processors</h3>"
        "<p><code>rvss</code> is single cycle. <code>rv5-*</code> are 5-stage pipelines with or without a "
        "hazard unit (<code>h</code>/<code>nh</code>) and forwarding (<code>f</code>/<code>nf</code>). On "
        "<code>rv5-*</code> Kites does not print, so output is not compared there.</p>"
        "<p>Registers are shown by alias and number, e.g. <code>a0 (x10)</code>.</p>"
        "<p>Command line: <code>asmopt-cli in.s out.s all --verify --regs a0,a1,s0 --vm rv5-h-f</code></p>");

    const QString keys = tr(
        "<h2>Keyboard shortcuts</h2><table cellpadding='5'>"
        "<tr><td><b>Ctrl+O</b></td><td>Load a file</td></tr>"
        "<tr><td><b>Ctrl+R</b> / <b>F5</b></td><td>Optimize</td></tr>"
        "<tr><td><b>Ctrl+E</b></td><td>Evaluate on Kites (after Optimize)</td></tr>"
        "<tr><td><b>Ctrl+Shift+L</b></td><td>Clear all</td></tr>"
        "<tr><td><b>F2</b></td><td>RISC-V reference card</td></tr>"
        "<tr><td><b>Ctrl+S</b></td><td>Save the output</td></tr>"
        "<tr><td><b>Ctrl+Shift+C</b></td><td>Copy the output</td></tr>"
        "<tr><td><b>Ctrl+,</b></td><td>Settings</td></tr>"
        "<tr><td><b>F1</b></td><td>This help</td></tr>"
        "<tr><td><b>Ctrl+Q</b></td><td>Quit</td></tr></table>"
        "<p>(On macOS use Cmd instead of Ctrl.)</p>");

    tabs_ = new QTabWidget;
    tabs_->addTab(page(quick),       tr("Quick start"));
    tabs_->addTab(page(passes),      tr("Passes"));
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
