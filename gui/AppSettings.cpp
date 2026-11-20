#include "AppSettings.h"

#include <QCoreApplication>
#include <QSettings>
#include <QStringList>

#include "../src/Processor.h"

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
    return QString::fromStdString(EquivalenceChecker::describeRegistersBoth(chosenRegisters()));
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

::PassManager::Options AppSettings::passOptions() const {
    ::PassManager::Options o;
    o.processor     = processor.toStdString();
    return o;
}

QVector<QPair<QString, QString>> AppSettings::processorChoices() {
    QVector<QPair<QString, QString>> list;
    for (const Processor::Model& m : Processor::all())
        list.append({QString::fromStdString(m.name), QString::fromStdString(m.key)});
    return list;
}

QVector<QPair<QString, QString>> AppSettings::vmChoices() {
    QVector<QPair<QString, QString>> list;
    for (const Processor::Vm& v : Processor::kitesVms())
        list.append({QString::fromStdString(v.name), QString::fromStdString(v.key)});
    return list;
}

QString AppSettings::vmLabel(const QString& key) {
    return QString::fromStdString(Processor::vmLabel(key.toStdString()));
}

QString AppSettings::processorLabel(const QString& key) {
    const Processor::Model* m = Processor::find(key.toStdString());
    return m ? QString::fromStdString(m->name) : key;
}

QString AppSettings::processorHint(const QString& key) {
    const Processor::Model* m = Processor::find(key.toStdString());
    if (!m) return QString();
    auto tr = [](const char* s) { return QCoreApplication::translate("AppSettings", s); };
    return m->forwarding
        ? tr("A result is ready for the very next instruction; only a load needs 1 stall.")
        : tr("Every result goes through the register file: a reader waits 2 cycles, so scheduling "
             "moves more independent instructions in between.");
}

AppSettings AppSettings::load() {
    QSettings s;
    AppSettings a;
    a.processor        = s.value("target/processor", a.processor).toString();
    const Processor::Model* cpu = Processor::find(a.processor.toStdString());   // old saved "rv5-h-f" etc. still work
    a.processor        = cpu ? QString::fromStdString(cpu->key) : QStringLiteral("fwd");
    a.eachPass         = s.value("check/eachPass", a.eachPass).toBool();
    a.vm               = s.value("check/vm", a.vm).toString();
    a.kitesPath        = s.value("check/kitesPath", a.kitesPath).toString();
    bool shownVm = false;   // only the listed VMs (an old "target" or rv5-nh-* setting falls back)
    for (const Processor::Vm& v : Processor::kitesVms()) if (a.vm == QString::fromStdString(v.key)) shownVm = true;
    if (!shownVm) a.vm = QStringLiteral("rvss");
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
    s.setValue("target/processor", processor);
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
