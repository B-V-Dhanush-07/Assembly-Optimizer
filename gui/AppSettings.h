#ifndef GUI_APPSETTINGS_H
#define GUI_APPSETTINGS_H

// Everything the user can set for the target processor and the equivalence check, kept in
// one struct so the left panel, the Settings dialog and the worker threads all read the same values.
// Saved with QSettings, so the choices survive a restart.

#include <QPair>
#include <QString>
#include <QVector>
#include <set>
#include <string>

#include "../src/EquivalenceChecker.h"
#include "../src/PassManager.h"

struct AppSettings {
    enum class Registers { Return, All, Custom };

    // Target processor (Processor.h key): "fwd" or "nofwd". The scheduler optimizes for it.
    QString   processor        = QStringLiteral("fwd");

    bool      eachPass         = false;   // Evaluate checks after every pass
    QString   vm               = QStringLiteral("rvss");   // Kites VM key (rvss, rv5-h-f, rv5-h-nf)
    QString   kitesPath;                  // empty = find it automatically
    Registers registers        = Registers::Return;
    std::set<std::string> customRegisters{"x10", "x11"};   // used when registers == Custom
    int       timeoutSeconds   = 10;
    int       dataRows         = 128;

    // The registers that will be compared ("x10", ...).
    std::set<std::string> chosenRegisters() const;
    QString registersText() const;          // "a0, a1" / "all registers (x1-x31)" / ...

    // Options for EquivalenceChecker / StepVerifier, with kitesPath resolved.
    EquivalenceChecker::Options checkOptions() const;
    QString resolvedKitesPath() const;      // kitesPath, or the auto-detected one ("" if none)

    // PassManager options for this processor (header not set).
    ::PassManager::Options passOptions() const;

    // Combo box entries: (readable label, key).
    static QVector<QPair<QString, QString>> processorChoices();   // with / without forwarding
    static QVector<QPair<QString, QString>> vmChoices();          // the Kites VMs
    static QString processorLabel(const QString& key);   // "5-stage pipeline with forwarding"
    static QString vmLabel(const QString& key);          // "5-stage with forwarding"
    static QString processorHint(const QString& key);    // one line: what it means for scheduling

    static AppSettings load();
    void save() const;
};

#endif
