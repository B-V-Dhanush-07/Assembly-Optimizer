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
#include <QStyle>
#include <QToolBar>
#include <QToolButton>

#include "DiffUtil.h"
#include "EditorPane.h"
#include "HelpDialog.h"
#include "SettingsDialog.h"
#include "PassPanel.h"
#include "Optimizer.h"
#include "../src/EquivalenceChecker.h"
#include "../src/StepVerifier.h"

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    settings_ = AppSettings::load();
    buildLayout();
    buildActions();
    passes_->setSettings(settings_);
    setWindowTitle(tr("RISC-V Assembly Optimizer"));
    resize(1400, 820);
    statusBar()->showMessage(tr("Ready."));
}


MainWindow::~MainWindow() = default;


//build's all 4 pane's and splitters
void MainWindow::buildLayout() {
    passes_ = new PassPanel;
    // the two code boxes get line numbers
    input_  = new EditorPane(tr("Input"), false,
                             tr("Open a RISC-V .s file (Ctrl+O) or paste assembly here."), true);
    output_ = new EditorPane(tr("Optimized output"), true,
                             tr("The optimized assembly appears here after you press Optimize."), true);
    log_    = new EditorPane(QString(), true, tr("What every pass changed appears here after Optimize."));
    check_  = new EditorPane(QString(), true,
                             tr("Press Optimize, then press Evaluate in the left column to check the result on Kites."));

    connect(passes_, &PassPanel::optimizeRequested, this, &MainWindow::optimize);
    connect(passes_, &PassPanel::evaluateRequested,     this, &MainWindow::evaluate);
    connect(passes_, &PassPanel::clearAllRequested,     this, &MainWindow::clearAll);
    connect(passes_, &PassPanel::settingsEdited,    this, &MainWindow::applySettings);
    connect(passes_, &PassPanel::settingsRequested, this, &MainWindow::openSettings);
    connect(input_,  &EditorPane::textEdited,       this, &MainWindow::inputEdited);
    // click a Changed / Moved marker in one box: show the matching line in the other box
    connect(input_,  &EditorPane::markClicked, output_, [this](int, int partner) { output_->revealLine(partner); });
    connect(output_, &EditorPane::markClicked, input_,  [this](int, int partner) { input_->revealLine(partner); });

    // buttons right above the boxes they act on
    QStyle* st = style();
    connect(input_->addHeaderButton(st->standardIcon(QStyle::SP_DialogOpenButton), tr("Load file"),
                                    tr("Open a .s file into the input box (Ctrl+O)")),
            &QToolButton::clicked, this, &MainWindow::openFile);
    connect(input_->addHeaderButton(st->standardIcon(QStyle::SP_DialogResetButton), tr("Clear"),
                                    tr("Empty the input box")),
            &QToolButton::clicked, this, [this] { input_->clear(); currentPath_.clear();
                                                  setWindowTitle(tr("RISC-V Assembly Optimizer")); });
    connect(output_->addHeaderButton(st->standardIcon(QStyle::SP_FileDialogDetailedView), tr("Copy output"),
                                     tr("Copy the optimized code to the clipboard (Ctrl+Shift+C)")),
            &QToolButton::clicked, this, &MainWindow::copyOutput);
    connect(output_->addHeaderButton(st->standardIcon(QStyle::SP_DialogSaveButton), tr("Save as..."),
                                     tr("Save the optimized code to a file (Ctrl+S)")),
            &QToolButton::clicked, this, &MainWindow::saveOutput);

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

// menu bar + toolbar
void MainWindow::buildActions() {
    QStyle* st = style();

    auto* openAct = new QAction(st->standardIcon(QStyle::SP_DialogOpenButton), tr("&Open..."), this);
    openAct->setShortcut(QKeySequence::Open);
    openAct->setToolTip(tr("Load a .s file (Ctrl+O)"));
    connect(openAct, &QAction::triggered, this, &MainWindow::openFile);

    auto* saveAct = new QAction(st->standardIcon(QStyle::SP_DialogSaveButton), tr("&Save output as..."), this);
    saveAct->setShortcut(QKeySequence::Save);
    saveAct->setIconText(tr("Save"));
    connect(saveAct, &QAction::triggered, this, &MainWindow::saveOutput);

    auto* copyAct = new QAction(st->standardIcon(QStyle::SP_FileDialogDetailedView), tr("&Copy output"), this);
    copyAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+C")));
    copyAct->setIconText(tr("Copy"));
    connect(copyAct, &QAction::triggered, this, &MainWindow::copyOutput);

    auto* quitAct = new QAction(tr("&Quit"), this);
    quitAct->setShortcut(QKeySequence::Quit);
    quitAct->setMenuRole(QAction::QuitRole);
    connect(quitAct, &QAction::triggered, this, &QWidget::close);

    auto* runAct = new QAction(st->standardIcon(QStyle::SP_MediaPlay), tr("&Optimize"), this);
    runAct->setShortcuts(QList<QKeySequence>() << QKeySequence(QStringLiteral("Ctrl+R"))
                                               << QKeySequence(Qt::Key_F5));
    runAct->setToolTip(tr("Run the ticked passes (Ctrl+R / F5)"));
    connect(runAct, &QAction::triggered, this, &MainWindow::optimize);

    auto* evalAct = new QAction(st->standardIcon(QStyle::SP_DialogApplyButton), tr("&Evaluate (Kites)"), this);
    evalAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
    evalAct->setToolTip(tr("Check the last Optimize result on the Kites simulator (Ctrl+E)"));
    connect(evalAct, &QAction::triggered, this, &MainWindow::evaluate);

    auto* clearAct = new QAction(st->standardIcon(QStyle::SP_DialogResetButton), tr("C&lear all"), this);
    clearAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+L")));
    clearAct->setToolTip(tr("Empty input, output, pass log and check result (Ctrl+Shift+L)"));
    connect(clearAct, &QAction::triggered, this, &MainWindow::clearAll);

    auto* settingsAct = new QAction(st->standardIcon(QStyle::SP_FileDialogContentsView), tr("&Settings..."), this);
    settingsAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    settingsAct->setMenuRole(QAction::PreferencesRole);
    settingsAct->setToolTip(tr("Equivalence check, registers, kites-cli path (Ctrl+,)"));
    connect(settingsAct, &QAction::triggered, this, [this] { openSettings(false); });

    auto* regsAct = new QAction(tr("Choose &registers to compare..."), this);
    connect(regsAct, &QAction::triggered, this, [this] { openSettings(true); });

    auto* helpAct = new QAction(st->standardIcon(QStyle::SP_DialogHelpButton), tr("&Help"), this);
    helpAct->setShortcut(QKeySequence::HelpContents);
    helpAct->setToolTip(tr("Quick start, passes, shortcuts (F1)"));
    connect(helpAct, &QAction::triggered, this, &MainWindow::openHelp);

    auto* aboutAct = new QAction(tr("&About"), this);
    aboutAct->setMenuRole(QAction::AboutRole);
    connect(aboutAct, &QAction::triggered, this, &MainWindow::about);

    QMenu* fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(openAct);
    fileMenu->addAction(saveAct);
    fileMenu->addAction(copyAct);
    fileMenu->addAction(clearAct);
    fileMenu->addSeparator();
    fileMenu->addAction(quitAct);

    QMenu* runMenu = menuBar()->addMenu(tr("&Run"));
    runMenu->addAction(runAct);
    runMenu->addAction(evalAct);

    QMenu* settingsMenu = menuBar()->addMenu(tr("&Settings"));
    settingsMenu->addAction(settingsAct);
    settingsMenu->addAction(regsAct);

    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(helpAct);
    helpMenu->addSeparator();
    helpMenu->addAction(aboutAct);

    QToolBar* bar = addToolBar(tr("Main"));
    bar->setObjectName(QStringLiteral("mainToolbar"));
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->setIconSize(QSize(18, 18));
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addAction(openAct);
    bar->addAction(runAct);
    bar->addAction(evalAct);
    bar->addSeparator();
    bar->addAction(saveAct);
    bar->addAction(copyAct);
    bar->addAction(clearAct);
    auto* spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(spacer);
    bar->addAction(settingsAct);
    bar->addAction(helpAct);
}

void MainWindow::applySettings(const AppSettings& settings) {
    settings_ = settings;
    settings_.save();
    passes_->setSettings(settings_);
    if (settingsDialog_) settingsDialog_->setSettings(settings_);
    if (checking_) statusBar()->showMessage(tr("Settings saved - they apply to the next run."), 4000);
}

void MainWindow::openSettings(bool registersPage) {
    if (!settingsDialog_) {
        settingsDialog_ = new SettingsDialog(this);
        connect(settingsDialog_, &SettingsDialog::changed, this, &MainWindow::applySettings);
    }
    settingsDialog_->setSettings(settings_);
    if (registersPage) settingsDialog_->showRegistersPage();
    settingsDialog_->show();
    settingsDialog_->raise();
    settingsDialog_->activateWindow();
}

void MainWindow::clearAll() {
    if (checking_) {
        statusBar()->showMessage(tr("Evaluation is running - wait for it to finish, then Clear all."));
        return;
    }
    if (!input_->text().isEmpty() || !output_->text().isEmpty()) {
        const auto answer = QMessageBox::question(this, tr("Clear all"),
            tr("Clear the input, the optimized output, the pass log and the equivalence result?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) return;
    }
    input_->clear();      // also fires inputEdited(), which bumps the edit revision
    output_->clear();
    log_->clear();
    check_->clear();
    passes_->setCheckResult(QString());
    passes_->setSummary(QString());
    haveResult_ = false;
    lastOriginal_.clear();
    lastOptimized_.clear();
    lastPasses_.clear();
    passes_->setEvaluateEnabled(false);
    ++editRevision_;
    currentPath_.clear();
    setWindowTitle(tr("RISC-V Assembly Optimizer"));
    statusBar()->showMessage(tr("Cleared."));
}

void MainWindow::openHelp() {
    if (!helpDialog_) helpDialog_ = new HelpDialog(this);
    helpDialog_->show();
    helpDialog_->raise();
    helpDialog_->activateWindow();
}

void MainWindow::about() {
    QMessageBox::about(this, tr("About"),
        tr("<h3>RISC-V Assembly Optimizer</h3>"
           "<p>Optimizes RISC-V assembly with classic compiler passes (constant propagation, copy "
           "propagation, common subexpressions, dead code, loop-invariant motion, unrolling, "
           "scheduling, ...) and checks the result on the Kites simulator.</p>"
           "<p>Built with Qt %1.</p>").arg(QString::fromLatin1(qVersion())));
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
    haveResult_ = false;
    passes_->setEvaluateEnabled(false);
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
    output_->clearHighlights();   // the markers point at lines of the old input
    check_->clear();
    passes_->setCheckResult(QString());
    passes_->setEvaluateEnabled(false);   // the output no longer belongs to this input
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
    haveResult_ = false;
    passes_->setEvaluateEnabled(false);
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
    const Optimizer::Result result = Optimizer::run(inPath.toStdString(), outPath.toStdString(), chosen,
                                                    settings_.processor.toStdString());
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
        input_->showChanges(diff.input, true);
        output_->showChanges(diff.output, false);
    } else {
        input_->clearHighlights();
        output_->clearHighlights();
    }

    //summary of changed instructions mentioned in left column
    const int before = DiffUtil::countInstructions(text);
    const int after  = DiffUtil::countInstructions(outText);
    QString lines = diff.skipped ? tr("too large to compare") : DiffUtil::summary(diff);
    if (lines.isEmpty()) lines = tr("no change");
    passes_->setSummary(tr("<b>Instructions:</b> %1 &rarr; %2 (%3%4)<br><b>Lines:</b> %5")
                            .arg(before).arg(after)
                            .arg(after - before > 0 ? QStringLiteral("+") : QString())
                            .arg(after - before)
                            .arg(lines.toHtmlEscaped()));

    // remember this pair: the Evaluate button checks exactly it, whenever it is pressed
    lastOriginal_   = text;
    lastOptimized_  = outText;
    lastPasses_     = chosen;
    lastPassOptions_ = settings_.passOptions();   // the per-pass check must re-run the same way
    resultRevision_ = editRevision_;
    haveResult_     = true;
    passes_->setEvaluateEnabled(true);
    passes_->setCheckResult(QString());
    statusBar()->showMessage(tr("Done - %1 pass(es) run for %2. Press Evaluate to check it on Kites.")
                                 .arg(static_cast<int>(chosen.size()))
                                 .arg(AppSettings::processorLabel(settings_.processor)));
}

// The Evaluate button: runs the Kites check only now, on the result of the last Optimize.
void MainWindow::evaluate() {
    if (checking_) {
        statusBar()->showMessage(tr("An evaluation is already running."));
        return;
    }
    if (!haveResult_ || lastOptimized_.isEmpty()) {
        statusBar()->showMessage(tr("Nothing to evaluate - press Optimize first."));
        return;
    }
    if (resultRevision_ != editRevision_) {
        statusBar()->showMessage(tr("Input changed since the last Optimize - press Optimize again, then Evaluate."));
        return;
    }
    startEquivalenceCheck();
}

void MainWindow::startEquivalenceCheck() {
    if (checking_) return;

    // Private copies of the pair being evaluated, written when Evaluate is pressed.
    checkDir_ = std::make_unique<QTemporaryDir>();
    if (!checkDir_->isValid()) {
        check_->setText(tr("Could not check: failed to create verification temporary directory."));
        passes_->setCheckResult(tr("Could not check"));
        return;
    }
    const QString a = checkDir_->filePath(QStringLiteral("original.s"));
    const QString b = checkDir_->filePath(QStringLiteral("optimized.s"));
    auto writeFile = [](const QString& path, const QString& text) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
        f.write(text.toUtf8());
        return true;
    };
    if (!writeFile(a, lastOriginal_) || !writeFile(b, lastOptimized_)) {
        check_->setText(tr("Could not check: failed to write assembly files for Kites."));
        passes_->setCheckResult(tr("Could not check"));
        checkDir_.reset();
        return;
    }
    const std::set<std::string> passes = lastPasses_;
    const ::PassManager::Options passOptions = lastPassOptions_;
    checkRevision_ = editRevision_;

    // a copy: changing the settings while this check runs only affects the next one
    const EquivalenceChecker::Options options = settings_.checkOptions();

    checking_ = true;
    passes_->setChecking(true);
    const bool eachPass = settings_.eachPass && !passes.empty();
    check_->setText((eachPass ? tr("Checking every pass on Kites (%1), comparing %2...")
                              : tr("Checking equivalence on Kites (%1), comparing %2..."))
                        .arg(AppSettings::vmLabel(settings_.vm), settings_.registersText()));
    tabs_->setCurrentWidget(check_);
    statusBar()->showMessage(tr("Checking equivalence on Kites..."));

    auto outcome = std::make_shared<CheckOutcome>();
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    const std::string original = a.toStdString(), optimized = b.toStdString();
    const std::string stepwiseOut = checkDir_->filePath(QStringLiteral("stepwise.s")).toStdString();
    QThread* thread = QThread::create([outcome, original, optimized, stepwiseOut, options, passes, passOptions, eachPass] {
        if (eachPass) {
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