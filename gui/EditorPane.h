#ifndef GUI_EDITORPANE_H
#define GUI_EDITORPANE_H

//this is like textboxes

#include <QColor>
#include <QString>
#include <QVector>
#include <QWidget>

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
    void clearHighlights();

signals:
    void textEdited();  

private:
    void updateInfo();

    CodeEditor*     edit_    = nullptr;
    QHBoxLayout*    header_  = nullptr;
    QLabel*         info_    = nullptr;   // "12 lines"
};

#endif