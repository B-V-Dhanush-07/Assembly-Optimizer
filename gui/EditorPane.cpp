#include "EditorPane.h"

#include <QFontDatabase>
#include <QLabel>
#include <QList>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QVBoxLayout>

EditorPane::EditorPane(const QString& title, bool readOnly, const QString& placeholder,QWidget* parent)
    : QWidget(parent) {
    edit_ = new QPlainTextEdit;
    edit_->setReadOnly(readOnly);
    edit_->setPlaceholderText(placeholder);
    edit_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    edit_->setLineWrapMode(QPlainTextEdit::NoWrap);
    connect(edit_, &QPlainTextEdit::textChanged, this, &EditorPane::textEdited);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    layout->addWidget(new QLabel(QStringLiteral("<b>%1</b>").arg(title)));
    layout->addWidget(edit_, 1);
}

QString EditorPane::text() const { return edit_->toPlainText(); }

void EditorPane::setText(const QString& text) { edit_->setPlainText(text); }

void EditorPane::clear() {
    edit_->clear();
    clearHighlights();
}

void EditorPane::clearHighlights() {
    edit_->setExtraSelections(QList<QTextEdit::ExtraSelection>());
}

void EditorPane::highlightLines(const QVector<int>& lines, const QColor& color) {
    QList<QTextEdit::ExtraSelection> selections;
    for (int line : lines) {
        const QTextBlock block = edit_->document()->findBlockByNumber(line);
        if (!block.isValid()) continue;

        QTextEdit::ExtraSelection sel;
        sel.format.setBackground(color);
        sel.format.setProperty(QTextFormat::FullWidthSelection, true);
        sel.cursor = QTextCursor(block);
        selections.append(sel);
    }
    edit_->setExtraSelections(selections);
}