#ifndef GUI_PASSPANEL_H
#define GUI_PASSPANEL_H


#include <QString>
#include <QWidget>

#include <set>
#include <string>
#include <vector>

class QCheckBox;
class QLabel;

class PassPanel : public QWidget {
    Q_OBJECT

public:
    explicit PassPanel(QWidget* parent = nullptr);

    // Keys of the ticked passes, e.g. {"cpf", "dce"} - what Optimizer::run() expects.
    std::set<std::string> chosenPasses() const;

    void setSummary(const QString& richText);   // text under the Optimize button

signals:
    void optimizeRequested();   // the Optimize button was pressed

private slots:
    void selectAll();
    void selectNone();

private:
    void passToggled(int index, bool checked);

    std::vector<QCheckBox*> boxes_; 
    std::vector<QString>    keys_;
    QLabel*                 summary_ = nullptr;
};

#endif