#include "CyclesView.h"

#include <QDoubleSpinBox>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QStyle>
#include <QToolButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

#include <cmath>

#include "AppSettings.h"

namespace {
QString count(double v) { return QString::fromStdString(CycleEstimator::formatCount(v)); }

QTableWidgetItem* cell(const QString& text, Qt::Alignment align = Qt::AlignRight | Qt::AlignVCenter) {
    auto* item = new QTableWidgetItem(text);
    item->setTextAlignment(align);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return item;
}

void setupTable(QTableWidget* t, const QStringList& headers) {
    t->setColumnCount(headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->verticalHeader()->setVisible(false);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionMode(QAbstractItemView::NoSelection);
    t->setShowGrid(false);
    t->setAlternatingRowColors(true);
    t->verticalHeader()->setDefaultSectionSize(t->fontMetrics().height() + 6);
}
}

CyclesView::CyclesView(QWidget* parent) : QWidget(parent) {
    QSettings s;
    clock_ = new QDoubleSpinBox;
    clock_->setRange(0.001, 100000.0);
    clock_->setDecimals(1);
    clock_->setSuffix(tr(" MHz"));
    clock_->setValue(s.value("cycles/clockMHz", 100.0).toDouble());
    clock_->setToolTip(tr("Clock frequency used to turn cycles into time"));
    loops_ = new QSpinBox;
    loops_->setRange(1, 100000);
    loops_->setSuffix(tr(" x"));
    loops_->setValue(s.value("cycles/loopIterations", 10).toInt());
    loops_->setToolTip(tr("How many times a loop is assumed to run when its trip count cannot be worked out "
                          "(counted loops such as 'li t0, 8 ... bnez t0, loop' use the exact count)"));
    cpu_ = new QLabel;
    cpu_->setObjectName(QStringLiteral("hint"));

    auto* controls = new QHBoxLayout;
    controls->addWidget(new QLabel(tr("Clock:")));
    controls->addWidget(clock_);
    controls->addSpacing(12);
    controls->addWidget(new QLabel(tr("Unknown loops run:")));
    controls->addWidget(loops_);
    controls->addStretch(1);
    controls->addWidget(cpu_);
    auto* how = new QToolButton;
    how->setText(tr("How is this estimated?"));
    how->setIcon(style()->standardIcon(QStyle::SP_MessageBoxInformation));
    how->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    how->setAutoRaise(true);
    how->setCursor(Qt::PointingHandCursor);
    how->setToolTip(tr("Static estimate - nothing is run. Click for the details."));
    connect(how, &QToolButton::clicked, this, &CyclesView::explain);
    controls->addWidget(how);

    headline_ = new QLabel(tr("Press Optimize to estimate cycles and run time."));
    headline_->setTextFormat(Qt::RichText);

    table_ = new QTableWidget;
    setupTable(table_, {tr("Estimate"), tr("Before"), tr("After"), tr("Change")});
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c < 4; ++c) table_->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);

    blocks_ = new QTableWidget;
    setupTable(blocks_, {tr("Block (after)"), tr("Runs"), tr("Instr."), tr("Stalls"), tr("Cycles")});
    blocks_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c < 5; ++c) blocks_->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    blocks_->setToolTip(tr("Where the optimized program spends its cycles: runs = estimated executions, "
                           "stalls = cycles one execution waits for operands, cycles = runs x (instructions + stalls)"));

    auto* split = new QSplitter(Qt::Horizontal);
    split->addWidget(table_);
    split->addWidget(blocks_);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    split->setChildrenCollapsible(false);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);
    layout->addLayout(controls);
    layout->addWidget(headline_);
    layout->addWidget(split, 1);

    auto changed = [this] {
        QSettings st;
        st.setValue("cycles/clockMHz", clock_->value());
        st.setValue("cycles/loopIterations", loops_->value());
        recompute();
    };
    connect(clock_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, changed);
    connect(loops_, QOverload<int>::of(&QSpinBox::valueChanged), this, changed);
}

