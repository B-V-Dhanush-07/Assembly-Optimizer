
#include "CodeEditor.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QTextBlock>
#include <QToolTip>

namespace {
// The gutter is a tiny widget that asks the editor to paint it.
class LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(CodeEditor* editor) : QWidget(editor), editor_(editor) {
        setMouseTracking(true);
    }
    QSize sizeHint() const override { return QSize(editor_->lineNumberAreaWidth(), 0); }

protected:
    void paintEvent(QPaintEvent* event) override { editor_->lineNumberAreaPaintEvent(event); }
    bool event(QEvent* event) override {
        if (editor_->lineNumberAreaEvent(event)) return true;
        return QWidget::event(event);
    }

private:
    CodeEditor* editor_;
};

constexpr int kStrip = 4;   // width of the coloured change strip at the right of the gutter

int mouseY(const QMouseEvent* e) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return qRound(e->position().y());
#else
    return e->pos().y();
#endif
}
}

CodeEditor::CodeEditor(QWidget* parent) : QPlainTextEdit(parent) {
    lineNumberArea_ = new LineNumberArea(this);
    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest,     this, &CodeEditor::updateLineNumberArea);
    updateLineNumberAreaWidth();
}

void CodeEditor::showLineNumbers(bool on) {
    numbers_ = on;
    lineNumberArea_->setVisible(on);
    updateLineNumberAreaWidth();
}

// room for the widest tag ("->123"), only while there are marks
int CodeEditor::tagWidth() const {
    if (marks_.isEmpty()) return 0;
    int widest = 0;
    for (const Mark& m : marks_) widest = qMax(widest, fontMetrics().horizontalAdvance(m.tag));
    return widest + 8;
}

int CodeEditor::lineNumberAreaWidth() const {
    if (!numbers_) return 0;
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) { max /= 10; ++digits; }
    // at least 3 digits wide so the gutter does not jump around for short files
    return 12 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * qMax(3, digits) + tagWidth() +
           (marks_.isEmpty() ? 0 : kStrip);
}

void CodeEditor::setMarks(const QHash<int, Mark>& marks) {
    marks_ = marks;
    updateLineNumberAreaWidth();
    lineNumberArea_->update();
}

void CodeEditor::clearMarks() {
    if (marks_.isEmpty()) return;
    marks_.clear();
    updateLineNumberAreaWidth();
    lineNumberArea_->update();
}

void CodeEditor::updateLineNumberAreaWidth() {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
    const QRect cr = contentsRect();
    lineNumberArea_->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::updateLineNumberArea(const QRect& rect, int dy) {
    if (dy) lineNumberArea_->scroll(0, dy);
    else    lineNumberArea_->update(0, rect.y(), lineNumberArea_->width(), rect.height());
    if (rect.contains(viewport()->rect())) updateLineNumberAreaWidth();
}

void CodeEditor::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    lineNumberArea_->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

int CodeEditor::lineAt(int y) const {
    QTextBlock block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    while (block.isValid()) {
        const int bottom = top + qRound(blockBoundingRect(block).height());
        if (y >= top && y < bottom) return block.blockNumber();
        if (top > y) break;
        block = block.next();
        top = bottom;
    }
    return -1;
}

bool CodeEditor::lineNumberAreaEvent(QEvent* event) {
    if (marks_.isEmpty()) return false;
    if (event->type() == QEvent::ToolTip) {
        auto* help = static_cast<QHelpEvent*>(event);
        const auto it = marks_.constFind(lineAt(help->pos().y()));
        if (it != marks_.constEnd() && !it->toolTip.isEmpty()) QToolTip::showText(help->globalPos(), it->toolTip, lineNumberArea_);
        else QToolTip::hideText();
        return true;
    }
    if (event->type() == QEvent::MouseMove) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        const auto it = marks_.constFind(lineAt(mouseY(mouse)));
        lineNumberArea_->setCursor(it != marks_.constEnd() && it->partner >= 0 ? Qt::PointingHandCursor
                                                                                : Qt::ArrowCursor);
        return false;
    }
    if (event->type() == QEvent::MouseButtonPress) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        const int line = lineAt(mouseY(mouse));
        const auto it = marks_.constFind(line);
        if (it != marks_.constEnd() && it->partner >= 0) {
            emit markClicked(line, it->partner);
            return true;
        }
    }
    return false;
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent* event) {
    QPainter painter(lineNumberArea_);
    painter.fillRect(event->rect(), palette().color(QPalette::Button));
    const QColor numberColor = palette().color(QPalette::PlaceholderText);
    painter.setPen(numberColor);

    const int width = lineNumberArea_->width();
    const int tags  = tagWidth();
    const int strip = marks_.isEmpty() ? 0 : kStrip;

    QTextBlock block = firstVisibleBlock();
    int number = block.blockNumber();
    int top    = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const auto mark = marks_.constFind(number);
            if (mark != marks_.constEnd()) {
                painter.fillRect(width - strip, top, strip, bottom - top, mark->color);
                if (!mark->tag.isEmpty()) {
                    painter.setPen(mark->color);
                    painter.drawText(2, top, tags - 4, fontMetrics().height(), Qt::AlignLeft, mark->tag);
                    painter.setPen(numberColor);
                }
            }
            painter.drawText(tags, top, width - tags - strip - 6, fontMetrics().height(),
                             Qt::AlignRight, QString::number(number + 1));
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++number;
    }
}
