#ifndef GUI_EDITORPANE_H
#define GUI_EDITORPANE_H

//this is like textboxes

#include <QColor>
#include <QString>
#include <QVector>
#include <QWidget>

class QPlainTextEdit;

class EditorPane : public QWidget {
    Q_OBJECT

public:
    EditorPane(const QString& title, bool readOnly, const QString& placeholder,
               QWidget* parent = nullptr);

    QString text() const;
    void    setText(const QString& text);
    void    clear();

    // Colour whole lines (0-based line numbers). Replaces earlier highlights.
    void highlightLines(const QVector<int>& lines, const QColor& color);
    void clearHighlights();

signals:
    void textEdited();  

private:
    QPlainTextEdit* edit_ = nullptr;
};

#endif