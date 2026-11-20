#include "ReferenceCardDialog.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>

ReferenceCardDialog::ReferenceCardDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("RISC-V Reference Card"));
    setModal(false);

    int i=5;
    QPixmap p(QStringLiteral(":/resources/riscv_card-%1.png").arg(i));
    if (!p.isNull()) pages_.push_back(p);
    for (i = 1; i <= 4; ++i) {
        QPixmap p(QStringLiteral(":/resources/riscv_card-%1.png").arg(i));
        if (!p.isNull()) pages_.push_back(p);
    }

    auto* prev   = new QPushButton(tr("< Prev"));
    auto* next   = new QPushButton(tr("Next >"));
    auto* zoomIn = new QPushButton(tr("Zoom +"));
    auto* zoomOut = new QPushButton(tr("Zoom -"));
    auto* fit    = new QPushButton(tr("Fit width"));
    pageLabel_ = new QLabel;
    zoomLabel_ = new QLabel;

    auto* bar = new QHBoxLayout;
    bar->addWidget(prev);
    bar->addWidget(pageLabel_);
    bar->addWidget(next);
    bar->addStretch(1);
    bar->addWidget(zoomOut);
    bar->addWidget(zoomLabel_);
    bar->addWidget(zoomIn);
    bar->addWidget(fit);

    image_ = new QLabel;
    image_->setAlignment(Qt::AlignCenter);
    scroll_ = new QScrollArea;
    scroll_->setWidget(image_);
    scroll_->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    scroll_->viewport()->installEventFilter(this);   // Ctrl+wheel = zoom

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(bar);
    layout->addWidget(scroll_, 1);

    connect(prev,    &QPushButton::clicked, this, [this] { showPage(page_ - 1); });
    connect(next,    &QPushButton::clicked, this, [this] { showPage(page_ + 1); });
    connect(zoomIn,  &QPushButton::clicked, this, [this] { setZoom(zoom_ * 1.25); });
    connect(zoomOut, &QPushButton::clicked, this, [this] { setZoom(zoom_ / 1.25); });
    connect(fit,     &QPushButton::clicked, this, [this] { fitWidth(); });

    resize(900, 800);
    if (pages_.isEmpty()) {
        image_->setText(tr("The reference card images are missing from this build."));
        return;
    }
    // first view: about 70% of the stored resolution (the PNGs are rendered larger so zoom stays sharp)
    zoom_ = 0.7;
    refresh();
}

void ReferenceCardDialog::showPage(int index) {
    if (pages_.isEmpty()) return;
    page_ = std::clamp(index, 0, static_cast<int>(pages_.size()) - 1);
    refresh();
    scroll_->verticalScrollBar()->setValue(0);
}

void ReferenceCardDialog::setZoom(double zoom) {
    zoom_ = std::clamp(zoom, 0.2, 4.0);
    refresh();
}

void ReferenceCardDialog::fitWidth() {
    if (pages_.isEmpty()) return;
    const int avail = scroll_->viewport()->width() - 4;
    setZoom(static_cast<double>(avail) / pages_[page_].width());
}

void ReferenceCardDialog::refresh() {
    if (pages_.isEmpty()) return;
    const QPixmap& src = pages_[page_];
    const QSize size(static_cast<int>(src.width() * zoom_), static_cast<int>(src.height() * zoom_));
    image_->setPixmap(src.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    image_->resize(size);
    pageLabel_->setText(tr("Page %1 / %2").arg(page_ + 1).arg(pages_.size()));
    zoomLabel_->setText(QStringLiteral("%1%").arg(static_cast<int>(zoom_ * 100 + 0.5)));
}

bool ReferenceCardDialog::eventFilter(QObject* watched, QEvent* event) {
    if (watched == scroll_->viewport() && event->type() == QEvent::Wheel) {
        auto* wheel = static_cast<QWheelEvent*>(event);
        if (wheel->modifiers() & Qt::ControlModifier) {
            setZoom(wheel->angleDelta().y() > 0 ? zoom_ * 1.1 : zoom_ / 1.1);
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}
