#include "PassPanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

#include "DiffUtil.h"
#include "Optimizer.h"

PassPanel::PassPanel(QWidget* parent) : QWidget(parent) {
    auto* group = new QGroupBox(tr("Passes"));
    auto* groupLayout = new QVBoxLayout(group);
    groupLayout->setSpacing(3);

    const std::vector<Optimizer::PassInfo>& passes = Optimizer::passes();
    for (size_t i = 0; i < passes.size(); ++i) {
        const Optimizer::PassInfo& p = passes[i];
        // "&&": a single & would be taken as a keyboard mnemonic and disappear
        auto* box = new QCheckBox(QString::fromUtf8(p.title).replace(QLatin1Char('&'), QStringLiteral("&&")));
        box->setToolTip(QStringLiteral("<b>%1</b> (%2)<br>%3")
                            .arg(QString::fromUtf8(p.title), QString::fromUtf8(p.key),
                                 QString::fromUtf8(p.description).toHtmlEscaped()));
        box->setChecked(p.inAll);
        groupLayout->addWidget(box);

        boxes_.push_back(box);
        keys_.push_back(QString::fromUtf8(p.key));

        const int index = static_cast<int>(i);
        connect(box, &QCheckBox::toggled, this, [this, index](bool on) { passToggled(index, on); });
    }

    auto* allBtn  = new QPushButton(tr("Select all"));
    auto* noneBtn = new QPushButton(tr("Select none"));
    allBtn->setToolTip(tr("Every pass that 'all' runs (schedx is left out)"));
    connect(allBtn,  &QPushButton::clicked, this, &PassPanel::selectAll);
    connect(noneBtn, &QPushButton::clicked, this, &PassPanel::selectNone);
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(allBtn);
    buttons->addWidget(noneBtn);
    groupLayout->addLayout(buttons);

    runBtn_ = new QPushButton(tr("Optimize"));
    runBtn_->setObjectName(QStringLiteral("primary"));
    runBtn_->setToolTip(tr("Run the ticked passes (Ctrl+R / F5)"));
    runBtn_->setMinimumHeight(38);
    runBtn_->setCursor(Qt::PointingHandCursor);
    connect(runBtn_, &QPushButton::clicked, this, &PassPanel::optimizeRequested);

    auto* clearBtn = new QPushButton(tr("Clear all"));
    clearBtn->setToolTip(tr("Empty the input, the optimized output, the pass log and the equivalence "
                            "result (Ctrl+Shift+L)"));
    clearBtn->setCursor(Qt::PointingHandCursor);
    connect(clearBtn, &QPushButton::clicked, this, &PassPanel::clearAllRequested);

    summary_ = new QLabel;
    summary_->setWordWrap(true);

    // one row per colour, the same colours DiffUtil gives the lines and gutter markers
    auto swatch = [](DiffUtil::Change kind) {
        return QStringLiteral("<span style='color:%1'>&#9632;</span>").arg(DiffUtil::color(kind).name());
    };
    auto* legend = new QLabel(
        tr("<table cellspacing='0' cellpadding='1'>"
           "<tr><td>%1</td><td><b>Removed</b> &minus; deleted from the input</td></tr>"
           "<tr><td>%2</td><td><b>Changed</b> ~N rewritten (N = line in the other box)</td></tr>"
           "<tr><td>%3</td><td><b>Moved</b> &rarr;N / &larr;N reordered, same instruction</td></tr>"
           "<tr><td>%4</td><td><b>Added</b> + new in the output</td></tr>"
           "</table>Hover a marker in the line-number column for details; click &rarr;N / ~N to jump.")
            .arg(swatch(DiffUtil::Change::Removed), swatch(DiffUtil::Change::Changed),
                 swatch(DiffUtil::Change::Moved), swatch(DiffUtil::Change::Added)));
    legend->setObjectName(QStringLiteral("hint"));
    legend->setWordWrap(true);

    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);
    layout->addWidget(group);
    layout->addWidget(buildProcessorBox());
    layout->addWidget(buildEvaluateBox());
    layout->addWidget(runBtn_);
    layout->addWidget(clearBtn);
    layout->addWidget(summary_);
    layout->addWidget(legend);
    layout->addStretch(1);

    // scrolls instead of squashing when the window is short
    auto* scroll = new QScrollArea;
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);

    setMinimumWidth(240);
}

