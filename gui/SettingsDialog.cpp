#include "SettingsDialog.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {
const char* const kAbi[32] = {"zero","ra","sp","gp","tp","t0","t1","t2","s0","s1","a0","a1","a2","a3","a4","a5",
                              "a6","a7","s2","s3","s4","s5","s6","s7","s8","s9","s10","s11","t3","t4","t5","t6"};
}

SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Settings"));
    setModal(false);

    tabs_ = new QTabWidget;
    tabs_->addTab(buildProcessorPage(), tr("Processor"));
    tabs_->addTab(buildCheckPage(),     tr("Equivalence"));
    tabs_->addTab(buildRegistersPage(), tr("Registers"));
    tabs_->addTab(buildKitesPage(),     tr("Kites simulator"));

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close | QDialogButtonBox::RestoreDefaults);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, [this] {
        AppSettings defaults;
        setSettings(defaults);
        emitChanged();
    });

    auto* note = new QLabel(tr("Changes apply immediately. A run that is already going keeps the settings it "
                               "started with; the next Optimize uses the new ones."));
    note->setWordWrap(true);
    note->setObjectName(QStringLiteral("hint"));

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(tabs_);
    layout->addWidget(note);
    layout->addWidget(buttons);
    resize(560, 520);
}

QWidget* SettingsDialog::buildProcessorPage() {
    auto* page = new QWidget;
    auto* form = new QFormLayout(page);
    cpu_ = new QComboBox;
    for (const auto& choice : AppSettings::processorChoices()) cpu_->addItem(choice.first, choice.second);
    cpuHint_ = new QLabel;
    cpuHint_->setWordWrap(true);
    form->addRow(tr("Target processor:"), cpu_);
    form->addRow(cpuHint_);

    auto* table = new QLabel(tr(
        "<table cellpadding='3'>"
        "<tr><th align='left'>Processor</th><th align='left'>What the scheduler assumes</th></tr>"
        "<tr><td>5-stage pipeline with forwarding</td><td>ALU 1, load 2, mul 3, div 20 cycles (default)</td></tr>"
        "<tr><td>5-stage pipeline without forwarding</td><td>ALU/load 3, mul 5, div 22 cycles</td></tr>"
        "</table>"
        "<p>With forwarding a result can be used by the very next instruction (a load needs one stall). "
        "Without it every result has to go through the register file first, so a reader waits two cycles and "
        "the scheduler puts more independent instructions in between.</p>"));
    table->setWordWrap(true);
    table->setTextFormat(Qt::RichText);
    form->addRow(table);

    connect(cpu_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SettingsDialog::emitChanged);
    return page;
}

QWidget* SettingsDialog::buildCheckPage() {
    auto* page = new QWidget;
    auto* form = new QFormLayout(page);

    eachPass_ = new QCheckBox(tr("Evaluate after every pass (slower; finds the pass that breaks it)"));
    vm_ = new QComboBox;
    for (const auto& choice : AppSettings::vmChoices()) vm_->addItem(choice.first, choice.second);

    timeout_ = new QSpinBox;
    timeout_->setRange(1, 600);
    timeout_->setSuffix(tr(" s"));
    timeout_->setToolTip(tr("How long one Kites run may take before it counts as an infinite loop."));
    rows_ = new QSpinBox;
    rows_->setRange(1, 65536);
    rows_->setSuffix(tr(" x 8 bytes"));
    rows_->setToolTip(tr("How much of .data (from 0x10000000) is compared. 128 rows = 1 KB."));

    form->addRow(eachPass_);
    form->addRow(tr("Kites processor (VM):"), vm_);
    form->addRow(tr("Time-out per run:"), timeout_);
    form->addRow(tr("Data memory compared:"), rows_);

    auto* what = new QLabel(tr("<b>What has to match:</b> both programs finish without an error, print the same "
                               "output, leave the same data memory and the same values in the chosen registers "
                               "(<i>Registers</i> tab). Other registers are listed as notes only."));
    what->setWordWrap(true);
    form->addRow(what);

    connect(eachPass_, &QCheckBox::toggled, this, &SettingsDialog::emitChanged);
    connect(vm_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SettingsDialog::emitChanged);
    connect(timeout_, QOverload<int>::of(&QSpinBox::valueChanged), this, &SettingsDialog::emitChanged);
    connect(rows_,    QOverload<int>::of(&QSpinBox::valueChanged), this, &SettingsDialog::emitChanged);
    return page;
}

