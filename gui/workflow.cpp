// Phase 10 - first complete workflow.
//
// Open, Save Snapshot, Step, run count, Stop and Refine are ordinary Evolver
// commands submitted through the same executor the console uses, so a button
// press and a typed line are indistinguishable to the engine and both appear in
// History with the exact command that was sent (GUI_PLAN.md section 3, rule 1).
// Nothing here computes a model value: energy, counts and the volume residual
// come from the engine's published snapshot (D-008).
#include "shell.h"
#include "refreshprobe.h"
#include "tutorial/player.h"
#include "workspacechrome.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/programrunner.h"
#include "actions.h"
#include "engine.h"
#include "install.h"
#include "authoring/sourceimport.h"
#include "theme.h"
#include "fluid/datafiledoc.h"
#include "fluid/datafilescene.h"
#include <QProgressBar>
#include <QClipboard>
#include <QGuiApplication>
#include <QScrollBar>
#include <QAction>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSettings>
#include <QSpinBox>
#include <QTabBar>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <cmath>

namespace {
const int recentLimit=8;
QSettings workflowSettings() { return QSettings("SurfaceEvolver","evolver-gui"); }
// A viewport camera commit: view_matrix assignments sent from the Camera origin.
bool isCameraCommit(const QString &command,const QString &origin)
{
    return origin=="Camera" && command.startsWith("view_matrix[");
}
}

