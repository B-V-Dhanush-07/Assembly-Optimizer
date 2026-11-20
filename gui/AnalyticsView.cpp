#include "AnalyticsView.h"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

bool darkPalette(const QWidget* w) { return w->palette().color(QPalette::Window).lightness() < 128; }

// Colours from the validated reference palette (dataviz skill), light / dark steps.
QColor beforeColor(bool dark) { return dark ? QColor("#6b6a64") : QColor("#b3b1a9"); }   // neutral: "was"
QColor afterColor(bool dark)  { return dark ? QColor("#3987e5") : QColor("#2a78d6"); }   // series 1: "now"
QColor categorical(int slot, bool dark) {
    static const char* light[] = {"#2a78d6", "#eb6834", "#1baf7a", "#eda100", "#e87ba4", "#008300", "#6250d6"};
    static const char* darkc[] = {"#3987e5", "#d95926", "#199e70", "#c98500", "#d55181", "#0ca30c", "#9085e9"};
    return QColor(dark ? darkc[slot % 7] : light[slot % 7]);
}
const QColor kGood(46, 154, 70), kBad(208, 60, 60);

QString num(double v) { return QString::fromStdString(CycleEstimator::formatCount(v)); }
QString pct(double before, double after) {
    if (before <= 0 || std::llround(after - before) == 0) return QString();
    return QString::asprintf("%+.1f%%", 100.0 * (after - before) / before);
}

// bar with a 4px rounded data end, square at the baseline
void bar(QPainter& p, const QRectF& r, const QColor& c) {
    if (r.width() <= 0.5) return;
    QPainterPath path;
    const double rad = std::min(4.0, std::min(r.width(), r.height()) / 2);
    path.moveTo(r.left(), r.top());
    path.lineTo(r.right() - rad, r.top());
    path.quadTo(r.right(), r.top(), r.right(), r.top() + rad);
    path.lineTo(r.right(), r.bottom() - rad);
    path.quadTo(r.right(), r.bottom(), r.right() - rad, r.bottom());
    path.lineTo(r.left(), r.bottom());
    path.closeSubpath();
    p.fillPath(path, c);
}

}

// ------------------------------------------------------------------ chart widget

class AnalyticsView::Chart : public QWidget {
public:
    enum Mode { Paired, Single, Stacked };
    struct Row { QString label; double before = 0, after = 0; QString note; };

