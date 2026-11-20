#ifndef GUI_ANALYTICSVIEW_H
#define GUI_ANALYTICSVIEW_H

// "How much did the code improve?"
//
//   AnalyticsStrip  - a row of stat tiles above the code boxes, always on screen:
//                     instructions, estimated cycles, stalls, run time, lines changed, passes.
//   AnalyticsView   - the Analytics tab: three small charts with hover tooltips
//                       1. before vs after for every metric (each row on its own scale),
//                       2. how many changes each pass made,
//                       3. the instruction mix before and after.
//
// Both are filled from one Snapshot that MainWindow builds after Optimize (and again when
// the cycle estimate changes: clock, loop assumption, processor).

#include <QString>
#include <QVector>
#include <QWidget>

#include "Analytics.h"
#include "DiffUtil.h"
#include "../src/CycleEstimator.h"

class QLabel;

namespace AnalyticsUi {

struct Snapshot {
    bool    valid = false;
    QString processor;                   // readable name
    int     instrBefore = 0, instrAfter = 0;
    DiffUtil::Diff diff;
    int     rounds = 1;
    int     passesRun = 0;               // ticked passes
    QVector<Analytics::PassActivity> passes;
    QVector<int> mixBefore, mixAfter;
    bool    haveCycles = false;
    CycleEstimator::Estimate before, after;
};

}

class AnalyticsStrip : public QWidget {
    Q_OBJECT
public:
    explicit AnalyticsStrip(QWidget* parent = nullptr);
    void setSnapshot(const AnalyticsUi::Snapshot& s);
    void clear();

private:
    struct Tile { QLabel* head; QLabel* value; QLabel* caption; QLabel* delta; QWidget* box; };
    Tile makeTile(const QString& title);
    void setTile(Tile& t, const QString& value, const QString& caption, const QString& delta, int good,
                 const QString& tip);   // good: +1 better, -1 worse, 0 neutral

    QVector<Tile> tiles_;
    QLabel*       empty_ = nullptr;
};

class AnalyticsView : public QWidget {
    Q_OBJECT
public:
    explicit AnalyticsView(QWidget* parent = nullptr);
    void setSnapshot(const AnalyticsUi::Snapshot& s);
    void clear();

private:
    class Chart;
    Chart*  metrics_ = nullptr;
    Chart*  passes_  = nullptr;
    Chart*  mix_     = nullptr;
    QLabel* empty_   = nullptr;
    QWidget* charts_ = nullptr;
    QWidget* scroll_ = nullptr;
};

#endif
