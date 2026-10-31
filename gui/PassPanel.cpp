#include "PassPanel.h"

#include <QCheckBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include "Optimizer.h"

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
    auto* runBtn = new QPushButton(tr("Optimize  (Ctrl+R)"));
    runBtn->setMinimumHeight(36);
    connect(runBtn, &QPushButton::clicked, this, &PassPanel::optimizeRequested);

    summary_ = new QLabel;
    summary_->setWordWrap(true);

    auto* legend = new QLabel(tr("<span style='color:#d03c3c'>red</span> = removed or changed in the input<br>"
                                 "<span style='color:#2e9a46'>green</span> = new or changed in the output"));
    legend->setWordWrap(true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(group);
    layout->addWidget(runBtn);
    layout->addWidget(summary_);
    layout->addWidget(legend);
    layout->addStretch(1);

    setMinimumWidth(200);   // can be dragged wider; the splitter in MainWindow sets the start width
}

std::set<std::string> PassPanel::chosenPasses() const {
    std::set<std::string> result;
    for (size_t i = 0; i < boxes_.size(); ++i) {
        if (boxes_[i]->isChecked()) result.insert(keys_[i].toStdString());
    }
    return result;
}

void PassPanel::setSummary(const QString& richText) { summary_->setText(richText); }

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