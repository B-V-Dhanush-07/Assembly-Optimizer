#include "DiffUtil.h"

#include <QRegularExpression>

#include <algorithm>
#include <vector>

namespace DiffUtil {

int countInstructions(const QString& text) {
    static const QRegularExpression labelRe(QStringLiteral("^\\s*[A-Za-z0-9_.$]+:\\s*"));
    int count = 0;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (QString line : lines) {
        const int hash = line.indexOf(QLatin1Char('#'));
        if (hash >= 0) line.truncate(hash);
        line = line.trimmed();

        // a label infront of instruction is not a instruction
        QRegularExpressionMatch m = labelRe.match(line);
        while (m.hasMatch()) {
            line.remove(0, m.capturedLength());
            m = labelRe.match(line);
        }
        if (line.isEmpty() || line.startsWith(QLatin1Char('.'))) continue;
        ++count;
    }
    return count;
}

//checking lines which have changed
Diff diffLines(const QStringList& rawA, const QStringList& rawB, int bOffset) {
    Diff d;
    QStringList a, b;
    for (const QString& s : rawA) a << s.simplified();
    for (const QString& s : rawB) b << s.simplified();

    int pre = 0;
    while (pre < a.size() && pre < b.size() && a[pre] == b[pre]) ++pre;
    int suf = 0;
    while (suf < a.size() - pre && suf < b.size() - pre &&
           a[a.size() - 1 - suf] == b[b.size() - 1 - suf]) ++suf;

    const int n = a.size() - pre - suf;
    const int m = b.size() - pre - suf;
    if (static_cast<long long>(n) * m > 9000000LL) {   //too big for this simple method
        d.skipped = true;
        return d;
    }

    // lcs[i][j] = length of the longest common subsequence of a[pre+i ..] and b[pre+j ..]
    std::vector<int> lcs(static_cast<size_t>(n + 1) * (m + 1), 0);
    auto at = [&](int i, int j) -> int& { return lcs[static_cast<size_t>(i) * (m + 1) + j]; };
    for (int i = n - 1; i >= 0; --i) {
        for (int j = m - 1; j >= 0; --j) {
            if (a[pre + i] == b[pre + j]) at(i, j) = at(i + 1, j + 1) + 1;
            else at(i, j) = std::max(at(i + 1, j), at(i, j + 1));
        }
    }

    int i = 0, j = 0;
    while (i < n || j < m) {
        if (i < n && j < m && a[pre + i] == b[pre + j]) {
            ++i; ++j;
        } else if (j >= m || (i < n && at(i + 1, j) >= at(i, j + 1))) {
            if (!a[pre + i].isEmpty()) d.onlyInA.append(pre + i);
            ++i;
        } else {
            if (!b[pre + j].isEmpty()) d.onlyInB.append(pre + j + bOffset);
            ++j;
        }
    }
    return d;
}

}