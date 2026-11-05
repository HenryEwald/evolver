// D-238: Shell's side of the Editor workspace (planning/ide/). The workspace
// is the second page of the centre stack and has its own ribbon tool bar;
// entering it hides the Explore docks the way Design does and restores them
// on leaving.
#include "shell.h"
#include "ide/editorworkspace.h"
#include "actions.h"
#include "engine.h"

#include <QDockWidget>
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
    editorRibbonHost->setVisible(on);
    centreStack->setCurrentWidget(on?static_cast<QWidget *>(editorWorkspace):viewportCentre);
    if(!on) restoreState(property("beforeEditorLayout").toByteArray());
    statusBar()->showMessage(on?"Editor workspace - edits change only the text; Apply loads it into the simulation":
                                "Explore / Evolve workspace - Editor documents stay open");
}
