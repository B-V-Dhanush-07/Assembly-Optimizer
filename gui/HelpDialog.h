#ifndef GUI_HELPDIALOG_H
#define GUI_HELPDIALOG_H

// Help window (F1): quick start, what each pass does, the equivalence check, shortcuts.

#include <QDialog>

class QTabWidget;

class HelpDialog : public QDialog {
    Q_OBJECT

public:
    enum Page { QuickStart = 0, Passes, ProcessorPage, Equivalence, Shortcuts };
    explicit HelpDialog(QWidget* parent = nullptr);
    void showPage(Page page);

private:
    QTabWidget* tabs_ = nullptr;
};

#endif