void Shell::buildWorkflow()
{
    auto fileMenu=menuBar()->actions().first()->menu();
    auto exitAction=fileMenu->actions().isEmpty()?nullptr:fileMenu->actions().first();
    auto insert=[&](QAction *action) {
        if(exitAction) fileMenu->insertAction(exitAction,action);
        else fileMenu->addAction(action);
        return action;
    };

    auto openAction=new QAction("&Open model...",this);
    openAction->setObjectName("openModelAction");
    openAction->setShortcut(QKeySequence::Open);
    openAction->setToolTip("Load an Evolver datafile through the engine");
    connect(openAction,&QAction::triggered,this,[this] {
        const auto path=QFileDialog::getOpenFileName(this,"Load Evolver model",
            Install::openDirectory(QDir::currentPath()),"Evolver datafiles (*.fe);;All files (*)");
        if(!path.isEmpty()) openSharedDatafile(path,"Open");
    });
    insert(openAction);

    recentMenu=new QMenu("Open &recent",this);
    recentMenu->setObjectName("recentModelsMenu");
    // Rebuilt as it opens, so a file deleted since the list last changed is
    // already marked missing.
    connect(recentMenu,&QMenu::aboutToShow,this,&Shell::rebuildRecent);
    insert(recentMenu->menuAction());

    auto saveAction=new QAction("&Save snapshot...",this);
    saveAction->setObjectName("saveSnapshotAction");
    saveAction->setShortcut(QKeySequence::Save);
    saveAction->setToolTip("Write the live surface as an Evolver datafile (dump)");
    connect(saveAction,&QAction::triggered,this,[this] {
        const auto suggestion=lastSnapshotPath.isEmpty()?
            QDir(QDir::currentPath()).filePath("snapshot.dmp"):lastSnapshotPath;
        const auto path=QFileDialog::getSaveFileName(this,"Save surface snapshot",
            suggestion,"Evolver datafiles (*.fe *.dmp);;All files (*)");
        if(!path.isEmpty()) saveSnapshot(path);
    });
    insert(saveAction);
    insert(new QAction(this))->setSeparator(true);

    auto bar=addToolBar("Workflow");
    bar->setObjectName("workflow");
    // The model's work leads the row; the window and engine housekeeping of
    // the Workspace toolbar follows it, right-aligned (the chrome block in shell.cpp).
    if(auto workspace=findChild<QToolBar *>("workspace")) insertToolBar(workspace,bar);
    bar->addAction(openAction);
    bar->addAction(saveAction);
    bar->addSeparator();

    auto stepAction=bar->addAction("Step");
    stepAction->setObjectName("stepAction");
    // Phase 22: the core workflow without the mouse.
    stepAction->setShortcut(QKeySequence(Qt::Key_F10));
    stepAction->setToolTip("One iteration through the shared action registry (F10)");
    connect(stepAction,&QAction::triggered,this,[this] {
        runAction("evolve.go",{{"count","1"}},"Step");
    });

    runCount=new QSpinBox(bar);
    runCount->setAlignment(Qt::AlignRight);
    runCount->setObjectName("runCount");
    runCount->setRange(1,100000);
    runCount->setValue(10);
    runCount->setAccessibleName("Iterations to run");
    runCount->setToolTip("Iteration count used by Run");
    auto countLabel=new QLabel(" Run &count ",bar);
    countLabel->setObjectName("runCountLabel");
    countLabel->setBuddy(runCount);
    bar->addWidget(countLabel);
    bar->addWidget(runCount);

    auto runAction=bar->addAction("Run");
    runAction->setObjectName("runAction");
    runAction->setShortcut(QKeySequence(Qt::Key_F5));
    runAction->setToolTip("Runs the registry action \"Run iterations\" with the "
                          "count beside it (F5)");
    connect(runAction,&QAction::triggered,this,[this] {
        // The spin box is the registry's `count` parameter, validated by the
        // same schema the generated form uses.
        this->runAction("evolve.go",
            {{"count",QString::number(runCount->value())}},"Run");
    });

    stopAction=bar->addAction("Stop");
    stopAction->setObjectName("stopAction");
    stopAction->setShortcut(QKeySequence(Qt::SHIFT|Qt::Key_F5));
    stopAction->setToolTip("Request a safe stop of the running engine command (Shift+F5)");
    connect(stopAction,&QAction::triggered,this,[this] { requestStop(); });

    forceAction=bar->addAction("Force terminate");
    forceAction->setObjectName("forceTerminateAction");
    forceAction->setToolTip("Recovery only, ten seconds after a Stop that has not completed");
    connect(forceAction,&QAction::triggered,this,[this] {
        if(!engine || !engine->forceTerminate()) transcript->appendPlainText(
            "[Force terminate is available 10 seconds after a pending Stop]");
    });

    bar->addSeparator();
    auto refineAction=bar->addAction("Refine");
    refineAction->setObjectName("refineAction");
    refineAction->setShortcut(QKeySequence("Ctrl+R"));
    refineAction->setToolTip("Subdivide the whole mesh through the shared action "
                             "registry (Ctrl+R)");
    connect(refineAction,&QAction::triggered,this,[this] {
        this->runAction("mesh.refine",QMap<QString,QString>(),"Refine");
    });

    // Held together while the engine is busy or waiting for a prompt answer, so
    // a model action can never become an accidental reply (plan rule 3).
    modelActions={openAction,saveAction,stepAction,runAction,refineAction,
                  recentMenu->menuAction()};

    historyList=new QListWidget;
    historyList->setObjectName("historyList");
    historyList->setAccessibleName("Command history");
    historyList->setAlternatingRowColors(true);
    historyList->setToolTip("Every command this session sent to the engine, with its outcome");
    // V13: several rows can be chosen for the Program dock's history import.
    historyList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    // Double-clicking replays the recorded command through the same dispatcher.
    connect(historyList,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem *item) {
        const auto command=item->data(Qt::UserRole).toString();
        if(!command.isEmpty()) dispatch(command,"History");
    });
    // Right-click: the double-click replay, and copying the exact commands.
    historyList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(historyList,&QWidget::customContextMenuRequested,this,[this](const QPoint &at) {
        QStringList commands;
        for(int row=0;row<historyList->count();++row)
            if(historyList->item(row)->isSelected())
                commands<<historyList->item(row)->data(Qt::UserRole).toString();
        if(commands.isEmpty())
            if(auto *item=historyList->itemAt(at)) commands<<item->data(Qt::UserRole).toString();
        commands.removeAll(QString());
        auto *menu=new QMenu(historyList);
        menu->setObjectName("historyContextMenu");
        menu->setAttribute(Qt::WA_DeleteOnClose);
        auto *again=menu->addAction("&Run again",this,[this,command=commands.value(0)] {
            if(!command.isEmpty()) dispatch(command,"History");
        });
        again->setObjectName("historyRunAgain");
        again->setEnabled(commands.size()==1 && engine && engine->ready && !engine->busy() &&
                          engine->inputContext().isEmpty());
        again->setToolTip("Sends this command again, as a double-click does");
        auto *copy=menu->addAction(commands.size()>1?"&Copy commands":"&Copy command",this,[commands] {
            QGuiApplication::clipboard()->setText(commands.join("\n"));
        });
        copy->setObjectName("historyCopy");
        copy->setEnabled(!commands.isEmpty());
        menu->popup(historyList->viewport()->mapToGlobal(at));
    });
    // QA-022: the list scrolls, so a short window (911x512 at 150%) may give
    // it less than a scroll area's default minimum height.
    historyList->setMinimumHeight(historyList->fontMetrics().lineSpacing()+2*historyList->frameWidth()+4);
    historyDock=new QDockWidget("History",this);
    historyDock->setObjectName("history");
    historyDock->setWidget(historyList);
    addDockWidget(Qt::BottomDockWidgetArea,historyDock);
    tabifyDockWidget(consoleDock,historyDock);
    consoleDock->raise();
    for(auto action : menuBar()->actions())
        if(action->menu() && action->text()=="&Window")
            action->menu()->insertAction(action->menu()->actions().value(3),
                                         historyDock->toggleViewAction());

    stateLabel=new QLabel("Engine starting");
    stateLabel->setObjectName("workflowState");
    appliedModelLabel=new QLabel;
    appliedModelLabel->setObjectName("appliedModelLabel");
    designLifecycleChip=new QLabel;
    designLifecycleChip->setObjectName("designLifecycleChip");
    energyLabel=new QLabel("Energy -");
    energyLabel->setObjectName("workflowEnergy");
    residualLabel=new QLabel("Volume residual -");
    residualLabel->setObjectName("workflowResidual");
    countsLabel=new QLabel("V/E/F -");
    countsLabel->setObjectName("workflowCounts");
    for(auto label : {stateLabel,appliedModelLabel,designLifecycleChip,energyLabel,residualLabel,countsLabel}) {
        label->setProperty("statusChip",true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        statusBar()->addPermanentWidget(label);
    }
    appliedModelLabel->hide();
    designLifecycleChip->hide();
    auto dot=new QLabel(QString::fromUtf8("\xe2\x97\x8f"));dot->setObjectName("engineStateDot");
    statusBar()->insertPermanentWidget(0,dot);
    auto progress=new QProgressBar(this);progress->setObjectName("busyIndicator");
    progress->setRange(0,0);progress->setTextVisible(false);progress->setFixedWidth(64);progress->setFixedHeight(12);
    progress->setAccessibleName("Engine execution in progress");statusBar()->addPermanentWidget(progress);progress->hide();
    statusBar()->clearMessage();

    recentModels=workflowSettings().value("recentModels").toStringList();
    rebuildRecent();

    // D-260: the engine's own notifications (submit, command_started,
    // command_finished, prompts, Stop, state) drive updateWorkflow. This
    // single-shot wakeup serves only what waits on time; scheduleWorkflowWake
    // arms it. It never asks the engine anything (D-008).
    workflowWake=new QTimer(this);
    workflowWake->setObjectName("workflowRefresh");
    workflowWake->setSingleShot(true);
    connect(workflowWake,&QTimer::timeout,this,[this] { REFRESH_PROBE("workflowRefresh wake"); updateWorkflow(); });
    connect(this,&QMainWindow::tabifiedDockWidgetActivated,this,&Shell::queueDockTabs);
}

