#ifndef GUI_ANALYTICS_H
#define GUI_ANALYTICS_H

// Numbers behind the analytics strip and the Analytics tab: how much the optimizer improved the
// code. Everything is worked out from what the GUI already has after Optimize: the input, the
// output, the pass log, the line diff (DiffUtil) and the cycle estimate (CycleEstimator).

#include <QString>
#include <QStringList>
#include <QVector>

namespace Analytics {

// What each pass did, counted from the pass log (one entry per change the pass reported).
struct PassActivity {
    QString key;       // "cpf", "dce", ...
    QString title;     // "Constant propagation"
    int     changes = 0;
};
QVector<PassActivity> passActivity(const QString& log);   // every pass that logs, in pass order
int rounds(const QString& log);                          // "=== Round n ===" lines (at least 1)

// Instruction mix of a program.
enum Kind { Alu, Load, Store, MulDiv, Control, Nop, Other, KindCount };
QString kindName(int kind);                              // "ALU", "Load", ...
QVector<int> instructionMix(const QString& text);        // KindCount counters

}

#endif