// The explanation that used to sit under the tables, now one click away.
void CyclesView::explain() {
    QMessageBox box(this);
    box.setWindowTitle(tr("How the cycle estimate works"));
    box.setIcon(QMessageBox::Information);
    box.setTextFormat(Qt::RichText);
    box.setText(tr("<b>A static estimate: nothing is run.</b>"));
    box.setInformativeText(tr(
        "<p><b>total cycles = executed + stalls + branch penalty + fill</b></p>"
        "<ul>"
        "<li><b>Executed:</b> every block's instructions &times; how often it runs. A loop counts its real number "
        "of turns when it can be worked out (for example <code>li t0, 8 &hellip; bnez t0, loop</code>), otherwise the "
        "<i>Unknown loops run</i> value; a function counts once per call.</li>"
        "<li><b>Stalls:</b> cycles the pipeline waits for a value that is not ready yet, with the same latencies the "
        "scheduler uses for the target processor.</li>"
        "<li><b>Branch penalty:</b> 2 cycles each time a branch or jump is taken (a loop's back branch every turn "
        "but the last, other branches half the time).</li>"
        "<li><b>Fill:</b> 4 cycles before the first instruction finishes in a 5-stage pipeline.</li>"
        "</ul>"
        "<p>CPI = cycles &divide; executed instructions &nbsp;&middot;&nbsp; time = cycles &divide; clock</p>"));
    box.exec();
}

void CyclesView::setPrograms(const QString& original, const QString& optimized,
                             const QString& processor, const QString& optimizedFor) {
    original_ = original;
    optimized_ = optimized;
    processor_ = processor;
    optimizedFor_ = optimizedFor;
    have_ = true;
    recompute();
}

void CyclesView::setProcessor(const QString& processor) {
    processor_ = processor;
    if (have_) recompute();
}

void CyclesView::clear() {
    have_ = false;
    original_.clear();
    optimized_.clear();
    table_->setRowCount(0);
    blocks_->setRowCount(0);
    headline_->setText(tr("Press Optimize to estimate cycles and run time."));
    cpu_->clear();
}

void CyclesView::recompute() {
    if (!have_) return;
    if (!dir_ || !dir_->isValid()) dir_ = std::make_unique<QTemporaryDir>();
    const QString a = dir_->filePath(QStringLiteral("before.s")), b = dir_->filePath(QStringLiteral("after.s"));
    auto write = [](const QString& path, const QString& text) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
        f.write(text.toUtf8());
        return true;
    };
    if (!write(a, original_) || !write(b, optimized_)) {
        headline_->setText(tr("<span style='color:#d03c3c'>Could not write temporary files for the estimate.</span>"));
        return;
    }
    CycleEstimator::Options o;
    o.processor = processor_.toStdString();
    o.clockMHz = clock_->value();
    o.loopIterations = loops_->value();
    before_ = CycleEstimator::estimate(a.toStdString(), o);
    after_  = CycleEstimator::estimate(b.toStdString(), o);
    fillTable();
    emit estimated();
}

