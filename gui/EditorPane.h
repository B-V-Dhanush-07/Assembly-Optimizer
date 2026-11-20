#ifndef GUI_EDITORPANE_H
#define GUI_EDITORPANE_H

//this is like textboxes

#include <QColor>
#include <QList>
#include <QString>
#include <QTextEdit>
#include <QVector>
#include <QWidget>

#include "DiffUtil.h"

class QHBoxLayout;
class QIcon;
class QLabel;
class CodeEditor;
class QToolButton;

class EditorPane : public QWidget {
    Q_OBJECT

public:
    // lineNumbers: show a line-number gutter (used for the input and output code boxes).
    EditorPane(const QString& title, bool readOnly, const QString& placeholder,
               bool lineNumbers = false, QWidget* parent = nullptr);

    QString text() const;
    void    setText(const QString& text);
    void    clear();

    // A small button in the header row, right of the title (e.g. "Load file", "Copy").
    QToolButton* addHeaderButton(const QIcon& icon, const QString& text, const QString& toolTip);

    // Colour whole lines (0-based line numbers). Replaces earlier highlights.
    void highlightLines(const QVector<int>& lines, const QColor& color);
    // Colour every changed line by its kind and put a marker in the gutter (DiffUtil).
    // inInput: these marks belong to the input box (decides the arrow direction and texts).
    void showChanges(const QVector<DiffUtil::LineMark>& marks, bool inInput);
    void clearHighlights();          // removes line colours and gutter markers

    // Scroll so 'line' (0-based) is visible, put the cursor there and flash it.
    void revealLine(int line);

signals:
    void textEdited();
    void markClicked(int line, int partner);   // a gutter marker with a partner line was clicked

private:
    void updateInfo();

    CodeEditor*     edit_    = nullptr;
    QHBoxLayout*    header_  = nullptr;
    QLabel*         info_    = nullptr;   // "12 lines"
    QList<QTextEdit::ExtraSelection> changeSelections_;   // the current change colours
};

#endif