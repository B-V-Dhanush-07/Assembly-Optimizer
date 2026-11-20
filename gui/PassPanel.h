#ifndef GUI_PASSPANEL_H
#define GUI_PASSPANEL_H

// Left column: the pass list, the target processor, the Optimize button and a compact "Equivalence check" box
// (on/off, after every pass, which registers, VM). Everything else about the check
// (kites-cli path, the full register list, time-out) is in the Settings dialog; both show
// the same AppSettings and stay in sync through MainWindow.

#include <QString>
#include <QWidget>

#include <set>
#include <string>
#include <vector>

#include "AppSettings.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QTimer;

class PassPanel : public QWidget {
    Q_OBJECT

public:
    explicit PassPanel(QWidget* parent = nullptr);

    // Keys of the ticked passes, e.g. {"cpf", "dce"} - what Optimizer::run() expects.
    std::set<std::string> chosenPasses() const;

    void setSummary(const QString& richText);   // text under the Optimize button

    // Show these settings (does not emit settingsEdited).
    void setSettings(const AppSettings& settings);

    // Spinner + "Checking equivalence..." while the check runs in the background.
    void setChecking(bool busy);

    // Evaluate needs an optimized result to compare against: MainWindow turns the button on/off.
    void setEvaluateEnabled(bool on);
    void setCheckResult(const QString& richText);

signals:
    void optimizeRequested();                         // the Optimize button was pressed
    void evaluateRequested();                         // the Evaluate button (in the box) was pressed
    void clearAllRequested();                         // the Clear all button was pressed
    void settingsEdited(const AppSettings& settings); // a control in the Evaluate box changed
    void settingsRequested(bool registersPage);       // "Settings..." / "Custom..." was chosen

private slots:
    void selectAll();
    void selectNone();
    void animate();

private:
    void passToggled(int index, bool checked);
    QWidget* buildEvaluateBox();
    QWidget* buildProcessorBox();
    void controlsChanged();

    std::vector<QCheckBox*> boxes_;
    std::vector<QString>    keys_;
    QLabel*                 summary_ = nullptr;
    QPushButton*            runBtn_  = nullptr;
    bool                    evalReady_ = false;   // an optimized result exists to evaluate
    bool                    busy_      = false;

    AppSettings   settings_;
    bool          updating_   = false;
    QComboBox*    cpu_        = nullptr;   // target processor (with / without forwarding)
    QLabel*       cpuHint_    = nullptr;
    QPushButton*  evalBtn_    = nullptr;   // runs the Kites check only when pressed
    QCheckBox*    eachPass_   = nullptr;
    QComboBox*    regs_       = nullptr;
    QLabel*       regsText_   = nullptr;
    QComboBox*    vm_         = nullptr;
    QLabel*       kitesInfo_  = nullptr;
    QProgressBar* busyBar_    = nullptr;
    QLabel*       checkLabel_ = nullptr;
    QTimer*       spinTimer_  = nullptr;
    int           spinFrame_  = 0;
};

#endif
