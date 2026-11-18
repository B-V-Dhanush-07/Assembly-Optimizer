#ifndef GUI_PASSPANEL_H
#define GUI_PASSPANEL_H


#include <QString>
#include <QWidget>

#include <set>
#include <string>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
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

    // "Evaluate" section (Kites equivalence check)
    bool    evaluateChecked() const;   // run the Kites check after optimizing
    bool    eachPassChecked() const;   // ... after every pass, not only on the final code
    QString kitesPath() const;
    QString kitesVm() const;

    // Spinner + "Checking equivalence..." while the check runs in the background.
    void setChecking(bool busy);
    void setCheckResult(const QString& richText);

signals:
    void optimizeRequested();   // the Optimize button was pressed

private slots:
    void selectAll();
    void selectNone();
    void browseKites();
    void animate();

private:
    void passToggled(int index, bool checked);
    QWidget* buildEvaluateBox();

    std::vector<QCheckBox*> boxes_; 
    std::vector<QString>    keys_;
    QLabel*                 summary_ = nullptr;
    QPushButton*            runBtn_  = nullptr;


    QCheckBox*    evaluate_   = nullptr;
    QCheckBox*    eachPass_   = nullptr;
    QLineEdit*    kitesPath_  = nullptr;
    QComboBox*    vm_         = nullptr;
    QProgressBar* busyBar_    = nullptr;
    QLabel*       checkLabel_ = nullptr;
    QTimer*       spinTimer_  = nullptr;
    int           spinFrame_  = 0;
};

#endif