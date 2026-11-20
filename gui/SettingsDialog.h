#ifndef GUI_SETTINGSDIALOG_H
#define GUI_SETTINGSDIALOG_H

// Settings window (Ctrl+,). It is not modal and every change applies at once, so it can be
// open while the optimizer or a Kites check is running; a run that is already going keeps
// the settings it started with, the next run uses the new ones.

#include <QDialog>
#include <vector>

#include "AppSettings.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QRadioButton;
class QSpinBox;
class QTabWidget;

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = nullptr);

    void setSettings(const AppSettings& settings);   // show these values (no changed() signal)
    void showRegistersPage();                         // open on the register list

signals:
    void changed(const AppSettings& settings);

private:
    QWidget* buildProcessorPage();
    QWidget* buildCheckPage();
    QWidget* buildRegistersPage();
    QWidget* buildKitesPage();
    void emitChanged();
    void updateKitesStatus();
    void setCustom(const std::set<std::string>& regs);

    AppSettings settings_;
    bool updating_ = false;

    QTabWidget*   tabs_      = nullptr;
    QComboBox*    cpu_       = nullptr;
    QLabel*       cpuHint_   = nullptr;
    QCheckBox*    eachPass_  = nullptr;
    QComboBox*    vm_        = nullptr;
    QRadioButton* regReturn_ = nullptr;
    QRadioButton* regAll_    = nullptr;
    QRadioButton* regCustom_ = nullptr;
    std::vector<QCheckBox*> regBoxes_;   // index = x number (0 unused)
    QWidget*      regGrid_   = nullptr;
    QLabel*       regSummary_ = nullptr;
    QLineEdit*    kites_     = nullptr;
    QLabel*       kitesStatus_ = nullptr;
    QSpinBox*     timeout_   = nullptr;
    QSpinBox*     rows_      = nullptr;
};

#endif
