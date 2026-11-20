#include "DiffUtil.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>

#include <algorithm>
#include <cstdlib>
#include <deque>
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

namespace {
// "add a0, a1, t0  # x" -> {"add", "a0", "a1", "t0"}; labels in front are dropped
QStringList tokens(const QString& line) {
    static const QRegularExpression split(QStringLiteral("[^A-Za-z0-9_.]+"));
    QString code = line;
    const int hash = code.indexOf(QLatin1Char('#'));
    if (hash >= 0) code.truncate(hash);
    const int colon = code.lastIndexOf(QLatin1Char(':'));
    if (colon >= 0) code.remove(0, colon + 1);
    return code.split(split, Qt::SkipEmptyParts);
}

// How much two lines look like one instruction rewritten: destination +3, mnemonic +2,
// +1 for every other shared operand. 0 = nothing in common.
int similarity(const QString& x, const QString& y) {
    const QStringList a = tokens(x), b = tokens(y);
    if (a.isEmpty() || b.isEmpty()) return 0;
    int score = 0;
    if (a[0] == b[0]) score += 2;
    if (a.size() > 1 && b.size() > 1 && a[1] == b[1]) score += 3;
    for (int i = 2; i < a.size(); ++i)
        if (b.mid(1).contains(a[i])) ++score;
    return score;
}
}

// 1. LCS on the normalised lines: the longest run of lines that stayed in order.
// 2. Every input line outside the LCS whose exact text is also outside the LCS in the
//    output was reordered: pair them up as "Moved" (first free copy, in order).
// 3. What is left of the deleted / inserted lines near the same place (same gap between two
//    LCS lines, or one gap apart) that look like one instruction rewritten is "Changed".
// 4. Anything still unpaired is "Removed" (input) or "Added" (output).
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

    // walk the table; 'gap' counts the LCS lines seen so far, so deleted and inserted lines
    // with the same gap number sit between the same two unchanged lines
    struct Loose { int line; int gap; bool used; };
    std::vector<Loose> deleted, inserted;
    int i = 0, j = 0, gap = 0;
    while (i < n || j < m) {
        if (i < n && j < m && a[pre + i] == b[pre + j]) {
            ++i; ++j; ++gap;
        } else if (j >= m || (i < n && at(i + 1, j) >= at(i, j + 1))) {
            if (!a[pre + i].isEmpty()) deleted.push_back({pre + i, gap, false});
            ++i;
        } else {
            if (!b[pre + j].isEmpty()) inserted.push_back({pre + j, gap, false});
            ++j;
        }
    }

    auto addPair = [&](Change kind, int la, int lb) {
        d.input.append({la, kind, lb + bOffset, rawB[lb].trimmed()});
        d.output.append({lb + bOffset, kind, la, rawA[la].trimmed()});
    };

    // 2. moved: same text on both sides
    QHash<QString, std::deque<int>> freeInserted;   // text -> indices into 'inserted'
    for (int k = 0; k < static_cast<int>(inserted.size()); ++k)
        freeInserted[b[inserted[k].line]].push_back(k);
    for (Loose& del : deleted) {
        auto it = freeInserted.find(a[del.line]);
        if (it == freeInserted.end() || it->empty()) continue;
        Loose& ins = inserted[static_cast<size_t>(it->front())];
        it->pop_front();
        del.used = ins.used = true;
        addPair(Change::Moved, del.line, ins.line);
        ++d.moved;
    }

    // 3. changed: a leftover input line and a leftover output line that look like the same
    //    instruction rewritten (same destination register, same mnemonic, shared operands),
    //    first inside the same gap, then one gap apart (a move nearby can shift the gaps)
    for (int maxGapDistance = 0; maxGapDistance <= 1; ++maxGapDistance) {
        const int needed = 3;   // same destination, or same mnemonic + a shared operand
        for (Loose& del : deleted) {
            if (del.used) continue;
            int best = -1, bestScore = needed - 1;
            for (int c = 0; c < static_cast<int>(inserted.size()); ++c) {
                const Loose& ins = inserted[static_cast<size_t>(c)];
                if (ins.used || std::abs(ins.gap - del.gap) > maxGapDistance) continue;
                const int score = similarity(a[del.line], b[ins.line]);
                if (score > bestScore) { bestScore = score; best = c; }
            }
            if (best < 0) continue;
            Loose& ins = inserted[static_cast<size_t>(best)];
            del.used = ins.used = true;
            addPair(Change::Changed, del.line, ins.line);
            ++d.changed;
        }
    }

    // 4. the rest
    for (const Loose& del : deleted)
        if (!del.used) { d.input.append({del.line, Change::Removed, -1, QString()}); ++d.removed; }
    for (const Loose& ins : inserted)
        if (!ins.used) { d.output.append({ins.line + bOffset, Change::Added, -1, QString()}); ++d.added; }
    return d;
}