QWidget* SettingsDialog::buildRegistersPage() {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);

    regReturn_ = new QRadioButton(tr("Return registers only (a0/x10, a1/x11) - recommended"));
    regAll_    = new QRadioButton(tr("All registers (x1 - x31) - strict, dead registers must match too"));
    regCustom_ = new QRadioButton(tr("Only these registers:"));
    auto* group = new QButtonGroup(page);
    group->addButton(regReturn_);
    group->addButton(regAll_);
    group->addButton(regCustom_);
    v->addWidget(regReturn_);
    v->addWidget(regAll_);
    v->addWidget(regCustom_);

    regGrid_ = new QWidget;
    auto* grid = new QGridLayout(regGrid_);
    grid->setContentsMargins(20, 0, 0, 0);
    regBoxes_.assign(32, nullptr);
    for (int x = 1; x < 32; ++x) {
        // both names: alias and number, e.g. "a0 (x10)"
        auto* box = new QCheckBox(QStringLiteral("%1 (x%2)").arg(QString::fromLatin1(kAbi[x])).arg(x));
        box->setToolTip(QStringLiteral("x%1 = %2").arg(x).arg(QString::fromLatin1(kAbi[x])));
        regBoxes_[x] = box;
        const int slot = x - 1;
        grid->addWidget(box, slot / 4, slot % 4);
        connect(box, &QCheckBox::toggled, this, &SettingsDialog::emitChanged);
    }
    v->addWidget(regGrid_);

    // quick picks
    auto* quick = new QHBoxLayout;
    quick->setContentsMargins(20, 0, 0, 0);
    auto addQuick = [&](const QString& text, const char* list) {
        auto* b = new QPushButton(text);
        connect(b, &QPushButton::clicked, this, [this, list] {
            std::set<std::string> regs;
            EquivalenceChecker::parseRegisterList(list, &regs);
            regCustom_->setChecked(true);
            setCustom(regs);
            emitChanged();
        });
        quick->addWidget(b);
    };
    addQuick(tr("a0-a7 (x10-x17)"),  "a0,a1,a2,a3,a4,a5,a6,a7");
    addQuick(tr("s0-s11 (x8,x9,x18-x27)"), "s0,s1,s2,s3,s4,s5,s6,s7,s8,s9,s10,s11");
    addQuick(tr("t0-t6 (x5-x7,x28-x31)"),  "t0,t1,t2,t3,t4,t5,t6");
    addQuick(tr("sp (x2), ra (x1)"), "sp,ra");
    auto* none = new QPushButton(tr("Clear"));
    connect(none, &QPushButton::clicked, this, [this] {
        regCustom_->setChecked(true);
        setCustom({});
        emitChanged();
    });
    quick->addWidget(none);
    quick->addStretch(1);
    v->addLayout(quick);

    regSummary_ = new QLabel;
    regSummary_->setWordWrap(true);
    v->addWidget(regSummary_);
    v->addStretch(1);

    for (QRadioButton* r : {regReturn_, regAll_, regCustom_})
        connect(r, &QRadioButton::toggled, this, [this](bool on) { if (on) emitChanged(); });
    return page;
}

