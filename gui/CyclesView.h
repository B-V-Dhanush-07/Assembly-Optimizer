#ifndef GUI_CYCLESVIEW_H
#define GUI_CYCLESVIEW_H

// The "Cycles & time" tab: a static estimate (src/CycleEstimator.h) of how long the input and
// the optimized program take on the target processor, side by side.
//
//   [ Clock 100 MHz ] [ Unknown loops run 10x ]           5-stage pipeline with forwarding
//   ----------------------------------------------------------------------------------
//   2.37x faster  -  41 fewer cycles (-57.7%)
//                          Before     After     Change        | per block (after):
//   Executed instructions      46        24     -22 (-47.8%)  | block   runs  instr stalls cycles
//   Stall cycles               13         0     -13           | main      1     8     0     8
//   ...                                                        | ...
//
// "How is this estimated?" (top right) opens the explanation of the model.
// Changing the clock or the loop assumption re-computes at once; both are remembered.

#include <QString>
#include <QTemporaryDir>
#include <QWidget>

#include <memory>

#include "../src/CycleEstimator.h"

class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class QTableWidget;

class CyclesView : public QWidget {
    Q_OBJECT

public:
    explicit CyclesView(QWidget* parent = nullptr);

    // Estimate both programs for 'processor' (Processor.h key). 'optimizedFor' is the processor
    // the output was scheduled for; a note is shown when it differs.
    void setPrograms(const QString& original, const QString& optimized,
                     const QString& processor, const QString& optimizedFor);
    void setProcessor(const QString& processor);   // re-time the same programs
    void clear();

    bool hasResult() const { return have_; }
    const CycleEstimator::Estimate& before() const { return before_; }
    const CycleEstimator::Estimate& after() const  { return after_; }

signals:
    void estimated();   // before() / after() are new (also after clock / loop changes)

private:
    void recompute();
    void explain();          // the "How is this estimated?" window
    void fillTable();

    QDoubleSpinBox* clock_    = nullptr;
    QSpinBox*       loops_    = nullptr;
    QLabel*         cpu_      = nullptr;
    QLabel*         headline_ = nullptr;
    QTableWidget*   table_    = nullptr;
    QTableWidget*   blocks_   = nullptr;

    bool    have_ = false;
    QString original_, optimized_, processor_, optimizedFor_;
    CycleEstimator::Estimate before_, after_;
    std::unique_ptr<QTemporaryDir> dir_;
};

#endif
