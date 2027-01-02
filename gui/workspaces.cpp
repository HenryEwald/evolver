// gui/workspaces.cpp
// D-244: the shell's header (native menu bar and the fixed workspace bar) and
// the one entry point for every workspace change. Before D-244 a workspace
// switch also made the destination follow the source workspace's file: it
// loaded the Design document's saved file into the engine, imported the live
// datafile into Design, or opened it in the Editor. A switch now changes only
// which tools are shown. An explicit Open can share its accepted datafile
// with the other workspaces, including pages built on first entry.
#include "learn/recordstage.h"
#include "shell.h"
#include "learn/maker.h"
#include "commandhistory.h"
#include "tutorial/player.h"
#include "engine.h"
#include "workspacebar.h"
#include "ribbon.h"
#include "fluid/fluiddesign.h"
#include "fluid/datafiledoc.h"
#include "authoring/validation.h"
#include "ide/editorworkspace.h"
#include <QToolBar>
#include <QCryptographicHash>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QStatusBar>
#include "workspacechrome.h"
#include "announce.h"
#include "motionwidgets.h"
#include "assist/agentoverlay.h"
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QMenuBar>
#include <QHBoxLayout>
#include <QScopedValueRollback>
#include <QToolButton>
#include <QVBoxLayout>

QMenuBar *Shell::menuBar() const
{
    if(!shellMenuBar) const_cast<Shell *>(this)->buildHeader();
    return shellMenuBar;
}

void Shell::buildHeader()
{
    if(shellMenuBar) return;
    auto header=new QWidget(this);
    header->setObjectName("shellHeader");
    auto layout=new QVBoxLayout(header);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    shellMenuBar=new QMenuBar(header);
    layout->addWidget(shellMenuBar);
    workspaceBar=new WorkspaceBar(header);
    shellMenuBar->setNativeMenuBar(false);
    shellMenuBar->setCornerWidget(workspaceBar,Qt::TopLeftCorner);
    workspaceBar->chosen=[this](int index) { selectWorkspace(Workspace(index),WorkspaceReason::User); };
    setMenuWidget(header);
}

// Task 33 built a combo box here; D-244 replaces it with the header's bar.
void Shell::buildWorkspaceSelector()
{
    buildHeader();
    refreshWorkspaceBar();
}

Shell::Workspace Shell::workspace() const
{
    return editorMode?Workspace::Editor:designMode?Workspace::Design:Workspace::Evolve;
}

