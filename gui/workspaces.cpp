// gui/workspaces.cpp
// D-244: the shell's header (native menu bar and the fixed workspace bar) and
// the one entry point for every workspace change. Before D-244 a workspace
// switch also made the destination follow the source workspace's file: it
// loaded the Design document's saved file into the engine, imported the live
// datafile into Design, or opened it in the Editor. A switch now changes only
// which tools and documents are shown; documents move between workspaces
// through explicit actions.
#include "shell.h"
#include "engine.h"
#include "workspacebar.h"
#include "ribbon.h"
#include "workspacechrome.h"
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QMenuBar>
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
    layout->addWidget(workspaceBar);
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
    // Remember where the keyboard was in the workspace being left. A switch
    // made from the bar by keyboard leaves focus on the bar.
    QWidget *focus=QApplication::focusWidget();
    const bool fromBar=focus && workspaceBar && workspaceBar->isAncestorOf(focus);
    if(focus && !fromBar && isAncestorOf(focus)) workspaceFocus[int(from)]=focus;
    // Mode entry and exit stay in setDesignMode and setEditorMode, in the
    // order the Task 33 selector used: leave the others, then enter.
    if(workspaceChrome) workspaceChrome->prepare(target==Workspace::Evolve);
    if(target!=Workspace::Design) setDesignMode(false);
    if(target!=Workspace::Editor) setEditorMode(false);
    if(target==Workspace::Editor) setEditorMode(true);
    if(target==Workspace::Design) setDesignMode(true);
    lastWorkspaceReason=reason;
    refreshWorkspaceBar();
    if(workspaceChrome) workspaceChrome->sync();
    if(reason==WorkspaceReason::User && !fromBar) {
        QPointer<QWidget> back=workspaceFocus[int(target)];
        if(back && back->isVisible() && back->isEnabled() && back->focusPolicy()!=Qt::NoFocus)
            back->setFocus(Qt::OtherFocusReason);
    }
    return workspace()==target;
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
    }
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
}
