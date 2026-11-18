#include "MainWindow.h"

#include <algorithm>
#include <memory>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QList>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QToolBar>

#include "DiffUtil.h"
#include "EditorPane.h"
#include "PassPanel.h"
#include "Optimizer.h"
#include "../src/EquivalenceChecker.h"
#include "../src/StepVerifier.h"

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    buildLayout();
    buildActions();
    setWindowTitle(tr("RISC-V Assembly Optimizer"));
    resize(1400, 820);
    statusBar()->showMessage(tr("Ready."));
}


MainWindow::~MainWindow() = default;


//build's all 4 pane's and splitters
void MainWindow::buildLayout() {
    passes_ = new PassPanel;
    input_  = new EditorPane(tr("Input"), false,
                             tr("Open a RISC-V .s file (Ctrl+O) or paste assembly here."));
    output_ = new EditorPane(tr("Optimized output"), true,
                             tr("The optimized assembly appears here after you press Optimize."));
    log_    = new EditorPane(tr("Pass log"), true, QString());
    check_  = new EditorPane(tr("Equivalence check (Kites)"), true,
                             tr("Tick \"Check equivalence with Kites\" and press Optimize."));

    connect(passes_, &PassPanel::optimizeRequested, this, &MainWindow::optimize);
    connect(input_,  &EditorPane::textEdited,       this, &MainWindow::inputEdited);

    //splitter b/w input and output panes
    auto* editors = new QSplitter(Qt::Horizontal);
    editors->addWidget(input_);
    editors->addWidget(output_);

    //splitter b/w input,output panes and pass log panes
    auto* vertical = new QSplitter(Qt::Vertical);
    vertical->addWidget(editors);
    tabs_ = new QTabWidget;
    tabs_->addTab(log_,    tr("Pass log"));
    tabs_->addTab(check_,  tr("Equivalence check"));
    vertical->addWidget(tabs_);
    vertical->setStretchFactor(0, 4);
    vertical->setStretchFactor(1, 1);

    // splitter for left column and remaining part
    auto* outer = new QSplitter(Qt::Horizontal);
    outer->addWidget(passes_);
    outer->addWidget(vertical);
    outer->setStretchFactor(0, 0);   //the column keeps its size when the window is resized
    outer->setStretchFactor(1, 1);
    outer->setSizes(QList<int>() << 330 << 1100);
    outer->setChildrenCollapsible(false);
    setCentralWidget(outer);
}

//build's top bar
void MainWindow::buildActions() {
    auto* openAct = new QAction(tr("&Select File..."), this);
    openAct->setShortcut(QKeySequence::Open);
    connect(openAct, &QAction::triggered, this, &MainWindow::openFile);

    auto* saveAct = new QAction(tr("&Save output as..."), this);
    saveAct->setShortcut(QKeySequence::Save);
    connect(saveAct, &QAction::triggered, this, &MainWindow::saveOutput);

    auto* copyAct = new QAction(tr("&Copy output"), this);
    connect(copyAct, &QAction::triggered, this, &MainWindow::copyOutput);

    auto* quitAct = new QAction(tr("&Quit"), this);
    quitAct->setShortcut(QKeySequence::Quit);
    connect(quitAct, &QAction::triggered, this, &QWidget::close);

    auto* runAct = new QAction(tr("&Optimize"), this);
    runAct->setShortcuts(QList<QKeySequence>() << QKeySequence(QStringLiteral("Ctrl+R"))
                                               << QKeySequence(Qt::Key_F5));
    connect(runAct, &QAction::triggered, this, &MainWindow::optimize);

    // QMenu* fileMenu = menuBar()->addMenu(tr("&File"));
    // fileMenu->addAction(openAct);
    // fileMenu->addAction(saveAct);
    // fileMenu->addAction(copyAct);
    // fileMenu->addSeparator();
    // fileMenu->addAction(quitAct);

    // QMenu* runMenu = menuBar()->addMenu(tr("&Run"));
    // runMenu->addAction(runAct);

    QToolBar* bar = addToolBar(tr("Main"));
    bar->setMovable(false);
    bar->addAction(openAct);
    bar->addAction(runAct);
    bar->addAction(saveAct);
    bar->addAction(copyAct);
    bar->addAction(quitAct);
}

// file handling

bool MainWindow::loadFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Open"), tr("Could not open %1:\n%2").arg(path, file.errorString()));
        return false;
    }
    input_->setText(QString::fromUtf8(file.readAll()));
    output_->clear();
    log_->clear();
    check_->clear();
    passes_->setCheckResult(QString());
    passes_->setSummary(QString());
    ++editRevision_;
    currentPath_ = path;
    setWindowTitle(tr("RISC-V Assembly Optimizer - %1").arg(QFileInfo(path).fileName()));
    statusBar()->showMessage(tr("Loaded %1").arg(path));
    return true;
}

