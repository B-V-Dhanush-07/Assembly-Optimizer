#ifndef GUI_DIFFUTIL_H
#define GUI_DIFFUTIL_H

// Helpers that compare the input with the optimized output and count instructions.
//
// Every line that differs gets one of four kinds, so the GUI can colour it and say
// where it went:
//
//   Removed  red     only in the input: the optimizer deleted it
//   Changed  amber   rewritten in place: input line X became output line Y (different text)
//   Moved    blue    the same text is in both, but at another position (reordered,
//                    e.g. by scheduling or loop-invariant motion); 'partner' is where it went
//   Added    green   only in the output: a new line (unrolling, a rewrite, ...)

#include <QColor>
#include <QString>
#include <QStringList>
#include <QVector>

namespace DiffUtil {

enum class Change { Removed, Changed, Moved, Added };

struct LineMark {
    int     line    = -1;      // 0-based line in this pane
    Change  kind    = Change::Removed;
    int     partner = -1;      // 0-based line in the other pane (Changed / Moved), -1 = none
    QString partnerText;       // that line's text, for the tool tip
};

struct Diff {
    QVector<LineMark> input;    // marks for the input pane
    QVector<LineMark> output;   // marks for the output pane (bOffset already added)
    int  removed = 0, changed = 0, moved = 0, added = 0;   // counted once per pair
    bool skipped = false;       // true when the files were too big to compare
};

int countInstructions(const QString& text);

// Line-by-line diff of a (input) and b (output). White space differences are ignored and
// blank lines are never marked. bOffset is added to the line numbers reported for b (use 1
// if the first line of the output was cut off before calling).
Diff diffLines(const QStringList& a, const QStringList& b, int bOffset);

// Colour, short gutter tag ("-", "~12", "->12", "+") and one-sentence explanation for a mark.
// 'inInput' says which pane the mark is shown in; line numbers in texts are 1-based.
QColor  color(Change kind);
QString name(Change kind);                       // "Removed", "Changed", ...
QString tag(const LineMark& mark, bool inInput);
QString toolTip(const LineMark& mark, bool inInput);

// "3 removed · 2 changed · 5 moved · 1 added" (only the non-zero ones; "" if no change).
QString summary(const Diff& diff);

}

#endif
