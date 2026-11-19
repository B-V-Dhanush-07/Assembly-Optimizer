#ifndef GUI_CODEEDITOR_H
#define GUI_CODEEDITOR_H

// A QPlainTextEdit with a line-number gutter on the left (the classic Qt "Code Editor" pattern).
// Line numbers start at 1 and follow scrolling, so they always match the lines of the text.

#include <QPlainTextEdit>

class CodeEditor : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit CodeEditor(QWidget* parent = nullptr);

    void showLineNumbers(bool on);
    int  lineNumberAreaWidth() const;
    void lineNumberAreaPaintEvent(QPaintEvent* event);

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void updateLineNumberAreaWidth();
    void updateLineNumberArea(const QRect& rect, int dy);

private:
    QWidget* lineNumberArea_ = nullptr;
    bool     numbers_        = true;
};

#endif
