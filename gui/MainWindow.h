#ifndef GUI_MAINWINDOW_H
#define GUI_MAINWINDOW_H

// The main window: puts the parts together (PassPanel, EditorPane x4), owns the menu bar,
// toolbar, settings and help windows, and runs Optimizer::run() when asked.

#include <QMainWindow>
#include <QtGlobal>
#include <QString>
#include <memory>
#include <set>
#include <string>

#include "AppSettings.h"

class HelpDialog;
class SettingsDialog;
class QTabWidget;
class CyclesView;
namespace EquivalenceChecker { struct Report; }
class QTemporaryDir;


class EditorPane;
class PassPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;
    bool loadFile(const QString& path);

private slots:
    void openFile();
    void saveOutput();
    void copyOutput();
    void optimize();
    void inputEdited();
    void openSettings(bool registersPage = false);
    void openHelp();
    void about();
    void applySettings(const AppSettings& settings);   // from the panel or the dialog

private:
    void buildLayout();
    void buildActions();
    struct CheckOutcome { bool ran = false; bool equivalent = false; QString text, summary; };
    void showCheckResult(const CheckOutcome& outcome);   // back on the GUI thread
    // Runs in a thread. With "after every pass" ticked the passes are run again, checked one by one.
    void startEquivalenceCheck(const QString& inPath, const QString& outPath,
                               const std::set<std::string>& passes);

    PassPanel*  passes_ = nullptr;   // left column
    EditorPane* input_  = nullptr;   // assembly you edit
    EditorPane* output_ = nullptr;   // optimized assembly
    EditorPane* log_    = nullptr;   // what each pass did
    EditorPane* check_  = nullptr;   // Kites equivalence report
    QTabWidget* tabs_   = nullptr;   // holds the three panes above

    std::unique_ptr<QTemporaryDir> checkDir_;   // copies of in/out while the check runs
    bool checking_ = false;
    quint64 editRevision_ = 0;   // changes made to input, even during background checks
    quint64 checkRevision_ = 0;  // input revision whose result the thread will report

    AppSettings     settings_;
    SettingsDialog* settingsDialog_ = nullptr;   // created on first use
    HelpDialog*     helpDialog_     = nullptr;

    QString currentPath_;
};

#endif