void CyclesView::fillTable() {
    const CycleEstimator::Estimate& b = before_;
    const CycleEstimator::Estimate& a = after_;
    cpu_->setText(tr("Timed on: %1").arg(AppSettings::processorLabel(processor_)));
    if (!b.ok || !a.ok) {
        headline_->setText(tr("<span style='color:#d03c3c'>Estimate failed: %1</span>")
                               .arg(QString::fromStdString(!b.ok ? b.error : a.error).toHtmlEscaped()));
        table_->setRowCount(0);
        blocks_->setRowCount(0);
        return;
    }

    const double speed = CycleEstimator::speedup(b, a);
    const double saved = b.cycles - a.cycles;
    QString head;
    if (std::llround(saved) == 0)
        head = tr("<b>No change</b> in estimated cycles");
    else if (saved > 0)
        head = tr("<span style='color:#2e9a46'><b>%1x faster</b></span> &nbsp;-&nbsp; %2 fewer cycles (%3%)")
                   .arg(speed, 0, 'f', 2).arg(count(saved)).arg(-100.0 * saved / b.cycles, 0, 'f', 1);
    else
        head = tr("<span style='color:#d03c3c'><b>%1x slower</b></span> &nbsp;-&nbsp; %2 more cycles (+%3%)")
                   .arg(1.0 / speed, 0, 'f', 2).arg(count(-saved)).arg(-100.0 * saved / b.cycles, 0, 'f', 1);
    if (!optimizedFor_.isEmpty() && optimizedFor_ != processor_)
        head += tr("<br><span style='color:#c08000'>The output was scheduled for %1 - press Optimize to schedule it "
                   "for this processor.</span>").arg(AppSettings::processorLabel(optimizedFor_).toHtmlEscaped());
    headline_->setText(head);

    struct Row { QString name, tip; double before, after; bool percent; int decimals; };
    QVector<Row> rows = {
        {tr("Instructions in the file"), tr("Lines of real instructions (NOPs included)"),
         double(b.staticInstructions), double(a.staticInstructions), true, 0},
        {tr("Executed instructions"), tr("Every block's instructions x how often it runs"), b.executed, a.executed, true, 0},
    };
    {
        rows.append({tr("Stall cycles"), tr("Cycles the pipeline waits for an operand"),
                     b.stallCycles, a.stallCycles, true, 0});
        rows.append({tr("Branch / jump penalty"), tr("2 flushed cycles per taken branch or jump"),
                     b.branchPenalty, a.branchPenalty, true, 0});
        rows.append({tr("Pipeline fill"), tr("Cycles before the first instruction completes"),
                     double(b.fill), double(a.fill), false, 0});
    }
    rows.append({tr("Total cycles"), tr("Executed + stalls + penalty + fill"), b.cycles, a.cycles, true, 0});
    rows.append({tr("CPI"), tr("Cycles per executed instruction (1.00 is the best an in-order pipeline can do)"),
                 b.cpi, a.cpi, false, 2});
    rows.append({tr("Time @ %1 MHz").arg(a.clockMHz), tr("Total cycles / clock"),
                 b.microseconds, a.microseconds, true, -1});

    table_->setRowCount(rows.size());
    for (int r = 0; r < rows.size(); ++r) {
        const Row& row = rows[r];
        auto value = [&](double v) {
            if (row.decimals < 0) return QString::fromStdString(CycleEstimator::formatTime(v));
            return row.decimals > 0 ? QString::number(v, 'f', row.decimals) : count(v);
        };
        const double diff = row.after - row.before;
        QString change = QStringLiteral("-");
        if (std::abs(diff) > (row.decimals == 2 ? 0.005 : 0.5)) {
            if (row.decimals < 0)      change = (diff > 0 ? QStringLiteral("+") : QStringLiteral("-")) +
                                                QString::fromStdString(CycleEstimator::formatTime(std::abs(diff)));
            else if (row.decimals > 0) change = QString::asprintf("%+.2f", diff);
            else                       change = (diff > 0 ? QStringLiteral("+") : QString()) + count(diff);
            if (row.percent && row.before > 0) change += QString::asprintf("  (%+.1f%%)", 100.0 * diff / row.before);
        }
        auto* name = cell(row.name, Qt::AlignLeft | Qt::AlignVCenter);
        name->setToolTip(row.tip);
        QFont bold = name->font();
        if (row.name == tr("Total cycles")) { bold.setBold(true); name->setFont(bold); }
        table_->setItem(r, 0, name);
        table_->setItem(r, 1, cell(value(row.before)));
        table_->setItem(r, 2, cell(value(row.after)));
        auto* c = cell(change);
        if (change != QLatin1String("-")) c->setForeground(diff < 0 ? QColor(46, 154, 70) : QColor(208, 60, 60));
        table_->setItem(r, 3, c);
    }

    // where the optimized program spends its time, biggest first
    std::vector<CycleEstimator::Block> list = a.blocks;
    std::stable_sort(list.begin(), list.end(), [](const auto& x, const auto& y) { return x.cycles > y.cycles; });
    blocks_->setRowCount(static_cast<int>(list.size()));
    for (int r = 0; r < static_cast<int>(list.size()); ++r) {
        const CycleEstimator::Block& blk = list[static_cast<size_t>(r)];
        QString name = QString::fromStdString(blk.name);
        if (blk.loopDepth > 0) name += tr("  (loop%1)").arg(blk.loopDepth > 1 ? QStringLiteral(" x%1").arg(blk.loopDepth) : QString());
        if (blk.runs == 0) name += tr("  (never runs)");
        blocks_->setItem(r, 0, cell(name, Qt::AlignLeft | Qt::AlignVCenter));
        blocks_->setItem(r, 1, cell(count(blk.runs)));
        blocks_->setItem(r, 2, cell(QString::number(blk.instructions)));
        blocks_->setItem(r, 3, cell(QString::number(blk.stalls)));
        blocks_->setItem(r, 4, cell(count(blk.cycles)));
    }
}