    Chart(const QString& title, const QString& subtitle, Mode mode, QWidget* parent = nullptr)
        : QWidget(parent), title_(title), subtitle_(subtitle), mode_(mode) {
        setMouseTracking(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setRows(const QVector<Row>& rows) { rows_ = rows; updateGeometry(); update(); }
    void setStack(const QStringList& names, const QVector<int>& before, const QVector<int>& after) {
        names_ = names; stackBefore_ = before; stackAfter_ = after; updateGeometry(); update();
    }

    QSize sizeHint() const override {
        const int line = fontMetrics().height();
        const int head = line * 2 + 14 + (mode_ == Single ? 0 : line + 8);
        const int rows = mode_ == Stacked ? 2 : static_cast<int>(rows_.size());
        const int rowH = mode_ == Paired ? 34 : (mode_ == Stacked ? 34 : 24);
        return QSize(420, head + std::max(1, rows) * rowH + 8);
    }

protected:
    bool event(QEvent* e) override {
        if (e->type() == QEvent::ToolTip) {
            auto* help = static_cast<QHelpEvent*>(e);
            for (const auto& hit : hits_)
                if (hit.first.adjusted(-2, -4, 2, 4).contains(help->pos())) {
                    QToolTip::showText(help->globalPos(), hit.second, this);
                    return true;
                }
            QToolTip::hideText();
            return true;
        }
        return QWidget::event(e);
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        hits_.clear();
        const bool dark = darkPalette(this);
        const QColor text = palette().color(QPalette::WindowText);
        const QColor muted = palette().color(QPalette::PlaceholderText);
        const QFontMetrics fm = fontMetrics();
        const int line = fm.height();
        int y = 2;

        QFont bold = font();
        bold.setBold(true);
        p.setFont(bold);
        p.setPen(text);
        p.drawText(QRect(0, y, width(), line), Qt::AlignLeft, title_);
        p.setFont(font());
        y += line;
        p.setPen(muted);
        p.drawText(QRect(0, y, width(), line), Qt::AlignLeft, subtitle_);
        y += line + 8;

        // legend (always for 2+ series)
        auto legend = [&](int x, const QColor& c, const QString& name) {
            p.fillRect(QRectF(x, y + line / 2 - 5, 10, 10), c);
            p.setPen(text);
            p.drawText(QRect(x + 14, y, fm.horizontalAdvance(name) + 4, line), Qt::AlignLeft, name);
            return x + 14 + fm.horizontalAdvance(name) + 16;
        };
        if (mode_ == Paired) {
            int x = legend(0, beforeColor(dark), tr("Before"));
            legend(x, afterColor(dark), tr("After"));
            y += line + 8;
        } else if (mode_ == Stacked) {
            int x = 0;
            for (int k = 0; k < names_.size(); ++k)
                if (stackBefore_.value(k) || stackAfter_.value(k)) x = legend(x, categorical(k, dark), names_[k]);
            y += line + 8;
        }

        const int labelW = std::min(170, width() / 3);
        const int valueW = fm.horizontalAdvance(QStringLiteral("00,000,000  (-100.0%)"));
        const double plotW = std::max(40, width() - labelW - valueW - 8);

        if (mode_ == Stacked) {
            const QVector<int>* data[2] = {&stackBefore_, &stackAfter_};
            const QString rowName[2] = {tr("Before"), tr("After")};
            int total[2] = {0, 0};
            for (int r = 0; r < 2; ++r) for (int v : *data[r]) total[r] += v;
            const int maxTotal = std::max(1, std::max(total[0], total[1]));
            for (int r = 0; r < 2; ++r) {
                p.setPen(text);
                p.drawText(QRect(0, y, labelW - 8, 22), Qt::AlignLeft | Qt::AlignVCenter, rowName[r]);
                double x = labelW;
                for (int k = 0; k < data[r]->size(); ++k) {
                    const int v = data[r]->at(k);
                    if (!v) continue;
                    const double w = plotW * v / maxTotal;
                    const QRectF seg(x, y + 2, std::max(1.0, w - 2), 18);   // 2px surface gap between segments
                    p.fillRect(seg, categorical(k, dark));
                    if (fm.horizontalAdvance(QString::number(v)) + 6 < seg.width()) {
                        p.setPen(Qt::white);
                        p.drawText(seg, Qt::AlignCenter, QString::number(v));
                    }
                    hits_.append({seg, QStringLiteral("<b>%1</b> (%2)<br>%3 of %4 instructions (%5%)")
                                           .arg(names_[k], rowName[r]).arg(v).arg(total[r])
                                           .arg(100.0 * v / std::max(1, total[r]), 0, 'f', 1)});
                    x += w;
                }
                p.setPen(muted);
                p.drawText(QRect(int(x) + 6, y, valueW, 22), Qt::AlignLeft | Qt::AlignVCenter, num(total[r]));
                y += 34;
            }
            return;
        }

        if (rows_.isEmpty()) {
            p.setPen(muted);
            p.drawText(QRect(0, y, width(), 22), Qt::AlignLeft | Qt::AlignVCenter, tr("Nothing to show."));
            return;
        }

        const double singleMax = [&] {
            double m = 0;
            for (const Row& r : rows_) m = std::max(m, r.after);
            return std::max(1.0, m);
        }();
        for (const Row& r : rows_) {
            p.setPen(text);
            if (mode_ == Single) {
                p.drawText(QRect(0, y, labelW - 8, 20), Qt::AlignLeft | Qt::AlignVCenter,
                           fm.elidedText(r.label, Qt::ElideRight, labelW - 8));
                const QRectF b(labelW, y + 4, plotW * r.after / singleMax, 12);
                bar(p, b, afterColor(dark));
                p.setPen(r.after > 0 ? text : muted);
                p.drawText(QRect(int(b.right()) + 6, y, valueW, 20), Qt::AlignLeft | Qt::AlignVCenter, num(r.after));
                hits_.append({QRectF(0, y, labelW + b.width() + 40, 20),
                              QStringLiteral("<b>%1</b>: %2 change(s)%3").arg(r.label, num(r.after),
                                  r.note.isEmpty() ? QString() : QStringLiteral("<br>") + r.note)});
                y += 24;
                continue;
            }
            // paired: each metric on its own scale (they have different units)
            p.drawText(QRect(0, y, labelW - 8, 30), Qt::AlignLeft | Qt::AlignVCenter,
                       fm.elidedText(r.label, Qt::ElideRight, labelW - 8));
            const double m = std::max(1e-9, std::max(r.before, r.after));
            const QRectF b1(labelW, y + 3, plotW * r.before / m, 10);
            const QRectF b2(labelW, y + 15, plotW * r.after / m, 10);   // 2px gap between the pair
            bar(p, b1, beforeColor(dark));
            bar(p, b2, afterColor(dark));
            p.setPen(muted);
            p.drawText(QRect(int(b1.right()) + 6, y, valueW, 14), Qt::AlignLeft | Qt::AlignVCenter,
                       r.note.isEmpty() ? num(r.before) : r.note.section(QLatin1Char('|'), 0, 0));
            const QString change = pct(r.before, r.after);
            p.setPen(text);
            const QString afterText = (r.note.isEmpty() ? num(r.after) : r.note.section(QLatin1Char('|'), 1, 1)) +
                                      (change.isEmpty() ? QString() : QStringLiteral("  (") + change + QLatin1Char(')'));
            p.drawText(QRect(int(b2.right()) + 6, y + 12, valueW + 40, 14), Qt::AlignLeft | Qt::AlignVCenter, afterText);
            hits_.append({QRectF(labelW, y, plotW, 28),
                          QStringLiteral("<b>%1</b><br>before: %2<br>after: %3%4")
                              .arg(r.label,
                                   r.note.isEmpty() ? num(r.before) : r.note.section(QLatin1Char('|'), 0, 0),
                                   r.note.isEmpty() ? num(r.after) : r.note.section(QLatin1Char('|'), 1, 1),
                                   change.isEmpty() ? QStringLiteral("<br>no change") : QStringLiteral("<br>change: ") + change)});
            y += 34;
        }
    }

private:
    QString title_, subtitle_;
    Mode mode_;
    QVector<Row> rows_;
    QStringList names_;
    QVector<int> stackBefore_, stackAfter_;
    QVector<QPair<QRectF, QString>> hits_;
};

// ------------------------------------------------------------------ strip

AnalyticsStrip::AnalyticsStrip(QWidget* parent) : QWidget(parent) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 4);
    row->setSpacing(6);
    empty_ = new QLabel(tr("<b>Improvement</b> - press Optimize to see how much the code improved: instructions, "
                           "estimated cycles and run time, stalls, changed lines and which passes did the work."));
    empty_->setObjectName(QStringLiteral("hint"));
    empty_->setWordWrap(true);
    row->addWidget(empty_, 1);
    for (const QString& title : {tr("Instructions"), tr("Est. cycles"), tr("Stall cycles"), tr("Run time"),
                                 tr("Lines changed"), tr("Passes")}) {
        tiles_.append(makeTile(title));
        row->addWidget(tiles_.back().box, 1);
    }
    clear();
}

