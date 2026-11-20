#include "Analytics.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QSet>

namespace Analytics {

QVector<PassActivity> passActivity(const QString& log) {
    auto tr = [](const char* s) { return QCoreApplication::translate("Analytics", s); };
    // log marker -> pass. Each marker is printed once per change (unrolling: once per loop,
    // scheduling: once per reordered block or hoisted instruction).
    struct Marker { const char* prefix; const char* key; QString title; };
    const QVector<Marker> markers = {
        {"========== Unreachable Block", "unreach", tr("Unreachable code")},
        {"[Constant Propagation]",       "cpf",     tr("Constant prop. & folding")},
        {"[Copy Propagation]",           "cp",      tr("Copy propagation")},
        {"[Common Subexpression",        "ecs",     tr("Common subexpressions")},
        {"[Peephole Optimization]",      "po",      tr("Peephole")},
        {"[DCE]",                        "dce",     tr("Dead code")},
        {"[Loop Invariant Code Motion]", "licm",    tr("Loop-invariant motion")},
        {"          Loop Unrolling",     "lu",      tr("Loop unrolling")},
        {"[Scheduling",                  "sched",   tr("Scheduling")},
    };
    QVector<PassActivity> result;
    for (const Marker& m : markers) result.append({QString::fromLatin1(m.key), m.title, 0});
    const QStringList lines = log.split(QLatin1Char('\n'));
    for (const QString& line : lines) {
        for (int i = 0; i < markers.size(); ++i)
            if (line.startsWith(QLatin1String(markers[i].prefix))) { ++result[i].changes; break; }
    }
    return result;
}

int rounds(const QString& log) {
    static const QRegularExpression re(QStringLiteral("^=== Round (\\d+) ===$"), QRegularExpression::MultilineOption);
    int last = 1;
    auto it = re.globalMatch(log);
    while (it.hasNext()) last = qMax(last, it.next().captured(1).toInt());
    return last;
}

QString kindName(int kind) {
    auto tr = [](const char* s) { return QCoreApplication::translate("Analytics", s); };
    switch (kind) {
    case Alu:     return tr("ALU");
    case Load:    return tr("Load");
    case Store:   return tr("Store");
    case MulDiv:  return tr("Mul/Div");
    case Control: return tr("Branch/Jump");
    case Nop:     return tr("NOP");
    default:      return tr("Other");
    }
}

QVector<int> instructionMix(const QString& text) {
    static const QRegularExpression labelRe(QStringLiteral("^\\s*[A-Za-z0-9_.$]+:\\s*"));
    static const QSet<QString> loads  = {"lb","lh","lw","ld","lbu","lhu","lwu","flw","fld","lwsp","ldsp","flwsp","fldsp"};
    static const QSet<QString> stores = {"sb","sh","sw","sd","fsw","fsd","swsp","sdsp","fswsp","fsdsp"};
    static const QSet<QString> control = {"j","jal","jr","jalr","ret","call","tail","beq","bne","blt","bge","bltu",
                                          "bgeu","beqz","bnez","blez","bgez","bltz","bgtz","bgt","ble","bgtu","bleu"};
    static const QSet<QString> other  = {"ecall","ebreak","fence","fence.i","wfi","csrr","csrw","csrrw","csrrs","csrrc",
                                         "csrrwi","csrrsi","csrrci"};
    QVector<int> mix(KindCount, 0);
    for (QString line : text.split(QLatin1Char('\n'))) {
        const int hash = line.indexOf(QLatin1Char('#'));
        if (hash >= 0) line.truncate(hash);
        line = line.trimmed();
        QRegularExpressionMatch m = labelRe.match(line);
        while (m.hasMatch()) { line.remove(0, m.capturedLength()); m = labelRe.match(line); }
        if (line.isEmpty() || line.startsWith(QLatin1Char('.'))) continue;
        QString op = line.section(QRegularExpression(QStringLiteral("\\s+")), 0, 0).toLower();
        if (op.startsWith(QLatin1String("c."))) op = op.mid(2);
        if (op == QLatin1String("nop"))                                  ++mix[Nop];
        else if (loads.contains(op))                                     ++mix[Load];
        else if (stores.contains(op))                                    ++mix[Store];
        else if (op.startsWith(QLatin1String("mul")) || op.startsWith(QLatin1String("div")) ||
                 op.startsWith(QLatin1String("rem")))                    ++mix[MulDiv];
        else if (control.contains(op))                                   ++mix[Control];
        else if (other.contains(op) || op.startsWith(QLatin1String("amo")) ||
                 op.startsWith(QLatin1String("lr.")) || op.startsWith(QLatin1String("sc.")))  ++mix[Other];
        else                                                             ++mix[Alu];
    }
    return mix;
}

}