// Dock tabs are recreated by tabify and restoreState; restyle them once per
// layout change instead of on every refresh.
void Shell::queueDockTabs()
{
    if(dockTabsQueued) return;
    dockTabsQueued=true;
    QTimer::singleShot(0,this,[this] { syncDockTabs(); });
}

void Shell::watchDockTabs(QDockWidget *dock)
{
    if(!dock || dock->property("dockTabsWatched").toBool()) return;
    dock->setProperty("dockTabsWatched",true);
    connect(dock,&QDockWidget::dockLocationChanged,this,&Shell::queueDockTabs);
    connect(dock,&QDockWidget::topLevelChanged,this,&Shell::queueDockTabs);
    connect(dock,&QDockWidget::visibilityChanged,this,&Shell::queueDockTabs);
}

void Shell::requestStop()
{
    if(seedSweepRunning()){cancelSeedSweep();return;}
    // D-244 stage 5: Stop releases an Apply and open Evolve request. During
    // validation nothing reaches the session, so there is nothing else to stop.
    if(handoff.pending()) {
        const bool validating=handoff.currentPhase()==Handoff::Phase::Validating;
        cancelHandoff(QStringLiteral("Stopped."));
        if(validating) return;
    }
    if(!engine) return;
    // An input line that is submitted but whose execution the engine has
    // not started yet is already the user's "running command". Hold the
    // request and deliver it the moment there is an execution to cancel,
    // rather than telling the user there is nothing to stop.
    stopRequest=true;
    pumpStop();
    if(stopRequest) transcript->appendPlainText(
        "[Stop requested; waiting for the engine to start the command]");
    updateWorkflow();
}

