#ifndef GUI_CODEEDITOR_H
#define GUI_CODEEDITOR_H

// A QPlainTextEdit with a line-number gutter on the left (the classic Qt "Code Editor" pattern).
// Line numbers start at 1 and follow scrolling, so they always match the lines of the text.
//
// The gutter can also show a change marker per line (see setMarks): a coloured strip, a
// short tag such as "->12" (moved to line 12 of the other box) and a tool tip. Clicking a
// marker emits markClicked() so the window can jump to the matching line in the other box.

#include <QColor>
#include <QHash>
#include <QPlainTextEdit>
#include <QString>

class CodeEditor : public QPlainTextEdit {
    Q_OBJECT

public:
    struct Mark {
        QColor  color;
        QString tag;            // short text drawn in the gutter ("", "-", "~12", "->12", "+")
        QString toolTip;        // rich text shown when hovering the gutter
        int     partner = -1;   // 0-based line in the other box, -1 = none
    };

    explicit CodeEditor(QWidget* parent = nullptr);

    void showLineNumbers(bool on);
    int  lineNumberAreaWidth() const;
    void lineNumberAreaPaintEvent(QPaintEvent* event);
    bool lineNumberAreaEvent(QEvent* event);   // tool tips and clicks on the gutter

    void setMarks(const QHash<int, Mark>& marks);   // key = 0-based line
    void clearMarks();

signals:
    void markClicked(int line, int partner);

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void updateLineNumberAreaWidth();
    void updateLineNumberArea(const QRect& rect, int dy);

private:
    int  tagWidth() const;
    int  lineAt(int y) const;    // 0-based line under a gutter y coordinate, -1 = none

    QWidget*         lineNumberArea_ = nullptr;
    bool             numbers_        = true;
    QHash<int, Mark> marks_;
};

#endif