QWidget* SettingsDialog::buildKitesPage() {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);

    auto* intro = new QLabel(tr("The equivalence check (Evaluate button) runs both programs on the Kites RISC-V simulator "
                                "(<code>kites-cli</code>). Leave the path empty to find it automatically: "
                                "$ASMOPT_KITES, next to this program, ./kites-cli, ./dist/kites-cli, "
                                "then $PATH."));
    intro->setWordWrap(true);
    v->addWidget(intro);

    kites_ = new QLineEdit;
    kites_->setPlaceholderText(tr("Automatic"));
    kites_->setClearButtonEnabled(true);
    auto* browse = new QPushButton(tr("Browse..."));
    auto* row = new QHBoxLayout;
    row->addWidget(kites_, 1);
    row->addWidget(browse);
    v->addLayout(row);

    kitesStatus_ = new QLabel;
    kitesStatus_->setWordWrap(true);
    kitesStatus_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(kitesStatus_);
    v->addStretch(1);

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Select kites-cli"), kites_->text());
        if (!path.isEmpty()) kites_->setText(path);
    });
    connect(kites_, &QLineEdit::textChanged, this, &SettingsDialog::emitChanged);
    return page;
}

void SettingsDialog::setCustom(const std::set<std::string>& regs) {
    const bool was = updating_;
    updating_ = true;
    for (int x = 1; x < 32; ++x) regBoxes_[x]->setChecked(regs.count("x" + std::to_string(x)) > 0);
    updating_ = was;
}

void SettingsDialog::setSettings(const AppSettings& s) {
    updating_ = true;
    settings_ = s;
    eachPass_->setChecked(s.eachPass);
    const int vmIndex = vm_->findData(s.vm);
    vm_->setCurrentIndex(vmIndex < 0 ? vm_->findData(QStringLiteral("rvss")) : vmIndex);
    const int cpuIndex = cpu_->findData(s.processor);
    cpu_->setCurrentIndex(cpuIndex < 0 ? 0 : cpuIndex);
    cpuHint_->setText(AppSettings::processorHint(s.processor));
    timeout_->setValue(s.timeoutSeconds);
    rows_->setValue(s.dataRows);
    regReturn_->setChecked(s.registers == AppSettings::Registers::Return);
    regAll_->setChecked(s.registers == AppSettings::Registers::All);
    regCustom_->setChecked(s.registers == AppSettings::Registers::Custom);
    setCustom(s.customRegisters);
    if (kites_->text() != s.kitesPath) kites_->setText(s.kitesPath);
    regGrid_->setEnabled(s.registers == AppSettings::Registers::Custom);
    regSummary_->setText(tr("Compared: <b>%1</b>").arg(s.registersText()));
    updating_ = false;
    updateKitesStatus();
}

void SettingsDialog::showRegistersPage() { tabs_->setCurrentIndex(2); }

void SettingsDialog::updateKitesStatus() {
    const QString path = settings_.resolvedKitesPath();
    if (path.isEmpty())
        kitesStatus_->setText(tr("<span style='color:#d03c3c'>kites-cli not found.</span> "
                                 "Choose it with Browse, or put it next to asmopt-gui."));
    else if (!QFileInfo(path).isFile())
        kitesStatus_->setText(tr("<span style='color:#d03c3c'>No file at %1</span>").arg(path.toHtmlEscaped()));
    else
        kitesStatus_->setText(tr("<span style='color:#2e9a46'>&#10003; Using</span> %1").arg(path.toHtmlEscaped()));
}

void SettingsDialog::emitChanged() {
    if (updating_) return;
    AppSettings s = settings_;
    s.eachPass         = eachPass_->isChecked();
    s.vm               = vm_->currentData().toString();
    s.processor        = cpu_->currentData().toString();
    s.timeoutSeconds   = timeout_->value();
    s.dataRows         = rows_->value();
    s.kitesPath        = kites_->text().trimmed();
    s.registers = regAll_->isChecked()    ? AppSettings::Registers::All
                : regCustom_->isChecked() ? AppSettings::Registers::Custom
                                          : AppSettings::Registers::Return;
    s.customRegisters.clear();
    for (int x = 1; x < 32; ++x)
        if (regBoxes_[x]->isChecked()) s.customRegisters.insert("x" + std::to_string(x));
    setSettings(s);
    emit changed(s);
}