bool Shell::askDiscard(const QString &what)
{
    if(confirmDiscard) return confirmDiscard(what);
    return QMessageBox::question(this,"Unsaved changes",what+"\n\nDiscard the unsaved changes?",
        QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Discard;
}

QString Shell::modelOriginText() const
{
    const auto name=QDir::toNativeSeparators(loadedModelPath);
    switch(modelOrigin) {
    case ModelOrigin::Author:
        return "the Author model document, applied from "+name;
    case ModelOrigin::Editor:
        return "the Editor document "+name+", applied from its saved file";
    case ModelOrigin::Snapshot:
        return "a snapshot of an evolved surface ("+name+"); it is not the generator that produced it";
    case ModelOrigin::Datafile:
        return "the datafile "+name;
    case ModelOrigin::Program:
        return "a model built by command text ("+modelLoadDescription+"); no single saved generator is recorded";
    case ModelOrigin::None: break;
    }
    return loadedModelPath.isEmpty()?QString("no model"):"the datafile "+name;
}

bool Shell::dispatch(const QString &command,const QString &origin)
{
    if(!engine) return false;
    if(agentDraining) {
        transcript->appendPlainText("["+origin+" not sent: waiting for the agent command's output drain]");
        return false;
    }
    // 21ae: output after another command is not that help request's text.
    outputTap=nullptr;
    REFRESH_PROBE("Shell::dispatch");
    RefreshProbe::add("Shell::dispatch from "+origin.left(40));   // which caller sent it (an idle window should show none)
    if(!engine->submit(command)) {
        transcript->appendPlainText("["+origin+" not sent: the engine is busy, "
            "waiting for a prompt answer, or unavailable | "+command+"]");
        return false;
    }
    // A camera commit is up to sixteen view_matrix assignments on every drag
    // release, which flooded the console and History while navigating. It is
    // navigation, not modelling: the console shows nothing and the History
    // row is hidden. The record stays, so exported scripts keep the exact
    // text (D-031).
    if(!isCameraCommit(command,origin))
        transcript->appendPlainText("> "+command+"\n");
    // The exact text that went out, so a history sample can name the command it
    // followed. Nothing reads it back as engine state.
    lastDispatched=command;
    lastErrorDiagnostic.clear();
    recordHistory(command,origin);
    if(tutorial) tutorial->commandSent(origin,command);
    updateWorkflow();
    return true;
}

bool Shell::openModel(const QString &path,const QString &origin,bool share)
{
    if(path.isEmpty() || !engine) return false;
    const auto absolute=QFileInfo(path).absoluteFilePath();
    // The engine takes a model in exactly two places: its startup file-name
    // prompt, where the reply is the bare path, and an ordinary `load` at
    // READY_MAIN. Anything else is refused rather than guessed at.
    bool sent=false;
    if(engine->inputContext()=="file_name")
        sent=dispatch(QDir::fromNativeSeparators(absolute),origin+" (startup prompt)");
    else if(engine->ready) {
        // The READY_MAIN command text comes from the registry entry the Open
        // action and the action search both use.
        QString problem;
        const auto command=Actions::preview(*Actions::find("startup.load"),
                                            {{"path",absolute}},&problem);
        if(command.isEmpty()) {
            transcript->appendPlainText("[Open not sent: "+problem+"]");
            return false;
        }
        sent=dispatch(command,origin);
    }
    else transcript->appendPlainText("[Open needs a ready engine boundary or the "
             "startup file-name prompt]");
    if(sent) {
        noteRecent(absolute);
        noteModelLoaded(absolute,int(historyRecords.size())-1,share);
    }
    return sent;
}

bool Shell::openSharedDatafile(const QString &path,const QString &origin,QString *why)
{
    const bool share=QFileInfo(path).suffix().compare("fe",Qt::CaseInsensitive)==0;
    if(openModel(path,origin,share)) return true;
    const QString message="Open model needs a ready engine or the startup file-name prompt.";
    if(why) *why=message;
    notify(message,8000);
    return false;
}

void Shell::noteModelLoaded(const QString &path,int record,bool share)
{
    sharedDesignDiscard.clear();
    shareDatafileLoad=share && QFileInfo(path).suffix().compare("fe",Qt::CaseInsensitive)==0;
    ghostCandidatePath=path;ghostCandidateGeneration=engine?engine->stateGeneration+1:0;
    loadedModelPath=path.isEmpty()?QString():QFileInfo(path).absoluteFilePath();
    treeNamePending=true; treeNamePath=loadedModelPath;
    treeNameFromState=engine && engine->haveState;
    treeNameFrom=treeNameFromState?engine->stateGeneration:0;
    // V13: what was loaded, and by which history record. A dump is an evolved
    // surface: it is recorded as a snapshot so nothing later presents it, or
    // the commands after it, as a model's generator.
    modelLoadRecord=record;
    modelOrigin=loadedModelPath.isEmpty()?ModelOrigin::None:
        fileKind(loadedModelPath)==FileKind::Snapshot?ModelOrigin::Snapshot:ModelOrigin::Datafile;
    QFile file(loadedModelPath);
    modelLoadBytes=!loadedModelPath.isEmpty() && file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    noteLiveDesign();
    refreshEditorHighlight();
    // A design saved while Generate failed holds the design block alone, so
    // the engine loads an empty surface. Say why nothing is drawn.
    if(viewport) viewport->emptyModelNote.clear();
    if(modelOrigin==ModelOrigin::Datafile && fileKind(loadedModelPath)==FileKind::DatafileWithDesign &&
       !modelLoadBytes.startsWith("// >>> design ") && !modelLoadBytes.contains("\n// >>> design ")) {
        QString why;
        if(const auto embedded=Fluid::readDesignFile(modelLoadBytes).design) {
            const auto errors=Fluid::generatedTextFor(*embedded).errors;
            if(!errors.isEmpty())why=": "+errors.mid(0,3).join("; ");
        }
        const auto note=QFileInfo(loadedModelPath).fileName()+" holds a fluid design but no generated model"+
            (why.isEmpty()?QString("; open it in Design and Generate to see why"):" because Generate refused it"+why);
        if(transcript) transcript->appendPlainText("["+note+"]");
        if(viewport) viewport->emptyModelNote=note;
        notify(note);
    }
}

bool Shell::saveSnapshot(const QString &path)
{
    if(path.isEmpty() || !engine) return false;
    const auto absolute=QFileInfo(path).absoluteFilePath();
    // A runtime snapshot is the engine's own `dump`: a datafile of the live
    // surface, distinct from saving source and from a viewport screenshot.
    QString problem;
    const auto command=Actions::preview(*Actions::find("file.dump"),
                                        {{"path",absolute}},&problem);
    if(command.isEmpty()) {
        transcript->appendPlainText("[Save snapshot not sent: "+problem+"]");
        return false;
    }
    if(!dispatch(command,"Save snapshot")) return false;
    lastSnapshotPath=absolute;
    return true;
}

QString Shell::residualText() const
{
    if(!engine || !engine->haveState) return QString();
    const auto bodies=engine->stateValues.value("bodies").toArray();
    bool any=false; double worst=0; QString which;
    for(const auto &entry : bodies) {
        const auto body=entry.toObject();
        if(!body.value("fixed_volume").toBool()) continue;
        const double residual=body.value("volume").toString().toDouble()-
                              body.value("target_volume").toString().toDouble();
        if(!any || std::fabs(residual)>std::fabs(worst)) {
            worst=residual; which=body.value("ordinal").toString();
        }
        any=true;
    }
    if(!any) return QString();
    return QString::number(worst,'g',17)+" (body "+which+")";
}

void Shell::pumpStop()
{
    if(!stopRequest || !engine) return;
    if(engine->stopPending()) { stopRequest=false; return; }
    if(engine->cancel()) {
        stopRequest=false;
        if(historyList) {
            auto item=new QListWidgetItem(
                QDateTime::currentDateTime().toString("HH:mm:ss")+
                "  [Stop]  (cancel request)  - sent");
            item->setToolTip("Cooperative cancellation of the running execution");
            historyList->addItem(item);
            historyList->scrollToBottom();
        }
        return;
    }
    // Nothing is executing any more, so there is nothing left to cancel.
    if(engine->ready || engine->failed || engine->finished ||
       !engine->inputContext().isEmpty()) stopRequest=false;
}

void Shell::refreshDesignStatus()
{
    REFRESH_PROBE("Shell::refreshDesignStatus");
    if (!appliedModelLabel || !designLifecycleChip) return;
    appliedModelLabel->setVisible(designMode);
    designLifecycleChip->setVisible(designMode);
    const auto facts = designFacts();
    const auto stage = Fluid::stageOf(facts);
    const auto &tokens = Theme::tokens(Theme::current());
    appliedModelLabel->setText("Applied: " + (loadedModelPath.isEmpty() ? QString("none") : QFileInfo(loadedModelPath).fileName()));
    const auto appliedStyle=QString("color: %1;").arg(tokens.mutedText.name());
    if(appliedModelLabel->styleSheet()!=appliedStyle)appliedModelLabel->setStyleSheet(appliedStyle);
    // D-260: a tool-tip write restyles the widget even when unchanged.
    const auto tip=[](QWidget *w,const QString &text) { if(w && w->toolTip()!=text) w->setToolTip(text); };
    designLifecycleChip->setText(Fluid::stageLabel(stage));
    tip(designLifecycleChip,Fluid::nextStep(facts).reason);
    QColor colour = tokens.warning;
    if (stage == Fluid::DesignStage::Applied || stage == Fluid::DesignStage::Reported)
        colour = tokens.finish;
    else if (stage == Fluid::DesignStage::Empty)
        colour = tokens.mutedText;
    else if (stage == Fluid::DesignStage::Running)
        colour = tokens.accent;
    const auto lifecycleStyle=QString("color: %1;").arg(colour.name());
    if(designLifecycleChip->styleSheet()!=lifecycleStyle)designLifecycleChip->setStyleSheet(lifecycleStyle);
    const QString prefix = designMode && !facts.appliedMatches ? QString("Applied model, not the open design.\n") : QString();
    const QString exact = engine && engine->haveState ? engine->stateValues.value("total_energy").toString() : QString();
    if (energyLabel) {
        bool ok = false;
        const double value = exact.toDouble(&ok);
        energyLabel->setText("Energy " + (exact.isEmpty() ? QString("-") : designMode && ok ? QString::number(value, 'g', 10) : exact));
        tip(energyLabel,prefix + "Energy " + (exact.isEmpty() ? QString("-") : exact));
    }
    if (residualLabel) tip(residualLabel,prefix + residualLabel->text());
    if (countsLabel) tip(countsLabel,prefix + countsLabel->text());
}

void Shell::updateWorkflow()
{
    if(!stateLabel) return;
    REFRESH_PROBE("Shell::updateWorkflow");
    // D-260: transitions first, immediate and in their original order. Each
    // is idempotent, so a repeated notification for the same boundary does
    // nothing new. The Editor's pending Apply and queued commands are
    // transitions too; its presentation is keyed inside sessionChanged.
    if(editorWorkspace && editorMode) editorWorkspace->sessionChanged();   // D-238 Task 27: Run group and Stop
    pumpStop();
    // Phase 19: an export that goes through the engine's own output menu is
    // waiting on a prompt the engine publishes, and a loaded workspace is
    // waiting for a ready boundary. Neither asks the engine anything here.
    pumpPromptPlan();
    pumpWorkspace();
    // Phase 20: a checkpoint waits for the engine to finish its dump, a
    // restore waits for the boundary that publishes the reloaded model, and
    // autosave is bounded by an interval and by the revision actually moving.
    // None of the three asks the engine anything here.
    scanForRecovery();
    pumpCheckpoint();
    pumpRestore();
    pumpAutosave();
    // An engine that died takes the session with it. The recovery record is
    // already unclean on disk, so what is offered here is the choice, never an
    // automatic restore of something the user may not want.
    if(engine && (engine->failed || engine->finished) && !crashNoted && recoveryScanned) {
        crashNoted=true;
        recoveryPending=true;
        recoveryRecord=QJsonObject();
        QString newest;
        for(const auto &entry : listCheckpoints()) if(entry.valid) newest=entry.manifestPath;
        recoveryRecord.insert("newest_valid_checkpoint",newest);
        recoveryRecord.insert("model_path",loadedModelPath);
        recoveryRecord.insert("origin_model",checkpointOriginModel());
        recoveryNote="The engine process stopped. Nothing has been restored. "+
            (newest.isEmpty()?QString("There is no valid checkpoint to restore."):
                "The newest valid checkpoint is "+
                    QDir::toNativeSeparators(newest)+".")+
            " Restarting the engine and restoring a checkpoint reloads a "
            "surface; it does not undo anything this session wrote.";
        transcript->appendPlainText("["+recoveryNote+"]");
        renderCheckpoints();
        if(workspaceChrome && !designMode && !editorMode) workspaceChrome->openPanel(checkpointDock);
    }
    if(engine && engine->ready && crashNoted && !recoveryPending) crashNoted=false;
    // V13: a program Run (ProgramRunner, D-238 Task 30) waits on a pre-run checkpoint here.
    if(programRunner) programRunner->pump();
    presentWorkflow();
    scheduleWorkflowWake();
}

// D-260: everything the workflow controls display, in one string. Equal
// inputs mean the controls already show them.
QString Shell::workflowInputs() const
{
    QString key;
    if(engine) {
        key=QString("%1|%2%3%4%5%6|%7|%8|%9")
            .arg(quintptr(engine)).arg(engine->failed).arg(engine->finished).arg(engine->ready)
            .arg(engine->busy()).arg(engine->stopPending()).arg(engine->inputContext())
            .arg(engine->stateGeneration).arg(engine->stateRevision);
        key+=QString("|%1%2").arg(engine->haveState).arg(engine->haveState && engine->stateValues.value("model_present").toBool());
    }
    key+=QString("|%1%2%3%4%5%6%7%8|%9").arg(stopRequest).arg(seedSweepRunning()).arg(crashNoted)
        .arg(recoveryPending).arg(checkpointPending).arg(restorePending).arg(designMode).arg(editorMode)
        .arg(loadedModelPath);
    key+=QString("|%1|%2|%3|%4").arg(int(Theme::current())).arg(elementQueryInFlight)
        .arg(historyRecords.size()).arg(registryActions.size());
    return key;
}

void Shell::presentWorkflow()
{
    const QString inputs=workflowInputs();
    // Files and Checkpoints are keyed separately below; everything else in
    // this function is a pure view of workflowInputs.
    const bool changed=inputs!=workflowPresented;
    if(changed) {
        REFRESH_PROBE("Shell::presentWorkflow");
        workflowPresented=inputs;
        if(viewport->sectionChanged)viewport->sectionChanged();
        syncDockTabs();
        const bool live=engine && !engine->failed && !engine->finished;
        const QString context=live?engine->inputContext():QString();
        const bool prompting=live && !context.isEmpty();
        const bool ready=live && engine->ready && !prompting;
        const bool busy=live && engine->busy() && !prompting;
        const bool stopping=live && engine->stopPending();
        const bool model=ready && engine->haveState &&
            engine->stateValues.value("model_present").toBool();
        // An input line that has been submitted but whose command_started has not
        // arrived yet is already busy: the engine owns it and will not take
        // another. Before the first published snapshot the session is still
        // starting, which is a different thing from running.
        const bool working=busy || (live && !ready && !prompting && engine->haveState);
        QString state;
        if(!engine) state="No engine";
        else if(engine->failed) state="Failed";
        else if(engine->finished) state="Stopped";
        else if(stopping) state="Stopping - waiting for a safe point";
        else if(prompting) state="Input needed ("+context+")";
        else if(working) state="Running";
        else if(ready) state="Ready";
        else state="Starting";
        stateLabel->setText(state);
        if(auto dot=findChild<QLabel *>("engineStateDot")) {
            auto palette=dot->palette();const auto &tokens=Theme::tokens(Theme::current());
            palette.setColor(QPalette::WindowText,stopping||prompting?tokens.warning:working?tokens.accent:ready?tokens.axisY:tokens.error);
            dot->setPalette(palette);dot->setAccessibleName("Engine state: "+state);
        }
        // A submitted execution is already Running, even before command_started.
        // Show immediately; a short command can finish between notifications.
        if(auto progress=findChild<QProgressBar *>("busyIndicator"))progress->setVisible(live && (working || engine->busy()));
        stateLabel->setAccessibleName("Engine state: "+state);
        for(auto action : modelActions) {
            if(!action) continue;
            const bool isOpen=action->objectName()=="openModelAction" ||
                              action->objectName()=="recentModelsMenu";
            // Open is also the answer to the startup file-name prompt; every other
            // model action waits for a main-command boundary and a loaded model.
            action->setEnabled(isOpen?(ready || context=="file_name"):model);
        }
        if(stopAction) stopAction->setEnabled(seedSweepRunning() || (working && !stopping && !stopRequest));
        if(forceAction) forceAction->setEnabled(stopping);
        if(runCount) runCount->setEnabled(model);
        refreshActionAvailability();
        // The console itself is never disabled: answering a prompt is exactly what
        // it is for, and a visible usable console is a phase-06 recovery property.
        if(input) input->setPlaceholderText(prompting?
            "Input needed ("+context+") - this line answers the engine's prompt":
            ready?"Enter an Evolver command":
            live?"Engine busy - Stop is available":"Engine unavailable");
        if(!engine || !engine->haveState ||
           !engine->stateValues.value("model_present").toBool()) {
            if(energyLabel) energyLabel->setText("Energy -");
            if(residualLabel) residualLabel->setText("Volume residual -");
            if(countsLabel) countsLabel->setText("V/E/F -");
        }
        refreshDesignStatus();
        refreshFeedback();   // D-252: busy line, Stop label, skeleton rows
    }
    // Files: once per changed input set; a hidden dock waits for exposure.
    if(filesDock) {
        const QString files=filesInputs();
        if(files!=filesPresented || filesStale) {
            if(filesDock->isVisible()) renderFiles();
            else filesStale=true;
        }
    }
    // Checkpoints: once per changed input set. While the panel is exposed its
    // own render also notices a changed store on the scheduled wakeup.
    if(checkpointDock) {
        const QString checkpoints=checkpointInputs();
        if(checkpoints!=checkpointsPresented || checkpointDock->isVisible()) {
            checkpointsPresented=checkpoints;
            renderCheckpoints();
        }
    }
}

// D-260: the inputs renderFiles and renderSessionFiles display that change
// outside their own controls' signals.
QString Shell::filesInputs() const
{
    QString key;
    if(engine) key=QString("%1|%2%3%4%5|%6|%7|%8|%9")
        .arg(quintptr(engine)).arg(engine->failed).arg(engine->finished).arg(engine->ready)
        .arg(engine->busy()).arg(engine->inputContext()).arg(engine->stateRevision)
        .arg(engine->stateGeneration).arg(engine->childProcessId())+"|"+engine->options.join(' ');
    const int sourceIndex=editorWorkspace?editorWorkspace->currentIndex():-1;
    if(sourceIndex>=0) if(auto editor=editorWorkspace->editorAt(sourceIndex))
        key+=QString("|%1%2").arg(editor->isModified()).arg(editorWorkspace->pathAt(sourceIndex));
    key+=QString("|%1|%2|%3").arg(designUndo.isClean()).arg(promptPlanName).arg(workspaceNote);
    key+="|"+QStringList{lastSnapshotPath,designPath,lastWorkspacePath,lastExportPath,lastExportFormat,
                         lastImagePath,lastScriptPath,loadedModelPath}.join('|');
    return key;
}

QString Shell::checkpointInputs() const
{
    QString key=QString("%1%2%3|%4|%5|%6")
        .arg(checkpointPending).arg(restorePending).arg(recoveryPending)
        .arg(checkpointNote).arg(restoreReport.note).arg(recoveryNote);
    if(engine) key+=QString("|%1|%2%3%4%5|%6|%7")
        .arg(quintptr(engine)).arg(engine->failed).arg(engine->finished).arg(engine->ready)
        .arg(engine->busy()).arg(engine->inputContext()).arg(engine->stateRevision);
    return key;
}

// Phase 22: tabbed dock titles scroll instead of eliding to "I..."; the
// layout check found them unreadable at every scale factor. Qt owns the dock
// tabs, so keep their public presentation in sync when a group is recreated
// by restoreState/tabify; identities stay objectName.
void Shell::syncDockTabs()
{
    dockTabsQueued=false;
    const auto docks=findChildren<QDockWidget *>();
    for(auto dock:docks) watchDockTabs(dock);
    for(auto *tabs : findChildren<QTabBar *>(Qt::FindDirectChildrenOnly)) {
        if(tabs->elideMode()!=Qt::ElideNone) { tabs->setElideMode(Qt::ElideNone); tabs->setUsesScrollButtons(true); }
        for(int i=0;i<tabs->count();++i)for(auto dock:docks)if(tabs->tabText(i)==dock->windowTitle()) {
            if(tabs->tabIcon(i).cacheKey()!=dock->windowIcon().cacheKey())tabs->setTabIcon(i,dock->windowIcon());
            if(tabs->tabToolTip(i)!=dock->toolTip())tabs->setTabToolTip(i,dock->toolTip());
            break;
        }
    }
}

// D-260: the workflow no longer polls. Engine notifications, dispatch and
// the controls that change workflow inputs call updateWorkflow; this wakes
// it only while something is waiting on time: a held Stop, a prompt plan,
// a workspace load, a checkpoint or restore and its deadline, a program run,
// engine startup, the next autosave, and the exposed Checkpoints store.
void Shell::scheduleWorkflowWake()
{
    if(!workflowWake) return;
    const bool live=engine && !engine->failed && !engine->finished;
    qint64 delay=-1;
    const auto soon=[&](qint64 ms) { if(delay<0 || ms<delay) delay=ms; };
    if(stopRequest || !promptPlan.isEmpty() || !pendingWorkspace.isEmpty() ||
       checkpointPending || restorePending || (programRunner && programRunner->running()) ||
       (live && !engine->haveState) || (engine && !recoveryScanned)) soon(100);
    if(autosaveEnabled && live && engine->haveState && autosaveLast.isValid() &&
       engine->stateRevision>autosaveRevision) {
        const qint64 due=autosaveLast.msecsTo(QDateTime::currentDateTimeUtc());
        soon(qMax<qint64>(100,qint64(qMax(1,autosaveIntervalSeconds))*1000-due+20));
    }
    if(checkpointDock && checkpointDock->isVisible()) soon(500);
    if(delay<0) { workflowWake->stop(); return; }
    if(!workflowWake->isActive() || workflowWake->remainingTime()>delay) workflowWake->start(int(qMin<qint64>(delay,INT_MAX)));
}

void Shell::recordHistory(const QString &command,const QString &origin)
{
    if(!historyList) return;
    auto item=new QListWidgetItem(QDateTime::currentDateTime().toString("HH:mm:ss")+
        "  ["+origin+"]  "+command+"  - running");
    // Phase 19: the same record in a form a script export can replay. It is
    // the command that was actually sent, with the outcome the engine
    // reported, so a reproduction script never claims a command succeeded.
    historyRecords.append({command,origin,QString("sent")});
    item->setData(Qt::UserRole,command);
    item->setData(historyRecordRole,int(historyRecords.size())-1);
    item->setToolTip("Sent from "+origin+": "+command);
    // Like the console, follow the end only when the reader is there, so a
    // user looking back for a command to replay keeps their place.
    const bool follow=historyAtEnd();
    historyList->addItem(item);
    // Camera commits are recorded for script export but not listed.
    item->setHidden(isCameraCommit(command,origin));
    if(follow) historyList->scrollToBottom();
    historyPending=historyList->count()-1;
}

void Shell::finishHistory(const QString &outcome,const QString &boundary)
{
    if(!historyList || historyPending<0 || historyPending>=historyList->count()) return;
    auto item=historyList->item(historyPending);
    auto text=item->text();
    const auto at=text.lastIndexOf("  - running");
    if(at>=0) text.truncate(at);
    item->setText(text+"  - "+outcome+" at "+boundary);
    const int record=item->data(historyRecordRole).toInt();
    if(record>=0&&record<historyRecords.size()) {
        auto &finished=historyRecords[record];
        finished.outcome=outcome;
        if(finished.origin=="Run" && finished.command.startsWith("go "))
            showConsoleRunResult(finished.command,outcome,boundary);
    }
    historyPending=-1;
    if(historyAtEnd()) historyList->scrollToBottom();
}

bool Shell::historyAtEnd() const
{
    if(!historyList) return true;
    const auto *bar=historyList->verticalScrollBar();
    return bar->value()>=bar->maximum();
}

void Shell::noteRecent(const QString &path)
{
    recentModels.removeAll(path);
    recentModels.prepend(path);
    while(recentModels.size()>recentLimit) recentModels.removeLast();
    workflowSettings().setValue("recentModels",recentModels);
    rebuildRecent();
}

void Shell::rebuildRecent()
{
    if(!recentMenu) return;
    recentMenu->clear();
    if(recentModels.isEmpty()) {
        recentMenu->addAction("No recent models")->setEnabled(false);
        return;
    }
    int number=0;
    for(const auto &path : recentModels) {
        // &1..&9 make the first entries keyboard reachable. A file that has
        // since been moved or deleted says so, and choosing it drops it from
        // the list instead of sending a load the engine can only refuse.
        ++number;
        const bool missing=!QFileInfo::exists(path);
        QString text=QDir::toNativeSeparators(path);
        text.replace("&","&&");
        if(number<10) text="&"+QString::number(number)+"  "+text;
        if(missing) text+="  (missing)";
        auto action=recentMenu->addAction(text);
        action->setToolTip(missing?"This file no longer exists; choose it to remove it from the list"
                                  :QDir::toNativeSeparators(path));
        connect(action,&QAction::triggered,this,[this,path] {
            if(!QFileInfo::exists(path)) {
                recentModels.removeAll(path);
                workflowSettings().setValue("recentModels",recentModels);
                notify(QDir::toNativeSeparators(path)+
                    " no longer exists; removed from the recent list",8000);
                rebuildRecent();
                return;
            }
            openSharedDatafile(path,"Open");
        });
    }
    recentMenu->setToolTipsVisible(true);
    recentMenu->addSeparator();
    auto clear=recentMenu->addAction("Clear list");
    connect(clear,&QAction::triggered,this,[this] {
        recentModels.clear();
        workflowSettings().remove("recentModels");
        rebuildRecent();
    });
}

// Moved from author.cpp by D-238 Task 33: the Design hand-off's load of a
// validated datafile and the 21e engine file checks.
bool Shell::applyValidatedSource(const QString &path,const QByteArray &source,QString *why)
{
    const auto refuse=[&](const QString &reason) {
        if(why) *why=reason;
        return false;
    };
    const auto blocker=designApplyBlocker();
    if(!blocker.isEmpty())return refuse(blocker);
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))
        return refuse(QString("Could not reread \"%1\". %2 Check read permissions or save a copy in another folder.")
            .arg(QDir::toNativeSeparators(path),file.errorString()));
    const auto saved=file.readAll();
    if(file.error()!=QFileDevice::NoError)
        return refuse(QString("Could not read the complete datafile \"%1\". %2 Try Save As in another folder.")
            .arg(QDir::toNativeSeparators(path),file.errorString()));
    if(saved!=source)
        return refuse("The saved datafile differs from the version that passed validation. Try Apply again or use Save As to save a separate copy.");
    file.close();
    if(openModel(path))return true;
    return refuse("The load could not be sent to the engine. See the Evolve Console for details. If the path was rejected, use Save As with a shorter, simpler file name.");
}

