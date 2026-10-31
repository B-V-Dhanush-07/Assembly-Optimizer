#ifndef GUI_MAINWINDOW_H
#define GUI_MAINWINDOW_H

// The main window: puts the parts together (PassPanel, EditorPane x3), owns the menu and
// toolbar, and runs Optimizer::run() when asked. Layout details live in the part classes.

#include <QMainWindow>
#include <QString>

class EditorPane;
class PassPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    bool loadFile(const QString& path);

private slots:
    void openFile();
    void saveOutput();
    void copyOutput();
    void optimize();
    void inputEdited();

private:
    void buildLayout();
    void buildActions();

    PassPanel*  passes_ = nullptr;   // left column
    EditorPane* input_  = nullptr;   // assembly you edit
    EditorPane* output_ = nullptr;   // optimized assembly
    EditorPane* log_    = nullptr;   // what each pass did

    QString currentPath_;
};

#endif