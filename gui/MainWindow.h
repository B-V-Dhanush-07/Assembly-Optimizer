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
#include "DiffUtil.h"

class HelpDialog;
class SettingsDialog;
class QTabWidget;
class CyclesView;
class AnalyticsStrip;
class AnalyticsView;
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
    void evaluate();      // Evaluate button: Kites check of the last Optimize result
    void clearAll();      // empties input, output, pass log and check result
    void inputEdited();
    void openSettings(bool registersPage = false);
    void openHelp();
    void about();
    void applySettings(const AppSettings& settings);   // from the panel or the dialog
    void updateSummary();   // text under Optimize: instructions, lines, estimated cycles
    void refreshAnalytics();   // strip above the code boxes + Analytics tab
    // Bottom panel (pass log, check, cycles): 0 = collapsed to its tab bar, 1 = normal, 2 = full height.
    void setBottomPanel(int state);
    void showBottomTab(QWidget* page);   // switch tab, un-collapsing the panel if needed

private:
    void buildLayout();
    void buildActions();
    struct CheckOutcome { bool ran = false; bool equivalent = false; QString text, summary; };
    void showCheckResult(const CheckOutcome& outcome);   // back on the GUI thread
    // Runs in a thread. With "after every pass" ticked the passes are run again, checked one by one.
    void startEquivalenceCheck();

    PassPanel*  passes_ = nullptr;   // left column
    EditorPane* input_  = nullptr;   // assembly you edit
    EditorPane* output_ = nullptr;   // optimized assembly
    EditorPane* log_    = nullptr;   // what each pass did
    EditorPane* check_  = nullptr;   // Kites equivalence report
    CyclesView* cycles_ = nullptr;   // cycle / time estimate before vs after
    QTabWidget* tabs_   = nullptr;   // holds the panes above
    class QSplitter* vertical_ = nullptr;   // code boxes above, tabs_ below
    class QButtonGroup* panelButtons_ = nullptr;
    int         panelState_ = 1;
    QList<int>  normalSizes_;        // splitter sizes to go back to from collapsed / full
    QString     summaryBase_;        // instructions + lines part of the summary
    AnalyticsStrip* strip_     = nullptr;   // improvement tiles above the code boxes
    AnalyticsView*  analytics_ = nullptr;   // charts tab
    QString         lastLog_;               // pass log of the last Optimize
    int             lastInstrBefore_ = 0, lastInstrAfter_ = 0;

    std::unique_ptr<QTemporaryDir> checkDir_;   // copies of in/out while the check runs
    bool checking_ = false;
    quint64 editRevision_ = 0;   // changes made to input, even during background checks
    quint64 checkRevision_ = 0;  // input revision whose result the thread will report

    AppSettings     settings_;
    SettingsDialog* settingsDialog_ = nullptr;   // created on first use
    HelpDialog*     helpDialog_     = nullptr;

    QString currentPath_;

    // What the last successful Optimize produced: Evaluate checks exactly this pair.
    bool                  haveResult_ = false;
    QString               lastOriginal_, lastOptimized_;
    std::set<std::string> lastPasses_;
    ::PassManager::Options lastPassOptions_;      // processor + padding of that run
    quint64               resultRevision_ = 0;   // editRevision_ when it was produced
    DiffUtil::Diff        lastDiff_;
};

#endif