Authoring::FileResolution Shell::engineFileResolution(const QString &spelling,const QString &kind) const
{
    // The engine runs in its working directory with the EVOLVERPATH it was
    // launched with (engine.cpp); without one, this process's.
    if(engine && !engine->workingDirectory().isEmpty())
        return Authoring::resolveEngineFile(spelling,kind,QDir(engine->workingDirectory()).absolutePath(),
                                            engine->searchPath());
    return Authoring::resolveEngineFile(spelling,kind,QDir::currentPath(),qEnvironmentVariable("EVOLVERPATH"));
}

QString Shell::dynamicLibraryRefusal() const
{
    // src/userfunc.c load_library(): only an engine compiled with ENABLE_DLL
    // loads a library; any other stops the datafile with error 2204.  The
    // bridge publishes no dynamic_libraries capability, so it is unknown and
    // a load_library model is not sent to an engine.
    const auto capabilities=engine?engine->stateValues.value("capabilities").toObject():QJsonObject();
    if(capabilities.value("dynamic_libraries").toBool()) return {};
    return capabilities.contains("dynamic_libraries")?
        QString("the engine reports dynamic_libraries false: it was not compiled with ENABLE_DLL and would stop "
                "with error 2204"):
        QString("this engine does not report a dynamic_libraries capability, so it is not known to load "
                "libraries; builds without ENABLE_DLL (this repository's CMake defines none) stop with error 2204");
}
