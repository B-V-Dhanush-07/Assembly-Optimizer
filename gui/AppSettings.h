#ifndef GUI_APPSETTINGS_H
#define GUI_APPSETTINGS_H

// Everything the user can set for the equivalence check, kept in one struct so the left
// panel, the Settings dialog and the check thread all read the same values.
// Saved with QSettings, so the choices survive a restart.

#include <QString>
#include <set>
#include <string>

#include "../src/EquivalenceChecker.h"

struct AppSettings {
    enum class Registers { Return, All, Custom };

    bool      checkEquivalence = false;   // run Kites after Optimize
    bool      eachPass         = false;   // ... after every pass
    QString   vm               = QStringLiteral("rvss");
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

    static AppSettings load();
    void save() const;
};

#endif