AnalyticsStrip::Tile AnalyticsStrip::makeTile(const QString& title) {
    auto* box = new QFrame;
    box->setObjectName(QStringLiteral("statTile"));
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(10, 5, 10, 5);
    v->setSpacing(0);
    auto* head = new QLabel(title);
    head->setObjectName(QStringLiteral("hint"));
    auto* value = new QLabel;
    value->setObjectName(QStringLiteral("statValue"));
    auto* delta = new QLabel;
    auto* caption = new QLabel;
    caption->setObjectName(QStringLiteral("hint"));
    auto* top = new QHBoxLayout;
    top->setSpacing(6);
    top->addWidget(value);
    top->addWidget(delta, 1, Qt::AlignBottom | Qt::AlignLeft);
    v->addWidget(head);
    v->addLayout(top);
    v->addWidget(caption);
    return {head, value, caption, delta, box};
}

void AnalyticsStrip::setTile(Tile& t, const QString& value, const QString& caption, const QString& delta, int good,
                             const QString& tip) {
    t.value->setText(value);
    t.caption->setText(caption);
    // never colour alone: an arrow and the words go with the colour
    const QString arrow = good > 0 ? QStringLiteral("&#9660; ") : good < 0 ? QStringLiteral("&#9650; ") : QString();
    const QColor c = good > 0 ? kGood : good < 0 ? kBad : palette().color(QPalette::PlaceholderText);
    t.delta->setText(delta.isEmpty() ? QString()
                                     : QStringLiteral("<span style='color:%1'><b>%2%3</b></span>").arg(c.name(), arrow, delta));
    t.box->setToolTip(tip);
}

