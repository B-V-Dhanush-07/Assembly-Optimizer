#include <QApplication>
#include <QStringList>

#include "MainWindow.h"

namespace {
// Light touch on top of the platform style. Only palette() colours, so dark mode still works.
const char* kStyle = R"(
QToolBar#mainToolbar {
    spacing: 4px;
    padding: 4px 8px;
    border: none;
    border-bottom: 1px solid palette(mid);
}
QToolBar#mainToolbar QToolButton {
    padding: 4px 10px;
    border-radius: 6px;
}
QToolBar#mainToolbar QToolButton:hover   { background: palette(midlight); }
QToolBar#mainToolbar QToolButton:pressed { background: palette(mid); }

QFrame#paneHeader {
    border: 1px solid palette(mid);
    border-bottom: none;
    border-top-left-radius: 6px;
    border-top-right-radius: 6px;
    background: palette(button);
}
QLabel#paneTitle { font-weight: 600; }
QLabel#paneInfo, QLabel#hint { color: palette(placeholder-text); }
QFrame#paneHeader QToolButton { padding: 2px 6px; border-radius: 4px; }
QFrame#paneHeader QToolButton:hover { background: palette(midlight); }

QGroupBox {
    font-weight: 600;
    border: 1px solid palette(mid);
    border-radius: 8px;
    margin-top: 14px;
    padding: 8px 6px 6px 6px;
}
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }
QGroupBox QCheckBox, QGroupBox QLabel, QGroupBox QPushButton, QGroupBox QComboBox { font-weight: normal; }

QPushButton#primary {
    background: palette(highlight);
    color: palette(highlighted-text);
    border: none;
    border-radius: 8px;
    font-weight: 600;
    font-size: 14px;
    padding: 6px 12px;
}
QPushButton#primary:hover    { background: palette(link); }
QPushButton#primary:disabled { background: palette(mid); }

QFrame#statTile {
    border: 1px solid palette(mid);
    border-radius: 8px;
    background: palette(base);
}
QLabel#statValue { font-size: 18px; font-weight: 600; }

QSplitter::handle { background: transparent; }
QSplitter::handle:horizontal { width: 6px; }
QSplitter::handle:vertical   { height: 6px; }
)";
}

// asmopt-gui [file.s]
int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Assembly Optimizer"));
    app.setOrganizationName(QStringLiteral("asmopt"));   // where QSettings keeps the settings
    app.setStyleSheet(QString::fromLatin1(kStyle));

    MainWindow window;
    window.show();

    const QStringList args = app.arguments();
    if (args.size() > 1) window.loadFile(args.at(1));

    return app.exec();
}