bool Shell::selectWorkspace(Workspace target,WorkspaceReason reason)
{
    const Workspace from=workspace();
    if(from==target || workspaceSwitching) {
        refreshWorkspaceBar();
        return workspace()==target;
    }
    QScopedValueRollback<bool> guard(workspaceSwitching,true);
    // A saved layout would bring a closed maker back, or close an open one (FIX-490).
    const bool makerShown=makerDock && !makerDock->isHidden();
    // Remember where the keyboard was in the workspace being left. A switch
    // made from the bar by keyboard leaves focus on the bar.
    QWidget *focus=QApplication::focusWidget();
    const bool fromBar=focus && workspaceBar && workspaceBar->isAncestorOf(focus);
    if(focus && !fromBar && isAncestorOf(focus)) workspaceFocus[int(from)]=focus;
    // Mode entry and exit stay in setDesignMode and setEditorMode, in the
    // order the Task 33 selector used: leave the others, then enter.
    // D-316 (was D-252 S1): the area under the header turns from a picture of
    // the workspace being left into one of the workspace entered, part by
    // part; the switch itself happens at once, covered by the first picture.
    Motion::reshape(this,[&] {
        if(workspaceChrome) workspaceChrome->prepare(target==Workspace::Evolve);
        if(target!=Workspace::Design) setDesignMode(false);
        if(target!=Workspace::Editor) setEditorMode(false);
        if(target==Workspace::Editor) setEditorMode(true);
        if(target==Workspace::Design) setDesignMode(true);
        refreshEvolveStartPanel();
        if(makerDock) makerDock->setVisible(makerShown);
        keepMakerColumn();
    },[this,target] {
        // What these would otherwise do a moment after the page is shown.
        if(target==Workspace::Design) settleDesignPage();
        else if(target==Workspace::Editor) editorWorkspace->settlePage();
        else if(workspaceChrome) workspaceChrome->updateStart();
    });
    lastWorkspaceReason=reason;
    // D-258 Task 11: the agent's rings belong to the workspace left; the
    // agent highlights again if it still means them.
    if(agentOverlay) agentOverlay->clear();
    // D-244 stage 5: a choice of the user's own outranks a pending Apply and
    // open Evolve; the request then applies and stays where the user went.
    if(reason==WorkspaceReason::User) ++navigationEpoch;
    refreshWorkspaceBar();
    if(workspaceChrome) workspaceChrome->sync();
    if(reason==WorkspaceReason::User && !fromBar) {
        QPointer<QWidget> back=workspaceFocus[int(target)];
        if(back && back->isVisible() && back->isEnabled() && back->focusPolicy()!=Qt::NoFocus)
            back->setFocus(Qt::OtherFocusReason);
    }
    const auto name=[](Workspace w) { return QString(w==Workspace::Evolve?"Evolve":w==Workspace::Editor?"Editor":"Design"); };
    if(tutorial && workspace()==target) tutorial->workspaceShown(name(target));
    if(recordStage && workspace()==target) recordStage->workspaceShown(name(from),name(target));
    return workspace()==target;
}

// D-244 stage 5 ------------------------------------------------------------

void Shell::noteLiveDesign()
{
    modelLoadSha=modelLoadBytes.isEmpty()?QByteArray():QCryptographicHash::hash(modelLoadBytes,QCryptographicHash::Sha256);
    liveDesignId.clear(); liveDesignHash.clear();
    liveDesignEmbedded=false;
    if(modelLoadBytes.isEmpty()) return;
    // A datafile written by Save design carries the design itself; a file
    // generated from a .evfd design starts with the generator's marker line.
    if(modelLoadBytes.contains("/* evolver-design 1")) {
        if(const auto read=Fluid::readDesignFile(modelLoadBytes); read.design) {
            liveDesignEmbedded=true;
            liveDesignId=read.design->id; liveDesignHash=read.design->sha256Hex();
            return;
        }
    }
    static const QRegularExpression marker(QStringLiteral("^// evolver-fluid-design (\\S+) sha256 ([0-9a-f]+)$"));
    const auto match=marker.match(QString::fromUtf8(modelLoadBytes.left(512).split('\n').value(0)).trimmed());
    if(match.hasMatch()) { liveDesignId=match.captured(1); liveDesignHash=match.captured(2); }
}

QString Shell::designApplyState() const
{
    const bool live=engine && !engine->failed && !engine->finished && engine->haveState &&
                    engine->stateValues.value("model_present").toBool();
    if(!live || liveDesignId.isEmpty() || liveDesignId!=design.id) return QStringLiteral("Not applied");
    return liveDesignHash==design.sha256Hex()?QStringLiteral("Applied"):QStringLiteral("Changed since apply");
}

Handoff::EngineFacts Shell::handoffFacts() const
{
    Handoff::EngineFacts facts;
    if(!engine) { facts.failed=true; return facts; }
    // The engine instance: a restart replaces the Engine (attachEngine).
    facts.session=QString::number(engineSession);
    facts.generation=engine->stateGeneration;
    facts.ready=engine->ready && !engine->busy() && engine->haveState;
    facts.failed=engine->failed || engine->finished;
    facts.loadedPath=loadedModelPath;
    facts.modelLoadRecord=modelLoadRecord;
    if(modelLoadRecord>=0 && modelLoadRecord<historyRecords.size())
        facts.loadOutcome=historyRecords[modelLoadRecord].outcome;
    facts.loadedHash=modelLoadSha.toHex();
    facts.modelPresent=engine->haveState && engine->stateValues.value("model_present").toBool(true) &&
                       engine->inputContext()!=QLatin1String("file_name");
    return facts;
}