QColor color(Change kind) {
    switch (kind) {
    case Change::Removed: return QColor(220, 60, 60);
    case Change::Changed: return QColor(225, 150, 20);
    case Change::Moved:   return QColor(60, 120, 230);
    case Change::Added:   return QColor(50, 170, 80);
    }
    return QColor();
}

QString name(Change kind) {
    switch (kind) {
    case Change::Removed: return QCoreApplication::translate("DiffUtil", "Removed");
    case Change::Changed: return QCoreApplication::translate("DiffUtil", "Changed");
    case Change::Moved:   return QCoreApplication::translate("DiffUtil", "Moved");
    case Change::Added:   return QCoreApplication::translate("DiffUtil", "Added");
    }
    return QString();
}

QString tag(const LineMark& mark, bool inInput) {
    const QString other = QString::number(mark.partner + 1);
    switch (mark.kind) {
    case Change::Removed: return QStringLiteral("−");                                   // −
    case Change::Added:   return QStringLiteral("+");
    case Change::Changed: return QStringLiteral("~") + other;
    case Change::Moved:   return (inInput ? QStringLiteral("→") : QStringLiteral("←")) + other;   // → / ←
    }
    return QString();
}

QString toolTip(const LineMark& mark, bool inInput) {
    auto tr = [](const char* s) { return QCoreApplication::translate("DiffUtil", s); };
    const QString other = QString::number(mark.partner + 1);
    const QString code  = QStringLiteral("<br><code>%1</code>").arg(mark.partnerText.toHtmlEscaped());
    switch (mark.kind) {
    case Change::Removed:
        return tr("<b>Removed</b> - this line is not in the optimized output.");
    case Change::Added:
        return tr("<b>Added</b> - a new line that is not in the input (unrolling, a rewrite, ...).");
    case Change::Changed:
        return (inInput ? tr("<b>Changed</b> - rewritten as output line %1:")
                        : tr("<b>Changed</b> - rewritten from input line %1:")).arg(other) + code +
               tr("<br><i>Click the marker to jump there.</i>");
    case Change::Moved:
        return (inInput ? tr("<b>Moved</b> - same instruction, reordered: it is now output line %1.")
                        : tr("<b>Moved</b> - same instruction, reordered: it was input line %1.")).arg(other) +
               tr("<br><i>Click the marker to jump there.</i>");
    }
    return QString();
}

QString summary(const Diff& diff) {
    QStringList parts;
    auto tr = [](const char* s) { return QCoreApplication::translate("DiffUtil", s); };
    if (diff.removed) parts << tr("%1 removed").arg(diff.removed);
    if (diff.changed) parts << tr("%1 changed").arg(diff.changed);
    if (diff.moved)   parts << tr("%1 moved").arg(diff.moved);
    if (diff.added)   parts << tr("%1 added").arg(diff.added);
    return parts.join(QStringLiteral(" · "));
}

}
