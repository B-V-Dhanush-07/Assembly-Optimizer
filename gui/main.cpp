#include <QApplication>
#include <QStringList>

#include "MainWindow.h"

// asmopt-gui [file.s]
int main(int argc, char* argv[]) {

    //initialises application framework
    QApplication app(argc, argv);
    
    app.setApplicationName(QStringLiteral("Assembly Optimizer"));

    MainWindow window;
    window.show();

    const QStringList args = app.arguments();
    if (args.size() > 1) window.loadFile(args.at(1));

    return app.exec();
}