void AnalyticsStrip::clear() {
    empty_->show();
    for (Tile& t : tiles_) t.box->hide();
}

void AnalyticsStrip::setSnapshot(const AnalyticsUi::Snapshot& s) {
    if (!s.valid) { clear(); return; }
    empty_->hide();
    for (Tile& t : tiles_) t.box->show();

    auto change = [](double b, double a) { return pct(b, a); };
    auto sign = [](double b, double a) { return a < b - 0.5 ? 1 : a > b + 0.5 ? -1 : 0; };

    setTile(tiles_[0], num(s.instrAfter), tr("was %1").arg(num(s.instrBefore)), change(s.instrBefore, s.instrAfter),
            sign(s.instrBefore, s.instrAfter), tr("Instructions in the file before and after optimizing"));

    if (s.haveCycles && s.before.ok && s.after.ok) {
        const double speed = CycleEstimator::speedup(s.before, s.after);
        const QString speedText = speed >= 1.0 ? tr("%1x faster").arg(speed, 0, 'f', 2) : tr("%1x slower").arg(1.0 / speed, 0, 'f', 2);
        setTile(tiles_[1], num(s.after.cycles), tr("was %1").arg(num(s.before.cycles)), speedText,
                sign(s.before.cycles, s.after.cycles),
                tr("Estimated cycles on %1 (see the Cycles & time tab for how)").arg(s.processor));
        setTile(tiles_[2], num(s.after.stallCycles), tr("was %1").arg(num(s.before.stallCycles)),
                change(s.before.stallCycles, s.after.stallCycles), sign(s.before.stallCycles, s.after.stallCycles),
                tr("Cycles lost waiting for operands"));
        setTile(tiles_[3], QString::fromStdString(CycleEstimator::formatTime(s.after.microseconds)),
                tr("was %1 @ %2 MHz").arg(QString::fromStdString(CycleEstimator::formatTime(s.before.microseconds)))
                    .arg(s.after.clockMHz),
                change(s.before.microseconds, s.after.microseconds), sign(s.before.cycles, s.after.cycles),
                tr("Estimated run time = cycles / clock (clock set in the Cycles & time tab)"));
    } else {
        for (int i = 1; i <= 3; ++i) setTile(tiles_[i], QStringLiteral("-"), tr("no estimate"), QString(), 0, QString());
    }

    const int changed = s.diff.removed + s.diff.changed + s.diff.moved + s.diff.added;
    setTile(tiles_[4], s.diff.skipped ? QStringLiteral("?") : QString::number(changed),
            s.diff.skipped ? tr("too large to compare") : (changed ? DiffUtil::summary(s.diff) : tr("no change")),
            QString(), 0, tr("Removed / changed / moved / added lines, as coloured in the code boxes"));

    int active = 0;
    for (const auto& p : s.passes) if (p.changes > 0) ++active;
    setTile(tiles_[5], tr("%1 of %2").arg(active).arg(s.passesRun),
            s.rounds == 1 ? tr("changed code, 1 round") : tr("changed code, %1 rounds").arg(s.rounds),
            QString(), 0, tr("Ticked passes that changed something, and how many rounds the pass sequence ran"));
}