void MainWindow::openFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open assembly file"), currentPath_,
        tr("RISC-V assembly (*.s *.S *.asm);;All files (*)"));
    if (!path.isEmpty()) loadFile(path);
}

void MainWindow::saveOutput() {
    if (output_->text().isEmpty()) {
        statusBar()->showMessage(tr("Nothing to save yet - run the optimizer first."));
        return;
    }
    QString suggestion = QStringLiteral("out.s");
    if (!currentPath_.isEmpty()) {
        const QFileInfo info(currentPath_);
        suggestion = info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral("_opt.s");
    }
    const QString path = QFileDialog::getSaveFileName(this, tr("Save optimized assembly"), suggestion,
                                                      tr("RISC-V assembly (*.s);;All files (*)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, tr("Save"), tr("Could not write %1:\n%2").arg(path, file.errorString()));
        return;
    }
    file.write(output_->text().toUtf8());
    statusBar()->showMessage(tr("Saved %1").arg(path));
}

void MainWindow::copyOutput() {
    QApplication::clipboard()->setText(output_->text());
    statusBar()->showMessage(tr("Output copied to the clipboard."));
}

//old highlights remove when input changed
void MainWindow::inputEdited() {
    ++editRevision_;
    input_->clearHighlights();
    check_->clear();
    passes_->setCheckResult(QString());
    if (!output_->text().isEmpty()) {
        statusBar()->showMessage(tr("Input changed - press Optimize to refresh the output."));
    }
}


//optimising the code 
void MainWindow::optimize() {
    // The toolbar shortcut can still invoke this while a verification thread is active.
    // Never overwrite the displayed code while its previous check is in flight.
    if (checking_) {
        statusBar()->showMessage(tr("Equivalence check is in progress; run Optimize again when it finishes."));
        return;
    }
    check_->clear();
    passes_->setCheckResult(QString());
    QString text = input_->text();
    if (text.trimmed().isEmpty()) {
        statusBar()->showMessage(tr("Nothing to optimize - open a file or paste assembly first."));
        return;
    }
    if (!text.endsWith(QLatin1Char('\n'))) text += QLatin1Char('\n');

    // The optimizer reads and writes files, so go through a private temp directory.
    QTemporaryDir dir;
    if (!dir.isValid()) {
        QMessageBox::critical(this, tr("Optimize"), tr("Could not create a temporary directory."));
        return;
    }
    const QString inPath  = dir.filePath(QStringLiteral("input.s"));
    const QString outPath = dir.filePath(QStringLiteral("output.s"));
    //paste the text in input pane into the input.s in temp dir
    {
        QFile f(inPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QMessageBox::critical(this, tr("Optimize"), tr("Could not write a temporary file."));
            return;
        }
        f.write(text.toUtf8());
    }


    const std::set<std::string> chosen = passes_->chosenPasses();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const Optimizer::Result result = Optimizer::run(inPath.toStdString(), outPath.toStdString(), chosen);
    QApplication::restoreOverrideCursor();

    //set log
    log_->setText(result.log.empty() ? tr("(the passes reported no changes)") : QString::fromUtf8(result.log.c_str()));

    if (!result.ok) {
        const QString error = QString::fromUtf8(result.error.c_str());
        output_->clear();
        passes_->setSummary(QStringLiteral("<span style='color:#d03c3c'><b>%1</b></span>").arg(tr("Failed")));
        statusBar()->showMessage(tr("Optimizer error: %1").arg(error));
        QMessageBox::warning(this, tr("Optimizer error"), error);
        return;
    }

    QFile outFile(outPath);
    if (!outFile.open(QIODevice::ReadOnly)) {
        QMessageBox::critical(this, tr("Optimize"), tr("Could not read the optimizer output."));
        return;
    }
    const QString outText = QString::fromUtf8(outFile.readAll());
    output_->setText(outText);

    //highlight what changed
    const QStringList inLines = text.split(QLatin1Char('\n'));
    QStringList outLines = outText.split(QLatin1Char('\n'));
    int offset = 0;
    if (!outLines.isEmpty() && outLines.first().startsWith(QLatin1String("# Optimized by"))) {
        outLines.removeFirst();   // the header the optimizer adds is not a "change"
        offset = 1;
    }

    //finding the different lines
    const DiffUtil::Diff diff = DiffUtil::diffLines(inLines, outLines, offset);
    if (!diff.skipped) {
        input_->highlightLines(diff.onlyInA, QColor(220, 60, 60, 70));
        output_->highlightLines(diff.onlyInB, QColor(50, 170, 80, 70));
    } else {
        input_->clearHighlights();
        output_->clearHighlights();
    }

    //summary of changed instructions mentioned in left column
    const int before = DiffUtil::countInstructions(text);
    const int after  = DiffUtil::countInstructions(outText);
    passes_->setSummary(tr("<b>Instructions:</b> %1 &rarr; %2 (%3%4)")
                            .arg(before).arg(after)
                            .arg(after - before > 0 ? QStringLiteral("+") : QString())
                            .arg(after - before));
    statusBar()->showMessage(tr("Done - %1 pass(es) run.").arg(static_cast<int>(chosen.size())));
    if (passes_->evaluateChecked()) startEquivalenceCheck(inPath, outPath, chosen);
    else passes_->setCheckResult(QString());
}

void MainWindow::startEquivalenceCheck(const QString& inPath, const QString& outPath,
                                       const std::set<std::string>& passes) {
    if (checking_) return;

    // The optimize() temp dir is deleted when optimize() returns: keep our own copies.
    checkDir_ = std::make_unique<QTemporaryDir>();
    if (!checkDir_->isValid()) {
        check_->setText(tr("Could not check: failed to create verification temporary directory."));
        passes_->setCheckResult(tr("Could not check"));
        return;
    }
    const QString a = checkDir_->filePath(QStringLiteral("original.s"));
    const QString b = checkDir_->filePath(QStringLiteral("optimized.s"));
    if (!QFile::copy(inPath, a) || !QFile::copy(outPath, b)) {
        check_->setText(tr("Could not check: failed to copy assembly files for Kites."));
        passes_->setCheckResult(tr("Could not check"));
        checkDir_.reset();
        return;
    }
    checkRevision_ = editRevision_;

    EquivalenceChecker::Options options;
    options.kitesPath = passes_->kitesPath().toStdString();
    options.vm        = passes_->kitesVm().toStdString();

    checking_ = true;
    passes_->setChecking(true);
    const bool eachPass = passes_->eachPassChecked() && !passes.empty();
    check_->setText((eachPass ? tr("Checking every pass on Kites (%1)...") : tr("Checking equivalence on Kites (%1)..."))
                        .arg(passes_->kitesVm()));
    tabs_->setCurrentWidget(check_);
    statusBar()->showMessage(tr("Checking equivalence on Kites..."));

    auto outcome = std::make_shared<CheckOutcome>();
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    const std::string original = a.toStdString(), optimized = b.toStdString();
    const std::string stepwiseOut = checkDir_->filePath(QStringLiteral("stepwise.s")).toStdString();
    QThread* thread = QThread::create([outcome, original, optimized, stepwiseOut, options, passes, eachPass] {
        if (eachPass) {
            ::PassManager::Options passOptions;
            const StepVerifier::Result r = StepVerifier::run(original, stepwiseOut, passes, passOptions, options);
            outcome->ran = r.ran && r.error.empty();
            outcome->equivalent = r.equivalent;
            outcome->text = QString::fromStdString(r.toText());
            if (!outcome->ran)         outcome->summary = QString::fromStdString(
                                               r.error.empty() ? r.failure.summary : r.error);
            else if (r.equivalent)      outcome->summary = QStringLiteral("Equivalent after every pass");
            else if (!r.steps.empty())  outcome->summary = QStringLiteral("NOT equivalent after pass '%1' (round %2)")
                                                               .arg(QString::fromStdString(r.steps.back().pass))
                                                               .arg(r.steps.back().round);
            else                        outcome->summary = QString::fromStdString(r.error);
        } else {
            const EquivalenceChecker::Report report = EquivalenceChecker::check(original, optimized, options);
            outcome->ran = report.ran;
            outcome->equivalent = report.equivalent;
            outcome->text = QString::fromStdString(report.toText());
            outcome->summary = QString::fromStdString(report.summary);
        }
    });
    connect(thread, &QThread::finished, this, [this, thread, outcome, clock] {
        thread->deleteLater();
        // keep the animation on screen for at least a second so it does not just flicker
        const int wait = std::max<qint64>(0, 1000 - clock->elapsed());
        QTimer::singleShot(wait, this, [this, outcome] { showCheckResult(*outcome); });
    });
    thread->start();
}

void MainWindow::showCheckResult(const CheckOutcome& report) {
    checking_ = false;
    passes_->setChecking(false);
    checkDir_.reset();
    if (checkRevision_ != editRevision_) {
        check_->setText(tr("Input changed while the Kites check was running. "
                           "The old result is stale; press Optimize to check the current input."));
        passes_->setCheckResult(tr("Input changed - recheck required"));
        statusBar()->showMessage(tr("Verification result is stale; optimize the current input again."));
        return;
    }
    check_->setText(report.text);

    QString badge;
    if (!report.ran)            badge = tr("<span style='color:#c08000'><b>? Could not check</b></span>");
    else if (report.equivalent) badge = tr("<span style='color:#2e9a46'><b>&#10003; Equivalent</b></span> (Kites)");
    else                        badge = tr("<span style='color:#d03c3c'><b>&#10007; NOT equivalent</b></span> - see the tab");
    passes_->setCheckResult(badge);
    statusBar()->showMessage(report.summary);
}