bool Shell::applyAndOpenEvolve(const QString &origin,QString *why)
{
    auto refuse=[&](const QString &text) {
        if(why) *why=text;
        notify("Apply and open Evolve: "+text,8000);
        return false;
    };
    // One click submits one load: a second request waits for the first.
    if(handoff.pending()) return refuse(QStringLiteral("an Apply is already running"));
    if(!engine || engine->failed || engine->finished)
        return refuse(QStringLiteral("the engine has stopped; restart it, then Apply"));
    const QString engineId=QString::number(engineSession);
    if(origin==QLatin1String("Design")) {
        if(!sketchEditing.isEmpty()) return refuse(QStringLiteral("finish the sketch first"));
        if(designPath.isEmpty()) return refuse(QStringLiteral("use Save or Save As to name the design, then click Apply again"));
        const quint64 id=handoff.begin(origin,designPath,engineId,engine->stateGeneration,modelLoadRecord,navigationEpoch);
        if(tutorial) tutorial->handoffBegan(origin,designPath);
        handoffMessage=QStringLiteral("Validating %1 before Apply...").arg(QFileInfo(designPath).fileName());
        if(!previewDesignStudy(true,id)) {
            if(handoff.pending() && handoff.current().id==id) resolveHandoff(handoff.fail(id,studyStatus));
            if(why) *why=handoffMessage;
            return false;
        }
        refreshWorkspaceBar();
        return true;
    }
    if(origin==QLatin1String("Editor") && editorWorkspace) {
        const int index=editorWorkspace->currentIndex();
        if(index<0) return refuse(QStringLiteral("open a datafile first"));
        if(editorWorkspace->runStateAt(index).script)
            return refuse(QStringLiteral("a script runs with Run script; Apply and open Evolve loads a datafile"));
        const QString path=editorWorkspace->pathAt(index);
        const int before=lastAppliedRow;
        const quint64 id=handoff.begin(origin,path,engineId,engine->stateGeneration,modelLoadRecord,navigationEpoch);
        if(tutorial) tutorial->handoffBegan(origin,path);
        QString problem;
        // The Editor's own Apply: its save prompt, its availability rules and
        // its load through applyEditorFile and openModel.
        QByteArray submittedSha;
        const bool sent=editorWorkspace->applyDocument(index,&problem,&submittedSha) && modelLoadRecord>before;
        if(!sent || !handoff.loadSent(id,submittedSha.toHex(),modelLoadRecord)) {
            if(handoff.pending() && handoff.current().id==id)
                resolveHandoff(handoff.fail(id,problem.isEmpty()?QStringLiteral("the load was not sent"):problem));
            if(why) *why=handoffMessage;
            return false;
        }
        handoffMessage=QStringLiteral("Loading %1...").arg(QFileInfo(path).fileName());
        refreshWorkspaceBar();
        observeHandoff();
        return true;
    }
    return refuse(QStringLiteral("nothing to apply here"));
}

bool Shell::cancelHandoff(const QString &reason)
{
    if(!handoff.pending()) return false;
    // Validation runs in a disposable engine; dropping it loads nothing.
    if(handoff.currentPhase()==Handoff::Phase::Validating && studyValidation) {
        studyValidation->completed=nullptr;
        studyValidation->deleteLater();
        studyValidation=nullptr;
        studyStatus=QStringLiteral("Apply cancelled; nothing was loaded.");
        refreshDesignPanels();
    }
    resolveHandoff(handoff.cancel(reason));
    return true;
}

void Shell::observeHandoff()
{
    if(handoff.pending()) resolveHandoff(handoff.observe(handoffFacts(),navigationEpoch));
}