// ------------------------------------------------------------------ tab

AnalyticsView::AnalyticsView(QWidget* parent) : QWidget(parent) {
    metrics_ = new Chart(tr("Before vs after"), tr("Each row on its own scale; hover a bar for the numbers"), Chart::Paired);
    passes_  = new Chart(tr("Changes per pass"), tr("How many changes each pass reported in the pass log (all rounds)"),
                         Chart::Single);
    mix_     = new Chart(tr("Instruction mix"), tr("What kind of instructions the program is made of"), Chart::Stacked);

    charts_ = new QWidget;
    auto* grid = new QGridLayout(charts_);
    grid->setContentsMargins(8, 8, 8, 8);
    grid->setHorizontalSpacing(24);
    grid->setVerticalSpacing(16);
    grid->addWidget(metrics_, 0, 0, 2, 1, Qt::AlignTop);
    grid->addWidget(passes_, 0, 1, Qt::AlignTop);
    grid->addWidget(mix_, 1, 1, Qt::AlignTop);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    grid->setRowStretch(2, 1);

    empty_ = new QLabel(tr("Press Optimize: this tab then shows how much the code improved."));
    empty_->setObjectName(QStringLiteral("hint"));
    empty_->setAlignment(Qt::AlignCenter);

    auto* scroll = new QScrollArea;
    scroll->setWidget(charts_);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(empty_);
    layout->addWidget(scroll, 1);
    scroll_ = scroll;
    clear();
}

void AnalyticsView::clear() {
    empty_->show();
    scroll_->hide();
}

void AnalyticsView::setSnapshot(const AnalyticsUi::Snapshot& s) {
    if (!s.valid) { clear(); return; }
    empty_->hide();
    scroll_->show();

    QVector<Chart::Row> rows;
    rows.append({tr("Instructions in file"), double(s.instrBefore), double(s.instrAfter), QString()});
    if (s.haveCycles && s.before.ok && s.after.ok) {
        const CycleEstimator::Estimate& b = s.before;
        const CycleEstimator::Estimate& a = s.after;
        rows.append({tr("Executed instructions"), b.executed, a.executed, QString()});
        {
            rows.append({tr("Stall cycles"), b.stallCycles, a.stallCycles, QString()});
            rows.append({tr("Branch penalty"), b.branchPenalty, a.branchPenalty, QString()});
        }
        rows.append({tr("Total cycles"), b.cycles, a.cycles, QString()});
        rows.append({tr("CPI"), b.cpi, a.cpi,
                     QString::number(b.cpi, 'f', 2) + QLatin1Char('|') + QString::number(a.cpi, 'f', 2)});
        rows.append({tr("Run time"), b.microseconds, a.microseconds,
                     QString::fromStdString(CycleEstimator::formatTime(b.microseconds)) + QLatin1Char('|') +
                         QString::fromStdString(CycleEstimator::formatTime(a.microseconds))});
    }
    metrics_->setRows(rows);

    QVector<Chart::Row> passRows;
    for (const auto& p : s.passes) passRows.append({p.title, 0, double(p.changes), QString()});
    passes_->setRows(passRows);

    QStringList names;
    for (int k = 0; k < Analytics::KindCount; ++k) names << Analytics::kindName(k);
    mix_->setStack(names, s.mixBefore, s.mixAfter);
}