// The pipeline the code is optimized for (with / without forwarding): scheduling uses its latencies.
QWidget* PassPanel::buildProcessorBox() {
    auto* box = new QGroupBox(tr("Target processor"));
    auto* v = new QVBoxLayout(box);
    v->setSpacing(4);
    cpu_ = new QComboBox;
    for (const auto& choice : AppSettings::processorChoices()) cpu_->addItem(choice.first, choice.second);
    cpu_->setToolTip(tr("The pipeline the optimized code will run on. Scheduling reorders instructions to "
                        "avoid its stalls."));
    cpu_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    cpu_->setMinimumContentsLength(14);
    cpuHint_ = new QLabel;
    cpuHint_->setObjectName(QStringLiteral("hint"));
    cpuHint_->setWordWrap(true);
    v->addWidget(cpu_);
    v->addWidget(cpuHint_);
    connect(cpu_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PassPanel::controlsChanged);
    return box;
}

// Compact "Equivalence check" box. The full set of options is in Settings.
QWidget* PassPanel::buildEvaluateBox() {
    auto* box = new QGroupBox(tr("Equivalence check"));
    auto* v = new QVBoxLayout(box);
    v->setSpacing(5);

    evalBtn_ = new QPushButton(tr("Evaluate"));
    evalBtn_->setToolTip(tr("Run the original and the optimized program on the Kites simulator and compare "
                            "output, data memory and the chosen registers. Runs only when pressed, on the "
                            "result of the last Optimize."));
    evalBtn_->setCursor(Qt::PointingHandCursor);
    evalBtn_->setMinimumHeight(30);
    evalBtn_->setEnabled(false);
    connect(evalBtn_, &QPushButton::clicked, this, &PassPanel::evaluateRequested);
    eachPass_ = new QCheckBox(tr("... after every pass"));
    eachPass_->setToolTip(tr("Check after every pass that changes the code (slower) and stop at the first "
                             "pass that breaks equivalence."));

    regs_ = new QComboBox;
    regs_->addItem(tr("Return regs (a0/x10, a1/x11)"));
    regs_->addItem(tr("All registers (x1-x31)"));
    regs_->addItem(tr("Custom..."));
    regs_->setToolTip(tr("Which registers must hold the same value at the end"));
    regsText_ = new QLabel;
    regsText_->setObjectName(QStringLiteral("hint"));
    regsText_->setWordWrap(true);

    vm_ = new QComboBox;
    for (const auto& choice : AppSettings::vmChoices()) vm_->addItem(choice.first, choice.second);
    vm_->setToolTip(tr("Which Kites processor runs both programs."));
    vm_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    vm_->setMinimumContentsLength(10);

    kitesInfo_ = new QLabel;
    kitesInfo_->setObjectName(QStringLiteral("hint"));
    kitesInfo_->setWordWrap(true);

    auto* more = new QPushButton(tr("Settings..."));
    more->setToolTip(tr("kites-cli path, the full register list, time-out (Ctrl+,)"));
    connect(more, &QPushButton::clicked, this, [this] { emit settingsRequested(false); });

    auto* details = new QWidget;
    auto* grid = new QGridLayout(details);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setVerticalSpacing(5);
    grid->addWidget(eachPass_, 0, 0, 1, 2);
    grid->addWidget(new QLabel(tr("Registers:")), 1, 0);
    grid->addWidget(regs_, 1, 1);
    grid->addWidget(regsText_, 2, 0, 1, 2);
    grid->addWidget(new QLabel(tr("VM:")), 3, 0);
    grid->addWidget(vm_, 3, 1);
    grid->setColumnStretch(1, 1);

    busyBar_ = new QProgressBar;
    busyBar_->setRange(0, 0);
    busyBar_->setMaximumHeight(6);
    busyBar_->setTextVisible(false);
    busyBar_->hide();
    checkLabel_ = new QLabel;
    checkLabel_->setWordWrap(true);
    spinTimer_ = new QTimer(this);
    spinTimer_->setInterval(120);
    connect(spinTimer_, &QTimer::timeout, this, &PassPanel::animate);

    v->addWidget(details);
    v->addWidget(kitesInfo_);
    v->addWidget(more, 0, Qt::AlignLeft);
    v->addWidget(evalBtn_);
    v->addWidget(busyBar_);
    v->addWidget(checkLabel_);

    connect(eachPass_, &QCheckBox::toggled, this, &PassPanel::controlsChanged);
    connect(vm_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PassPanel::controlsChanged);
    connect(regs_, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        controlsChanged();
        if (index == 2) emit settingsRequested(true);   // let them pick the list
    });
    return box;
}

