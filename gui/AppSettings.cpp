#include "AppSettings.h"

#include <QCoreApplication>
#include <QSettings>
#include <QStringList>

std::set<std::string> AppSettings::chosenRegisters() const {
    std::set<std::string> regs;
    switch (registers) {
    case Registers::Return: EquivalenceChecker::parseRegisterList("ret", &regs); break;
    case Registers::All:    EquivalenceChecker::parseRegisterList("all", &regs); break;
    case Registers::Custom: regs = customRegisters; break;
    }
    if (regs.empty()) EquivalenceChecker::parseRegisterList("ret", &regs);
    return regs;
}

QString AppSettings::registersText() const {
    return QString::fromStdString(EquivalenceChecker::describeRegisters(chosenRegisters()));
}

QString AppSettings::resolvedKitesPath() const {
    if (!kitesPath.trimmed().isEmpty()) return kitesPath.trimmed();
    return QString::fromStdString(
        EquivalenceChecker::findKites(QCoreApplication::applicationDirPath().toStdString()));
}

EquivalenceChecker::Options AppSettings::checkOptions() const {
    EquivalenceChecker::Options o;
    o.kitesPath      = resolvedKitesPath().toStdString();
    o.vm             = vm.toStdString();
    o.timeoutSeconds = timeoutSeconds;
    o.dataRows       = dataRows;
    o.registers      = chosenRegisters();
    return o;
}

AppSettings AppSettings::load() {
    QSettings s;
    AppSettings a;
    a.checkEquivalence = s.value("check/enabled", a.checkEquivalence).toBool();
    a.eachPass         = s.value("check/eachPass", a.eachPass).toBool();
    a.vm               = s.value("check/vm", a.vm).toString();
    a.kitesPath        = s.value("check/kitesPath", a.kitesPath).toString();
    a.registers        = static_cast<Registers>(s.value("check/registers", 0).toInt());
    a.timeoutSeconds   = qBound(1, s.value("check/timeout", a.timeoutSeconds).toInt(), 600);
    a.dataRows         = qBound(1, s.value("check/dataRows", a.dataRows).toInt(), 65536);
    const QString custom = s.value("check/customRegisters").toString();
    std::set<std::string> regs;
    if (!custom.isEmpty() && EquivalenceChecker::parseRegisterList(custom.toStdString(), &regs))
        a.customRegisters = regs;
    // an old saved "external/kites-cli" default only works from the repo folder: auto-detect instead
    if (a.kitesPath == QLatin1String("external/kites-cli")) a.kitesPath.clear();
    return a;
}

void AppSettings::save() const {
    QSettings s;
    s.setValue("check/enabled", checkEquivalence);
    s.setValue("check/eachPass", eachPass);
    s.setValue("check/vm", vm);
    s.setValue("check/kitesPath", kitesPath);
    s.setValue("check/registers", static_cast<int>(registers));
    s.setValue("check/timeout", timeoutSeconds);
    s.setValue("check/dataRows", dataRows);
    QStringList names;
    for (const auto& r : customRegisters) names << QString::fromStdString(r);
    s.setValue("check/customRegisters", names.join(QLatin1Char(',')));
}
