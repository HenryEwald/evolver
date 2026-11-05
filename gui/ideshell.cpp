// D-238: Shell's side of the Editor workspace (planning/ide/). The workspace
// is the second page of the centre stack and has its own ribbon tool bar;
// entering it hides the Explore docks the way Design does and restores them
// on leaving.
#include "shell.h"
#include "ide/editorworkspace.h"
#include "actions.h"
#include "engine.h"

#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QJsonArray>
#include <QPlainTextEdit>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolBar>

void Shell::buildEditorWorkspace()
{
    if(editorWorkspace) return;
    editorWorkspace=new Ide::EditorWorkspace;
    editorWorkspace->statusMessage=[this](const QString &text) { statusBar()->showMessage(text,8000); };
    // Task 19: ">" in Go to anything lists the registry and opens its form,
    // which sends through Shell::dispatch like every other action.
    editorWorkspace->actionTitles=[] {
        QVector<QPair<QString,QString>> out;
        for(const auto &a:Actions::all()) out.append({a.id,a.title});
        return out;
    };
    editorWorkspace->runAction=[this](const QString &id) { openActionForm(id); };
    // Task 24 (IDE-5): the preview engine is a fresh process of the session's
    // executable; it never receives text through the session.
    editorWorkspace->engineExecutable=[this] { return engine?engine->executablePath():QString(); };
    // Task 27 (IDE-5, IDE-6): what the session holds, read from the engine's
    // published state only, and the two routes out: the startup load and
    // dispatch with the origin "editor", so History records every run.
    editorWorkspace->session=[this] {
        Ide::EditorWorkspace::SessionView s;
        if(!engine) return s;
        s.engine=!engine->failed && !engine->finished;
        const bool fileName=engine->inputContext()=="file_name";
        s.busy=s.engine && (engine->busy() || (!engine->ready && !fileName));
        s.canLoad=s.engine && ((engine->ready && !engine->busy()) || fileName);
        s.haveState=engine->haveState;
        s.modelPresent=engine->haveState && engine->stateValues.value("model_present").toBool(true) && !fileName;
        s.canRun=s.engine && engine->ready && !engine->busy() && engine->inputContext().isEmpty() && s.modelPresent;
        s.engineId=quint64(quintptr(engine));
        s.generation=engine->stateGeneration; s.revision=engine->stateRevision;
        s.loadedPath=loadedModelPath;
        s.breakpoints=engine->stateValues.value("breakpoints").toArray();   // Task 28
        s.prompt=engine->promptFor();
        return s;
    };
    editorWorkspace->applyPath=[this](const QString &path,QString *why) { return applyEditorFile(path,why); };
    editorWorkspace->runCommand=[this](const QString &text) { return dispatch(text,"editor"); };
    editorWorkspace->stopRun=[this] { requestStop(); };
    // Task 28: the Debug prompt replies are the registry's debug.* actions.
    editorWorkspace->runActionId=[this](const QString &id) { return runAction(id,{},"editor"); };
    editorWorkspace->actionUnavailable=[this](const QString &id) {
        const auto *spec=Actions::find(id);
        if(!spec || !engine) return QStringLiteral("no engine");
        const auto status=Actions::availability(*spec,engine->stateValues,engine->haveState);
        return status.usable()?QString():status.explanation;
    };
    centreStack->addWidget(editorWorkspace);
    editorRibbonHost=new QToolBar("Editor ribbon",this);
    editorRibbonHost->setObjectName("editorRibbon");
    editorRibbonHost->setMovable(false); editorRibbonHost->setFloatable(false);
    editorRibbonHost->addWidget(editorWorkspace->ribbon());
    addToolBarBreak(Qt::TopToolBarArea);
    addToolBar(Qt::TopToolBarArea,editorRibbonHost);
    editorRibbonHost->hide();
}

void Shell::setEditorMode(bool on)
{
    if(on) buildEditorWorkspace();
    if(!editorWorkspace || editorMode==on) return;
    editorMode=on;
    if(on) setProperty("beforeEditorLayout",saveState());
    for(auto dock:findChildren<QDockWidget *>()) {
        if(on) { dock->setProperty("beforeEditorVisible",dock->isVisible()); dock->hide(); }
        else if(dock->property("beforeEditorVisible").toBool()) dock->show();
    }
    if(auto bar=findChild<QToolBar *>("workflow")) {
        if(on) { bar->setProperty("beforeEditorVisible",bar->isVisible()); bar->hide(); }
        else if(bar->property("beforeEditorVisible").toBool()) bar->show();
    }
    // Task 27: the Console tab borrows the console dock's widget (one
    // transcript, one input) and gives it back on leaving.
    if(on) { if(QWidget *console=consoleDock->widget()) { consoleDock->setWidget(nullptr); editorWorkspace->setConsoleWidget(console); } }
    else if(QWidget *console=editorWorkspace->takeConsoleWidget()) consoleDock->setWidget(console);
    editorRibbonHost->setVisible(on);
    centreStack->setCurrentWidget(on?static_cast<QWidget *>(editorWorkspace):viewportCentre);
    if(!on) restoreState(property("beforeEditorLayout").toByteArray());
    if(on) editorWorkspace->sessionChanged();
    statusBar()->showMessage(on?"Editor workspace - edits change only the text; Apply loads it into the simulation":
                                "Explore / Evolve workspace - Editor documents stay open");
}

bool Shell::applyEditorFile(const QString &path,QString *why)
{
    auto refuse=[&](const QString &text) { if(why) *why=text; return false; };
    if(!engine) return refuse("there is no session engine");
    if(seedSweepRunning()) return refuse("a seed sweep is running");
    const QString absolute=QFileInfo(path).absoluteFilePath();
    if(engine->failed || engine->finished) {
        // Plan 5.8, no session engine: start one with the file, keeping the
        // launch options the last engine ran with.
        if(!relaunchRequested) return refuse("this window cannot start an engine");
        relaunchRequested(engine->options,absolute);
    } else if(!openModel(absolute,"Editor Apply")) return refuse("the engine is not at a prompt that takes a model");
    modelOrigin=ModelOrigin::Editor;
    transcript->appendPlainText("[Editor Apply: loading "+QDir::toNativeSeparators(absolute)+"]");
    return true;
}
