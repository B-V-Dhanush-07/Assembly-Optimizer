#ifndef GUI_PASSPANEL_H
#define GUI_PASSPANEL_H

// Left column: the pass list, the Optimize button and a compact "Equivalence check" box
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
    void setCheckResult(const QString& richText);

signals:
    void optimizeRequested();                         // the Optimize button was pressed
    void settingsEdited(const AppSettings& settings); // a control in the Evaluate box changed
    void settingsRequested(bool registersPage);       // "Settings..." / "Custom..." was chosen

private slots:
    void selectAll();
    void selectNone();
    void animate();

private:
    void passToggled(int index, bool checked);
    QWidget* buildEvaluateBox();
    void controlsChanged();

    std::vector<QCheckBox*> boxes_;
    std::vector<QString>    keys_;
    QLabel*                 summary_ = nullptr;
    QPushButton*            runBtn_  = nullptr;

    AppSettings   settings_;
    bool          updating_   = false;
    QCheckBox*    evaluate_   = nullptr;
    QCheckBox*    eachPass_   = nullptr;
    QComboBox*    regs_       = nullptr;
    QLabel*       regsText_   = nullptr;
    QComboBox*    vm_         = nullptr;
    QLabel*       kitesInfo_  = nullptr;
    QWidget*      details_    = nullptr;   // the controls that only matter when the check is on
    QProgressBar* busyBar_    = nullptr;
    QLabel*       checkLabel_ = nullptr;
    QTimer*       spinTimer_  = nullptr;
    int           spinFrame_  = 0;
};

#endif
