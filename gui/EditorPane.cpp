#include "EditorPane.h"

#include "CodeEditor.h"

#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QToolButton>
#include <QLabel>
#include <QList>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>

EditorPane::EditorPane(const QString& title, bool readOnly, const QString& placeholder,
                       bool lineNumbers, QWidget* parent)
    : QWidget(parent) {
    edit_ = new CodeEditor;
    edit_->showLineNumbers(lineNumbers);
    edit_->setReadOnly(readOnly);
    edit_->setPlaceholderText(placeholder);
    edit_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    edit_->setLineWrapMode(QPlainTextEdit::NoWrap);
    connect(edit_, &QPlainTextEdit::textChanged, this, &EditorPane::textEdited);
    connect(edit_, &CodeEditor::markClicked, this, &EditorPane::markClicked);

    connect(edit_, &QPlainTextEdit::blockCountChanged, this, &EditorPane::updateInfo);
    connect(edit_, &QPlainTextEdit::textChanged, this, &EditorPane::updateInfo);

    // header row: title, line count, then the buttons added with addHeaderButton()
    auto* bar = new QFrame;
    bar->setObjectName(QStringLiteral("paneHeader"));
    header_ = new QHBoxLayout(bar);
    header_->setContentsMargins(8, 3, 4, 3);
    header_->setSpacing(4);
    auto* titleLabel = new QLabel(title);
    titleLabel->setObjectName(QStringLiteral("paneTitle"));
    info_ = new QLabel;
    info_->setObjectName(QStringLiteral("paneInfo"));
    header_->addWidget(titleLabel);
    header_->addWidget(info_);
    header_->addStretch(1);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(bar);
    layout->addWidget(edit_, 1);
    bar->setVisible(!title.isEmpty());   // panes inside a tab use the tab's name instead
    updateInfo();
}

QToolButton* EditorPane::addHeaderButton(const QIcon& icon, const QString& text, const QString& toolTip) {
    auto* b = new QToolButton;
    b->setIcon(icon);
    b->setText(text);
    b->setToolTip(toolTip);
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setAutoRaise(true);
    b->setCursor(Qt::PointingHandCursor);
    header_->addWidget(b);
    return b;
}

void EditorPane::updateInfo() {
    const QString t = edit_->toPlainText();
    if (t.isEmpty()) { info_->clear(); return; }
    const int lines = edit_->blockCount() - (t.endsWith(QLatin1Char('\n')) ? 1 : 0);
    info_->setText(lines == 1 ? tr("1 line") : tr("%1 lines").arg(lines));
}

QString EditorPane::text() const { return edit_->toPlainText(); }

void EditorPane::setText(const QString& text) { edit_->setPlainText(text); }

void EditorPane::clear() {
    edit_->clear();
    clearHighlights();
}

void EditorPane::clearHighlights() {
    changeSelections_.clear();
    edit_->setExtraSelections(QList<QTextEdit::ExtraSelection>());
    edit_->clearMarks();
}

void EditorPane::showChanges(const QVector<DiffUtil::LineMark>& marks, bool inInput) {
    QList<QTextEdit::ExtraSelection> selections;
    QHash<int, CodeEditor::Mark> gutter;
    for (const DiffUtil::LineMark& m : marks) {
        const QTextBlock block = edit_->document()->findBlockByNumber(m.line);
        if (!block.isValid()) continue;

        QColor background = DiffUtil::color(m.kind);
        background.setAlpha(m.kind == DiffUtil::Change::Moved ? 55 : 70);
        QTextEdit::ExtraSelection sel;
        sel.format.setBackground(background);
        sel.format.setProperty(QTextFormat::FullWidthSelection, true);
        sel.cursor = QTextCursor(block);
        selections.append(sel);

        CodeEditor::Mark g;
        g.color   = DiffUtil::color(m.kind);
        g.tag     = DiffUtil::tag(m, inInput);
        g.toolTip = DiffUtil::toolTip(m, inInput);
        g.partner = m.partner;
        gutter.insert(m.line, g);
    }
    edit_->setExtraSelections(selections);
    edit_->setMarks(gutter);
    changeSelections_ = selections;
}

void EditorPane::revealLine(int line) {
    const QTextBlock block = edit_->document()->findBlockByNumber(line);
    if (!block.isValid()) return;
    QTextCursor cursor(block);
    edit_->setTextCursor(cursor);
    edit_->centerCursor();

    // a short outline flash on top of the change colours, so the eye finds the line
    QTextEdit::ExtraSelection flash;
    flash.format.setBackground(palette().color(QPalette::Highlight));
    flash.format.setForeground(palette().color(QPalette::HighlightedText));
    flash.format.setProperty(QTextFormat::FullWidthSelection, true);
    flash.cursor = cursor;
    QList<QTextEdit::ExtraSelection> withFlash = changeSelections_;
    withFlash.append(flash);
    edit_->setExtraSelections(withFlash);
    // put back whatever the change colours are by then (they may have been replaced)
    QTimer::singleShot(900, edit_, [this] { edit_->setExtraSelections(changeSelections_); });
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
    changeSelections_ = selections;
}