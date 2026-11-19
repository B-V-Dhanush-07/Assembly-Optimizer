#include "PassPanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include "Optimizer.h"
#include "../src/EquivalenceChecker.h"

PassPanel::PassPanel(QWidget* parent) : QWidget(parent) {
    auto* group = new QGroupBox(tr("Passes"));
    auto* groupLayout = new QVBoxLayout(group);

    const std::vector<Optimizer::PassInfo>& passes = Optimizer::passes();
    for (size_t i = 0; i < passes.size(); ++i) {
        const Optimizer::PassInfo& p = passes[i];
        auto* box = new QCheckBox(QStringLiteral("%1  (%2)").arg(QString::fromUtf8(p.title), QString::fromUtf8(p.key)));
        box->setToolTip(QString::fromUtf8(p.description));
        box->setChecked(p.inAll);
        groupLayout->addWidget(box);
        

        boxes_.push_back(box);
        keys_.push_back(QString::fromUtf8(p.key));

        const int index = static_cast<int>(i);
        connect(box, &QCheckBox::toggled, this, [this, index](bool on) { passToggled(index, on); });
    }

    //SELECT ALL,NONE BTNS
    auto* allBtn  = new QPushButton(tr("Select all"));
    auto* noneBtn = new QPushButton(tr("Select none"));
    connect(allBtn,  &QPushButton::clicked, this, &PassPanel::selectAll);
    connect(noneBtn, &QPushButton::clicked, this, &PassPanel::selectNone);
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(allBtn);
    buttons->addWidget(noneBtn);
    groupLayout->addLayout(buttons);

    //optimize button,summary,legned
    runBtn_ = new QPushButton(tr("Optimize  (Ctrl+R)"));
    runBtn_->setMinimumHeight(36);
    connect(runBtn_, &QPushButton::clicked, this, &PassPanel::optimizeRequested);

    summary_ = new QLabel;
    summary_->setWordWrap(true);

    auto* legend = new QLabel(tr("<span style='color:#d03c3c'>red</span> = removed or changed in the input<br>"
                                 "<span style='color:#2e9a46'>green</span> = new or changed in the output"));
    legend->setWordWrap(true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(group);
    layout->addWidget(buildEvaluateBox());
    layout->addWidget(runBtn_);
    layout->addWidget(summary_);
    layout->addWidget(legend);
    layout->addStretch(1);

    setMinimumWidth(200);   // can be dragged wider; the splitter in MainWindow sets the start width
}


// "Evaluate" box: equivalence check with Kites + cycle count, and the busy animation.
QWidget* PassPanel::buildEvaluateBox() {
    auto* box = new QGroupBox(tr("Evaluate"));
    auto* v = new QVBoxLayout(box);

    evaluate_ = new QCheckBox(tr("Check equivalence with Kites"));
    evaluate_->setToolTip(tr("After optimizing, run the original and the optimized program on the Kites "
                             "simulator (kites-cli) and compare output, data memory and a0/a1."));

    eachPass_ = new QCheckBox(tr("... after every pass"));
    eachPass_->setToolTip(tr("Check the code on Kites after every pass that changes it (slower), and stop at "
                             "the first pass that breaks equivalence, so you can see which pass is wrong."));

    kitesPath_ = new QLineEdit(QString::fromStdString(
        EquivalenceChecker::findKites(QCoreApplication::applicationDirPath().toStdString())));
    kitesPath_->setPlaceholderText(tr("external/kites-cli"));
    kitesPath_->setText("external/kites-cli");
    auto* browse = new QPushButton(tr("..."));
    browse->setFixedWidth(32);
    connect(browse, &QPushButton::clicked, this, &PassPanel::browseKites);
    auto* pathRow = new QHBoxLayout;
    pathRow->addWidget(kitesPath_);
    pathRow->addWidget(browse);

    vm_ = new QComboBox;
    vm_->addItems({"rvss", "rv5-nh-nf", "rv5-h-nf", "rv5-nh-f", "rv5-h-f"});
    vm_->setToolTip(tr("Kites processor: single cycle (rvss) or 5-stage with/without hazard unit and forwarding.\n"
                       "On rv5-* Kites does not run print syscalls, so only data memory and a0/a1 are compared;\n"
                       "on rv5-nh-* the checker adds 2 NOPs after every instruction (no hazard detection)."));

    // Busy indicator: an endless progress bar plus a spinner in the text.
    busyBar_ = new QProgressBar;
    busyBar_->setRange(0, 0);
    busyBar_->setMaximumHeight(10);
    busyBar_->setTextVisible(false);
    busyBar_->hide();
    checkLabel_ = new QLabel;
    checkLabel_->setWordWrap(true);
    spinTimer_ = new QTimer(this);
    spinTimer_->setInterval(120);
    connect(spinTimer_, &QTimer::timeout, this, &PassPanel::animate);

    auto enableKites = [this, browse](bool on) {
        kitesPath_->setEnabled(on); browse->setEnabled(on);
        vm_->setEnabled(on); eachPass_->setEnabled(on);
    };
    connect(evaluate_, &QCheckBox::toggled, this, enableKites);
    enableKites(false);

    v->addWidget(evaluate_);
    v->addWidget(eachPass_);
    v->addWidget(new QLabel(tr("kites-cli:")));
    v->addLayout(pathRow);
    auto* vmRow = new QHBoxLayout;
    vmRow->addWidget(new QLabel(tr("VM:")));
    vmRow->addWidget(vm_, 1);
    v->addLayout(vmRow);
    v->addWidget(busyBar_);
    v->addWidget(checkLabel_);
    return box;
}

std::set<std::string> PassPanel::chosenPasses() const {
    std::set<std::string> result;
    for (size_t i = 0; i < boxes_.size(); ++i) {
        if (boxes_[i]->isChecked()) result.insert(keys_[i].toStdString());
    }
    return result;
}

void PassPanel::setSummary(const QString& richText) { summary_->setText(richText); }

bool    PassPanel::evaluateChecked() const { return evaluate_->isChecked(); }
bool    PassPanel::eachPassChecked() const { return eachPass_->isChecked(); }
QString PassPanel::kitesPath() const       { return kitesPath_->text().trimmed(); }
QString PassPanel::kitesVm() const         { return vm_->currentText(); }

void PassPanel::browseKites() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select Kites CLI executable"), kitesPath_->text().trimmed(),
        tr("Executable files (*)"));
    if (!path.isEmpty()) kitesPath_->setText(path);
}

void PassPanel::setChecking(bool busy) {
    runBtn_->setEnabled(!busy);
    busyBar_->setVisible(busy);
    if (busy) { spinFrame_ = 0; animate(); spinTimer_->start(); }
    else      { spinTimer_->stop(); }
}

void PassPanel::setCheckResult(const QString& richText) { checkLabel_->setText(richText); }

// One frame of the "Checking equivalence" spinner.
void PassPanel::animate() {
    static const char* frames[] = {"|", "/", "-", "\\"};
    const QString dots = QString(".").repeated(spinFrame_ % 4);
    checkLabel_->setText(tr(eachPass_->isChecked() ? "<b>%1</b> Checking every pass on Kites%2"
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

//kepp only one of shed,shedx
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