void Shell::resolveHandoff(Handoff::Outcome outcome)
{
    using Handoff::Outcome;
    if(outcome==Outcome::None) return;
    const auto &request=handoff.last();
    const QString name=QFileInfo(request.path).fileName();
    switch(outcome) {
    case Outcome::Applied:
        handoffMessage=QStringLiteral("Applied %1.").arg(name);
        if(tutorial) tutorial->handoffApplied(request.origin,request.path,request.hash);
        break;
    case Outcome::AppliedStay:
        handoffMessage=QStringLiteral("Applied %1; you chose another workspace, so Evolve was not opened.").arg(name);
        break;
    case Outcome::Failed:
        handoffMessage=QStringLiteral("Apply of %1 failed: %2").arg(name,handoff.reason());
        if(request.loadRecord>=0 && request.loadRecord==modelLoadRecord && !lastErrorDiagnostic.isEmpty())
            handoffMessage+=" "+lastErrorDiagnostic+" See the Evolve Console for the source location and details.";
        break;
    case Outcome::Cancelled:
        handoffMessage=QStringLiteral("Apply of %1 cancelled: %2").arg(name,handoff.reason());
        break;
    case Outcome::Superseded:
        handoffMessage=QStringLiteral("Apply of %1 superseded: %2").arg(name,handoff.reason());
        break;
    case Outcome::None:
        break;
    }
    // A tutorial Apply step stays open on any other outcome, with the reason.
    if(tutorial && outcome!=Outcome::Applied) tutorial->handoffEnded(handoffMessage);
    if(transcript) transcript->appendPlainText("[Apply and open Evolve: "+handoffMessage+"]");
    // D-244 stage 6: the outcome reaches assistive technology too; a refusal
    // interrupts, a success waits its turn.
    Announce::say(this,handoffMessage,outcome==Outcome::Failed||outcome==Outcome::Superseded);
    // D-252 S8: the notice carries an action, not only text.
    if(outcome==Outcome::Failed && request.origin=="Design" && request.loadRecord<0) {
        notify(handoffMessage,0,0,"Show in Study",[this] {
            selectWorkspace(Workspace::Design,WorkspaceReason::User);
            showDesignPanel("Study");
        });
    } else {
        notify(handoffMessage,outcome==Outcome::Applied?5000:0,0,"Show in History",[this] {
            if(workspace()!=Workspace::Evolve) selectWorkspace(Workspace::Evolve,WorkspaceReason::User);
            if(workspaceChrome) workspaceChrome->openDrawer(findChild<QDockWidget *>("history",Qt::FindDirectChildrenOnly));
        });
    }
    if(outcome==Outcome::Applied) selectWorkspace(Workspace::Evolve,WorkspaceReason::Programmatic);
    refreshWorkspaceBar();
}

