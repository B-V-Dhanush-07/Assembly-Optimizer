#ifndef GUI_DIFFUTIL_H
#define GUI_DIFFUTIL_H

//helper functions for checking diffrence in files and count instructions

#include <QString>
#include <QStringList>
#include <QVector>

namespace DiffUtil {

struct Diff {
    QVector<int> onlyInA;   // 0-based lines removed or changed in the input
    QVector<int> onlyInB;   // 0-based lines new or changed in the output
    bool         skipped = false;   // true when the files were too big to compare
};

int countInstructions(const QString& text);

// Line-by-line diff of a (input) and b (output). White space differences are ignored.
// bOffset is added to the line numbers reported for b (use 1 if the first line of the
// output was cut off before calling).
Diff diffLines(const QStringList& a, const QStringList& b, int bOffset);

}

#endif