void PassPanel::setSettings(const AppSettings& s) {
    updating_ = true;
    settings_ = s;
    eachPass_->setChecked(s.eachPass);
    regs_->setCurrentIndex(static_cast<int>(s.registers));
    const int vmIndex = vm_->findData(s.vm);
    vm_->setCurrentIndex(vmIndex < 0 ? vm_->findData(QStringLiteral("rvss")) : vmIndex);
    const int cpuIndex = cpu_->findData(s.processor);
    cpu_->setCurrentIndex(cpuIndex < 0 ? 0 : cpuIndex);
    cpu_->setToolTip(AppSettings::processorLabel(s.processor));
    cpuHint_->setText(AppSettings::processorHint(s.processor));
    regsText_->setText(tr("Compared: %1").arg(s.registersText()));

    const QString kites = s.resolvedKitesPath();
    if (kites.isEmpty())                      kitesInfo_->setText(tr("<span style='color:#d03c3c'>kites-cli not found</span> - set it in Settings"));
    else if (!QFileInfo(kites).isFile())           kitesInfo_->setText(tr("<span style='color:#d03c3c'>kites-cli path is wrong</span> - fix it in Settings"));
    else                                           kitesInfo_->setText(tr("Kites: %1").arg(QFileInfo(kites).fileName()));
    kitesInfo_->setToolTip(kites);
    updating_ = false;
}

void PassPanel::controlsChanged() {
    if (updating_) return;
    AppSettings s = settings_;
    s.eachPass         = eachPass_->isChecked();
    s.registers        = static_cast<AppSettings::Registers>(regs_->currentIndex());
    s.vm               = vm_->currentData().toString();
    s.processor        = cpu_->currentData().toString();
    setSettings(s);
    emit settingsEdited(s);
}

std::set<std::string> PassPanel::chosenPasses() const {
    std::set<std::string> result;
    for (size_t i = 0; i < boxes_.size(); ++i) {
        if (boxes_[i]->isChecked()) result.insert(keys_[i].toStdString());
    }
    return result;
}

void PassPanel::setSummary(const QString& richText) { summary_->setText(richText); }

void PassPanel::setEvaluateEnabled(bool on) {
    evalReady_ = on;
    evalBtn_->setEnabled(evalReady_ && !busy_);
}

void PassPanel::setChecking(bool busy) {
    busy_ = busy;
    evalBtn_->setEnabled(evalReady_ && !busy_);
    evalBtn_->setText(busy ? tr("Evaluating...") : tr("Evaluate"));
    runBtn_->setEnabled(!busy);
    runBtn_->setText(busy ? tr("Checking...") : tr("Optimize"));
    busyBar_->setVisible(busy);
    if (busy) { spinFrame_ = 0; animate(); spinTimer_->start(); }
    else      { spinTimer_->stop(); }
}

void PassPanel::setCheckResult(const QString& richText) { checkLabel_->setText(richText); }

// One frame of the "Checking equivalence" spinner.
void PassPanel::animate() {
    static const char* frames[] = {"|", "/", "-", "\\"};
    const QString dots = QString(".").repeated(spinFrame_ % 4);
    checkLabel_->setText(tr(settings_.eachPass ? "<b>%1</b> Checking every pass on Kites%2"
                                               : "<b>%1</b> Checking equivalence on Kites%2")
                             .arg(QString::fromLatin1(frames[spinFrame_ % 4]), dots));
    spinFrame_++;
}

void PassPanel::selectAll() {
    const std::vector<Optimizer::PassInfo>& passes = Optimizer::passes();
    for (size_t i = 0; i < passes.size(); ++i) boxes_[i]->setChecked(passes[i].inAll);
}

void PassPanel::selectNone() {
    for (QCheckBox* box : boxes_) box->setChecked(false);
}

// keep only one of sched, schedx
void PassPanel::passToggled(int index, bool checked) {
    if (!checked) return;
    const QString key = keys_[static_cast<size_t>(index)];
    QString other;
    if (key == QLatin1String("sched"))       other = QStringLiteral("schedx");
    else if (key == QLatin1String("schedx")) other = QStringLiteral("sched");
    if (other.isEmpty()) return;

    for (size_t i = 0; i < keys_.size(); ++i) {
        if (keys_[i] == other) boxes_[i]->setChecked(false);
    }
}