// The bar follows the shell: the current workspace, Design's unsaved marker
// and the engine's live model. The name is the file the engine loaded, or
// says that there is none; the tooltip and accessible description carry the
// full path.
void Shell::refreshWorkspaceBar()
{
    if(!workspaceBar) return;
    workspaceBar->setCurrent(int(workspace()));
    workspaceBar->setDesignDirty(browser && !designUndo.isClean());
    if(ribbon) {
        // The document strip: the Design document's name and disk state. An
        // untitled design is unsaved until it has a file.
        const bool saved=!designPath.isEmpty() && designUndo.isClean();
        const QString name=designPath.isEmpty()?(design.name.isEmpty()?QStringLiteral("Untitled"):design.name):QFileInfo(designPath).fileName();
        ribbon->setDocument(name,designPath,saved?QStringLiteral("Saved"):QStringLiteral("Unsaved"),saved?QString():QStringLiteral("warning"));
        // D-244 stage 5: the source binding, beside the disk state. Applied
        // stays Applied after evolution; an edit is Changed since apply.
        const QString state=designApplyState();
        ribbon->setApplyState(state,state==QLatin1String("Applied")?QStringLiteral("good"):
                              state==QLatin1String("Changed since apply")?QStringLiteral("warning"):QString());
        const bool live=engine && !engine->failed && !engine->finished && engine->haveState &&
                        engine->stateValues.value("model_present").toBool();
        const QString liveName=QFileInfo(loadedModelPath).fileName();
        QString relation,detail;
        bool offerFiles=false,offerEmbedded=false;
        if(!live) {
            relation=QStringLiteral("No live model");
            detail=QStringLiteral("The engine holds no model; Apply and open Evolve loads this design.");
        } else if(state!=QLatin1String("Not applied")) {
            relation=state==QLatin1String("Applied")?QStringLiteral("Live model %1 is this design").arg(liveName)
                                                    :QStringLiteral("Live model %1 holds an earlier version").arg(liveName);
            detail=QDir::toNativeSeparators(loadedModelPath);
        } else if(modelOrigin==ModelOrigin::Snapshot) {
            relation=QStringLiteral("Live model %1 is an evolved surface").arg(liveName);
            detail=QStringLiteral("An evolved surface has no editable design history. Open design or New design starts one.");
            offerFiles=true;
        } else {
            relation=liveName.isEmpty()?QStringLiteral("The live model has no file"):QStringLiteral("Evolve is running a different %1").arg(liveName);
            detail=QDir::toNativeSeparators(loadedModelPath);
            offerFiles=true;
            // A datafile that carries its own design opens through the
            // ordinary Open design path (openDesign), dirty check included.
            offerEmbedded=liveDesignEmbedded && liveDesignId!=design.id && QFileInfo(loadedModelPath).isReadable();
        }
        ribbon->setLiveRelation(relation,detail,offerFiles,offerEmbedded);
        QString blocked;
        if(designPath.isEmpty()) blocked=QStringLiteral("Save the design before Apply.");
        ribbon->setHandoff(handoff.pending(),!sketchEditing.isEmpty(),blocked.isEmpty()?handoffMessage:blocked,blocked.isEmpty());
    }
    if(editorWorkspace) editorWorkspace->setHandoff(handoff.pending(),handoffMessage);
    QString name,detail;
    if(!engine || engine->failed || engine->finished) {
        name="No engine";
        detail="The engine process is not running; use Restart engine";
    } else if(!engine->haveState || !engine->stateValues.value("model_present").toBool()) {
        name="No live model";
        detail="The engine holds no model";
    } else if(loadedModelPath.isEmpty()) {
        name="Untitled model";
        detail="The engine holds a model with no file path";
    } else {
        name=QFileInfo(loadedModelPath).fileName();
        detail=QDir::toNativeSeparators(loadedModelPath);
    }
    workspaceBar->setLiveModel(name,detail);
    // D-310: the status bar already says that no model is loaded.
    if(auto tools=findChild<QToolBar *>("workspace"))
        for(auto a:tools->actions()) if(tools->widgetForAction(a)==workspaceBar->liveModelWidget()) a->setVisible(!awaitingModel());
    // The title names the document in front: the design in Design, the live
    // model elsewhere. Design used to set it on every render, so the design's
    // name stayed in the title after returning to Evolve with another model.
    QString title;
    if(workspace()==Workspace::Design && browser)
        title=designDisplayName()+(!designPath.isEmpty() && !designUndo.isClean()?QStringLiteral(" *"):QString());
    else if(engine && !engine->failed && !engine->finished && engine->haveState &&
            engine->stateValues.value("model_present").toBool() && !loadedModelPath.isEmpty())
        title=QFileInfo(loadedModelPath).fileName();
    const QString full=title.isEmpty()?QStringLiteral("Surface Evolver"):title+QStringLiteral(" - Surface Evolver");
    if(windowTitle()!=full) setWindowTitle(full);
}
