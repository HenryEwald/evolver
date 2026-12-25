// Workspace redesign (D-244): workspace navigation, model handoff and feature
// access in the real window against the real engine.
//
// Stage 1 records the model-continuity boundary at every workspace switch a
// user makes, with the gesture a user would use in the build under test:
//   1. the six directed switches with an ordinary evolved .fe;
//   2. a dirty Design document whose saved file differs from the live model;
//   3. a Design file carrying an embedded design, edited and saved;
//   4. a dirty Editor buffer;
//   5. the programmatic transitions (Editor "select in Explore", Design's
//      generated file to the Editor, an external model load).
// Each boundary logs origin, generation, revision, history length, document
// identities, the visible viewport owner and any pending operation to
// boundaries.txt. A check names the expected redesigned behaviour; on the
// pre-redesign revision a failing check is the captured defect.
#include "engine.h"
#include "commandhistory.h"
#include "shell.h"
#include "verify_workspacecommon.h"
#include "verifycapture.h"
#include "viewport.h"
#include "authoring/modeldocument.h"
#include "fluid/fluiddesign.h"
#include "ide/documentstate.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include <QApplication>
#include <QDialog>
#include <QLabel>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QPushButton>
#include <QStatusBar>
#include <QTextStream>
#include <QTimer>
#include <QtTest/QTest>
#include <QAbstractButton>
#include <QDockWidget>
#include <QListWidget>
#include <QTabBar>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QToolBar>
#include <QToolButton>
#include <QTabWidget>
#include "actions.h"
#include "ribbon.h"
#include "authoring/validation.h"
#include "ribbonmodel.h"
#include "fluid/commanddialog.h"
#include "fluid/historybar.h"
// D-244 stage 3: the Evolve rail and drawer. The same source builds on the
// base revision, which has neither, and logs the section as skipped.
#if __has_include("workspacechrome.h")
#include "workspacechrome.h"
#define VERIFY_WORKSPACE_CHROME 1
#endif

namespace {
Fluid::FluidDesign cleanDrop()
{
    using namespace Fluid;
    auto d=FluidDesign::empty();
    d.name="Handoff drop";
    d.units.system="si";
    d.gravity.bond.clear();
    d.gravity.enabled=false;
    d.mesh.targetLength="0.2";
    Feature drop;
    drop.id=Authoring::newAuthorId();
    drop.name="Drop";
    drop.fluid=d.fluids[1].id;
    drop.dims={{"width","1"},{"depth","1"},{"height","1"}};
    d.features={drop};
    return d;
}
QByteArray bytesOf(const QString &path)
{
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}

int verifyWorkspaceNavigation(Shell &shell,Engine &engine,const QString &directory)
{
    using WorkspaceEvidence::names;
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
    auto wait=[&](auto condition,int limit=30000) {
        QElapsedTimer t; t.start();
        while(!condition() && t.elapsed()<limit) QTest::qWait(20);
        return condition();
    };
    auto settled=[&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty() && engine.haveState; };
    QFile boundaryFile(out.filePath("boundaries.txt"));
    boundaryFile.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream boundaries(&boundaryFile);
    auto snapshot=[&] {
        WorkspaceEvidence::Boundary b;
        b.workspace=names().value(WorkspaceEvidence::current(shell));
        b.modelPath=shell.loadedModelPath; b.generation=engine.stateGeneration; b.revision=engine.stateRevision;
        b.history=int(shell.historyRecords.size());
        b.designPath=shell.designPath; b.designId=shell.design.id.left(8); b.designClean=shell.designUndo.isClean();
        if(auto ws=shell.editorWorkspace; ws && ws->currentIndex()>=0) {
            b.editorDocument=ws->pathAt(ws->currentIndex());
            if(auto st=ws->stateAt(ws->currentIndex()); st && ws->currentEditor()) b.editorDirty=st->dirty(ws->currentEditor()->text());
        }
        b.viewportOwner=shell.editorMode?"editor page":shell.designMode?"design (local camera)":"engine view";
        b.busy=engine.busy(); b.prompt=engine.inputContext();
        return b;
    };
    auto record=[&](const QString &what,const WorkspaceEvidence::Boundary &b) {
        boundaries<<what<<": "<<b.text()<<'\n'; boundaries.flush();
    };
    auto editorDocs=[&] {
        QStringList docs;
        if(auto ws=shell.editorWorkspace) for(int i=0;i<ws->documentCount();++i) docs<<QFileInfo(ws->pathAt(i)).fileName();
        return docs;
    };

    check(wait(settled),"real engine ready with fe/cube.fe");
    shell.resize(1600,960);
    if(auto a=shell.findChild<QAction *>("themeScheme2")) a->trigger();
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),"real Qt window exposed");
    log<<"MEASURED window "<<shell.width()<<"x"<<shell.height()<<" platform "<<QGuiApplication::platformName()<<'\n';
    const QString cube=QFileInfo(shell.loadedModelPath).fileName();
    check(cube=="cube.fe","the live model is cube.fe");
    const QString cubePath=QFileInfo(shell.loadedModelPath).absoluteFilePath();

    // Let the two lazily built workspaces adopt the startup datafile before
    // checking that later switches preserve each open document.
    check(WorkspaceEvidence::userSwitch(shell,1) && WorkspaceEvidence::userSwitch(shell,2) &&
          WorkspaceEvidence::userSwitch(shell,0),"initialized all three workspaces");
    // ---- 1. Six directed switches with an evolved ordinary datafile --------
    check(shell.dispatch("g 5","Run") && wait(settled),"cube.fe evolved five steps");
    QTest::qWait(300);
    record("start",snapshot());
    const QList<int> order{1,2,0,2,1,0};   // E>Ed, Ed>D, D>E, E>D, D>Ed, Ed>E
    auto barGeometry=[&] {
        QList<QRect> rects;
        for(int i=0;i<3;++i)
            if(auto b=WorkspaceEvidence::barButton(shell,i); b && b->isVisible())
                rects<<QRect(b->mapTo(&shell,QPoint(0,0)),b->size());
        return rects;
    };
    QList<QRect> barRects[3];
    barRects[0]=barGeometry();
    for(int target : order) {
        const int from=WorkspaceEvidence::current(shell);
        const auto gesture=WorkspaceEvidence::userGesture(shell,target);
        const auto before=snapshot();
        const auto docsBefore=editorDocs();
        const QString name=names().value(from)+" to "+names().value(target);
        check(WorkspaceEvidence::userSwitch(shell,target),name+": switched by "+gesture.control);
        QTest::qWait(400);
        const auto after=snapshot();
        record(name+" ("+QString::number(gesture.clicks)+" clicks: "+gesture.control+")",after);
        log<<"MEASURED "<<name<<" gesture clicks "<<gesture.clicks<<'\n';
        check(after.history==before.history,name+": sends no command (history "+QString::number(before.history)+" -> "+QString::number(after.history)+")");
        check(after.modelPath==before.modelPath && after.generation==before.generation && after.revision==before.revision,
              name+": live model, generation and revision unchanged");
        check(after.designPath==before.designPath && after.designId==before.designId,
              name+": the Design document is unchanged ("+QFileInfo(before.designPath).fileName()+" -> "+QFileInfo(after.designPath).fileName()+")");
        check(editorDocs()==docsBefore,name+": the Editor's open documents are unchanged ("+docsBefore.join(",")+" -> "+editorDocs().join(",")+")");
        if(target==0) Verify::captureWindow(&shell,out,QString("switch-%1-to-evolve").arg(names().value(from).toLower()));
        check(gesture.clicks==1,name+": one click ("+QString::number(gesture.clicks)+": "+gesture.control+")");
        barRects[WorkspaceEvidence::current(shell)]=barGeometry();
    }
    {
        // Stage 2 gate: the bar's buttons are measured at the same window
        // coordinates on every page.
        bool same=!barRects[0].isEmpty() && barRects[0].size()==3;
        for(int w=0;w<3;++w) {
            QStringList text;
            for(const auto &r : barRects[w]) text<<QString("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
            log<<"MEASURED workspace buttons in "<<names().value(w)<<": "<<(text.isEmpty()?QString("none"):text.join(" | "))<<'\n';
            same=same && barRects[w]==barRects[0];
        }
        check(same,"the workspace buttons have identical window coordinates in Evolve, Editor and Design");
        auto live=shell.findChild<QLabel *>("workspaceLiveModel");
        check(live && live->isVisible() && live->accessibleName()==cube && QFileInfo(live->toolTip())==QFileInfo(shell.loadedModelPath),
              "the bar names the live model, with its full path in the tooltip ("+(live?live->accessibleName()+" / "+live->toolTip():QString("none"))+")");
    }
    // The same six switches by keyboard: Tab onto the bar, arrow keys to the
    // destination, Enter. Focus stays on the bar.
    if(WorkspaceEvidence::barButton(shell,0)) {
        // FIX-024 regression: with the window deactivated there is no focus
        // widget. Pressing a key then aborted the process with 0xC0000602;
        // the helper restores the window's focus fixture and presses it.
        WorkspaceEvidence::barButton(shell,0)->setFocus(Qt::TabFocusReason);
        QApplication::setActiveWindow(nullptr);
        QTest::qWait(50);
        const bool lost=QApplication::focusWidget()==nullptr;
        const int refocusBefore=WorkspaceEvidence::refocusCount();
        const bool pressed=WorkspaceEvidence::keyOnFocus(shell,Qt::Key_Home);
        check(lost && pressed && WorkspaceEvidence::refocusCount()==refocusBefore+1 &&
              QApplication::focusWidget()==WorkspaceEvidence::barButton(shell,0),
              "a key with no focus widget restores the bar's focus instead of aborting (FIX-024)");
        const int refocusAtStart=WorkspaceEvidence::refocusCount();
        for(int target : order) {
            const int from=WorkspaceEvidence::current(shell);
            const QString name=names().value(from)+" to "+names().value(target)+" by keyboard";
            const auto before=snapshot();
            auto start=WorkspaceEvidence::barButton(shell,from);
            start->setFocus(Qt::TabFocusReason);
            QTest::qWait(50);
            const int steps=(target-from+3)%3;
            bool keyed=true;
            for(int i=0;i<steps;++i) keyed&=WorkspaceEvidence::keyOnFocus(shell,Qt::Key_Right);
            const bool onTarget=QApplication::focusWidget()==WorkspaceEvidence::barButton(shell,target);
            keyed&=WorkspaceEvidence::keyOnFocus(shell,Qt::Key_Return);
            if(!keyed) log<<"NOTE "<<name<<": the window had no focus widget for a key\n";
            const bool switched=WorkspaceEvidence::settle(shell,target);
            const auto after=snapshot();
            record(name,after);
            check(onTarget && switched,name+": arrows reach the button and Enter switches");
            check(after.history==before.history && after.generation==before.generation && after.designId==before.designId,
                  name+": sends no command and keeps the documents");
            check(QApplication::focusWidget()==WorkspaceEvidence::barButton(shell,target),name+": focus stays on the bar");
        }
        // Left, Home and End move too; Space chooses.
        WorkspaceEvidence::barButton(shell,0)->setFocus(Qt::TabFocusReason);
        WorkspaceEvidence::keyOnFocus(shell,Qt::Key_Left);
        const bool wrapped=QApplication::focusWidget()==WorkspaceEvidence::barButton(shell,2);
        WorkspaceEvidence::keyOnFocus(shell,Qt::Key_Home);
        const bool home=QApplication::focusWidget()==WorkspaceEvidence::barButton(shell,0);
        WorkspaceEvidence::keyOnFocus(shell,Qt::Key_End);
        const bool end=QApplication::focusWidget()==WorkspaceEvidence::barButton(shell,2);
        WorkspaceEvidence::keyOnFocus(shell,Qt::Key_Space);
        const bool spaced=WorkspaceEvidence::settle(shell,2);
        check(wrapped && home && end && spaced,"Left wraps, Home and End move, Space chooses");
        // Evidence for FIX-024: how often the window lost its focus fixture
        // during the keyboard switches (another window took the foreground).
        log<<"MEASURED keyboard switches needed the focus fixture restored "
           <<(WorkspaceEvidence::refocusCount()-refocusAtStart)<<" times\n";
        WorkspaceEvidence::userSwitch(shell,0);
    } else {
        log<<"SKIP keyboard switches: this build has no workspace bar\n";
    }

    // ---- 2. A dirty Design document whose saved file is not the live model --
    const QString designFile=out.filePath("handoff-design.fe");
    QFile::remove(designFile);
    WorkspaceEvidence::quietSwitch(shell,2);
    shell.design=cleanDrop(); shell.designPath=designFile; shell.designUndo.clear(); shell.renderDesign();
    check(shell.runDesignAction("design.save") && QFile::exists(designFile),"the Design document saved as handoff-design.fe");
    check(bytesOf(designFile).contains("/* evolver-design 1") && bytesOf(designFile).contains("// >>> design vertices"),
          "handoff-design.fe carries its design and the generated model");
    {
        auto edited=shell.design; edited.name="Handoff drop edited";
        shell.applyDesignEdit(edited,"Rename");
    }
    check(!shell.designUndo.isClean(),"the Design document has unsaved changes");
    {
        const auto before=snapshot();
        record("dirty design, before Design to Evolve",before);
        check(WorkspaceEvidence::userSwitch(shell,0),"dirty Design to Evolve by the user's control");
        QTest::qWait(800); wait(settled,15000);
        const auto after=snapshot();
        record("dirty design, after Design to Evolve",after);
        check(after.history==before.history && after.modelPath==before.modelPath,
              "a switch from a dirty Design keeps the live model ("+QFileInfo(before.modelPath).fileName()+" -> "+QFileInfo(after.modelPath).fileName()+
              ", history "+QString::number(before.history)+" -> "+QString::number(after.history)+")");
        if(after.modelPath!=before.modelPath)
            log<<"CLASSIFIED incorrect model load: the switch loaded "<<QFileInfo(after.modelPath).fileName()<<" (generation "<<before.generation
               <<" -> "<<after.generation<<"); command: "<<(shell.historyRecords.isEmpty()?QString():shell.historyRecords.last().command)<<'\n';
        Verify::captureWindow(&shell,out,"dirty-design-to-evolve");
        // Return to the evolved cube for the next scenario.
        if(after.modelPath!=before.modelPath) {
            check(shell.openModel(before.modelPath,"Open") && wait(settled),"reopened cube.fe for the next scenario");
            shell.dispatch("g 5","Run"); wait(settled);
        }
    }

    // ---- 3. A saved embedded design, edited and saved again ---------------
    check(wait(settled) && shell.openModel(designFile,"Open"),"handoff-design.fe opened in Evolve");
    check(wait([&] { return settled() && QFileInfo(shell.loadedModelPath)==QFileInfo(designFile); },60000),"the engine holds handoff-design.fe");
    shell.dispatch("g 3","Run"); wait(settled);
    {
        const auto before=snapshot();
        record("embedded design, before Evolve to Design",before);
        check(WorkspaceEvidence::userSwitch(shell,2),"Evolve to Design by the user's control");
        QTest::qWait(400);
        const auto after=snapshot();
        record("embedded design, after Evolve to Design",after);
        check(after.history==before.history,"entering Design with an embedded design sends no command");
        check(shell.designPath==before.designPath || QFileInfo(shell.designPath)==QFileInfo(designFile),
              "Design shows its own draft or the embedded design of the live file");
    }
    // Edit and save the draft: the file on disk changes, the engine does not.
    if(QFileInfo(shell.designPath)!=QFileInfo(designFile)) { QString why; shell.openDesign(designFile,&why); }
    {
        auto edited=shell.design; edited.name="Handoff drop saved again";
        if(!edited.features.isEmpty()) edited.features[0].dims["height"]="1.2";
        shell.applyDesignEdit(edited,"Resize");
    }
    check(shell.runDesignAction("design.save"),"the edited design saved");
    {
        const auto before=snapshot();
        record("saved design, before Design to Evolve",before);
        check(WorkspaceEvidence::userSwitch(shell,0),"Design to Evolve after Save");
        QTest::qWait(800); wait(settled,15000);
        const auto after=snapshot();
        record("saved design, after Design to Evolve",after);
        check(after.history==before.history && after.generation==before.generation,
              "a switch after Save keeps the evolved live model (generation "+QString::number(before.generation)+" -> "+QString::number(after.generation)+
              ", history "+QString::number(before.history)+" -> "+QString::number(after.history)+")");
        if(after.history!=before.history)
            log<<"CLASSIFIED implicit apply: the switch loaded the saved file; command: "
               <<(shell.historyRecords.isEmpty()?QString():shell.historyRecords.last().command)<<'\n';
        Verify::captureWindow(&shell,out,"saved-design-to-evolve");
    }
    check(wait(settled) && shell.openModel(QDir::current().absoluteFilePath("fe/cube.fe"),"Open") && wait(settled),"cube.fe reopened");

    // ---- 4. A dirty Editor buffer ------------------------------------------
    {
        WorkspaceEvidence::quietSwitch(shell,1);
        auto ws=shell.editorWorkspace;
        QString why;
        check(ws && ws->openFile(shell.loadedModelPath,&why),why.isEmpty()?QString("cube.fe open in the Editor"):"cube.fe open in the Editor: "+why);
        const int doc=ws?ws->indexOfPath(shell.loadedModelPath):-1;
        auto ed=ws?ws->editorAt(doc):nullptr;
        if(ed) {
            ws->setCurrent(doc);
            ed->insertAt("// unsaved note\n",0,0);
            ed->setCursorPosition(3,2);
        }
        const QString text=ed?ed->text():QString();
        int line=-1,column=-1; if(ed) ed->getCursorPosition(&line,&column);
        const auto before=snapshot();
        record("dirty editor, before",before);
        check(before.editorDirty,"the Editor buffer has unsaved text");
        for(int target : {0,2,1}) {
            check(WorkspaceEvidence::userSwitch(shell,target),"dirty Editor: switch to "+names().value(target));
            QTest::qWait(300);
        }
        const auto after=snapshot();
        record("dirty editor, after a round trip",after);
        int line2=-1,column2=-1; if(ed) ed->getCursorPosition(&line2,&column2);
        check(ed && ws->currentEditor()==ed && ed->text()==text && after.editorDirty,"the dirty buffer keeps its unsaved text and stays current");
        check(line2==line && column2==column,QString("the caret is kept (%1:%2 -> %3:%4)").arg(line).arg(column).arg(line2).arg(column2));
        check(after.history==before.history && after.generation==before.generation,"the round trip sends no command");
        Verify::captureWindow(&shell,out,"dirty-editor-round-trip");
        if(ed) { ed->setText(text.mid(QString("// unsaved note\n").size())); }
    }

    // ---- 5. Programmatic transitions --------------------------------------
    {
        // Editor "select in Explore".
        WorkspaceEvidence::quietSwitch(shell,1);
        const auto before=snapshot();
        if(shell.editorWorkspace && shell.editorWorkspace->selectInExplore) shell.editorWorkspace->selectInExplore("face:1");
        QTest::qWait(800);
        const auto after=snapshot();
        record("select in Explore",after);
        check(WorkspaceEvidence::current(shell)==0,"Editor select in Explore shows Evolve");
        check(after.history==before.history && after.modelPath==before.modelPath,"select in Explore sends no model command");
    }
    {
        // Design's generated file to the Editor.
        WorkspaceEvidence::quietSwitch(shell,2);
        shell.design=cleanDrop(); shell.designPath.clear(); shell.designUndo.clear(); shell.renderDesign();
        const int docs=shell.editorWorkspace?shell.editorWorkspace->documentCount():0;
        const auto before=snapshot();
        check(shell.runDesignAction("design.study_detach"),"Design's generated datafile sent to the Editor");
        QTest::qWait(500);
        const auto after=snapshot();
        record("generated file to Editor",after);
        check(WorkspaceEvidence::current(shell)==1 && shell.editorWorkspace && shell.editorWorkspace->documentCount()==docs+1,
              "the generated file opens as a new Editor document");
        check(after.history==before.history,"the generated file is not loaded");
    }
    {
        // An external model load while Design is open, then a look at Design.
        WorkspaceEvidence::quietSwitch(shell,0);
        const QString other=out.filePath("other-model.fe");
        QFile::remove(other);
        QFile::copy(QDir::current().absoluteFilePath("fe/cube.fe"),other);
        check(wait(settled) && shell.openModel(other,"Open") && wait([&] { return settled() && QFileInfo(shell.loadedModelPath)==QFileInfo(other); }),
              "another model opened in Evolve");
        const auto before=snapshot();
        WorkspaceEvidence::userSwitch(shell,2);
        QTest::qWait(400);
        const auto after=snapshot();
        record("external load, then Design",after);
        check(after.history==before.history,"Design after an external load sends no command");
        check(after.designId==before.designId && after.designPath==before.designPath,
              QString("Design keeps its document after an external load (%1 -> %2)").arg(before.designId,after.designId));
        WorkspaceEvidence::userSwitch(shell,0);
    }

#ifdef VERIFY_WORKSPACE_CHROME
    // ---- 6. Evolve panels and drawer (Stage 3) ----------------------------
    if(auto chrome=shell.workspaceChrome; chrome && chrome->rail()) {
        // Critique F6: the rail is optional (Window > Panel rail); this stage
        // covers it, so it turns the rail on first.
        chrome->setRailEnabled(true);
        WorkspaceEvidence::quietSwitch(shell,0);
        wait(settled);
        QTest::qWait(300);
        const int historyBefore=int(shell.historyRecords.size());
        auto dockNamed=[&](const QString &name) { return shell.findChild<QDockWidget *>(name,Qt::FindDirectChildrenOnly); };
        auto row=[&](const QString &name) { return chrome->selector(name); };
        auto click=[&](QAbstractButton *b) {
            if(!b || !b->isVisible() || !b->isEnabled()) return false;
            QTest::mouseClick(b,Qt::LeftButton); QTest::qWait(120); return true;
        };
        auto openRows=[&] {
            QStringList on;
            for(const auto &name : WorkspaceChrome::primaryPanels()+WorkspaceChrome::secondaryPanels()+WorkspaceChrome::drawerPanes())
                if(auto r=row(name); r && r->isChecked()) on<<name;
            return on.join(",");
        };
        auto dockedOpen=[&](const QStringList &names) {
            QStringList on;
            for(const auto &name : names) if(auto d=dockNamed(name); d && !d->isFloating() && !d->isHidden()) on<<name;
            return on;
        };
        const QStringList panels=WorkspaceChrome::primaryPanels()+WorkspaceChrome::secondaryPanels();
        check(chrome->rail()->isVisible() && chrome->strip()->isVisible(),"Evolve shows the panel rail and the Console/History strip");
        Verify::captureWindow(&shell,out,"evolve-rail-default");
        {
            QStringList labels; bool all=true;
            for(const auto &name : panels) { auto r=row(name); all=all && r && r->isVisible(); labels<<(r?r->text():name+"?"); }
            log<<"MEASURED rail rows: "<<labels.join(" | ")<<'\n';
            check(all && labels.mid(0,4)==QStringList{"Inspector","Evolution","Mesh","Selection"},
                  "the rail lists Inspector, Evolution, Mesh and Selection first, then "+labels.mid(4).join(", "));
        }
        check(dockedOpen(panels).size()==1 && dockedOpen(WorkspaceChrome::drawerPanes()).size()==1,
              "one docked panel and one drawer pane are open ("+dockedOpen(panels).join(",")+" / "+dockedOpen(WorkspaceChrome::drawerPanes()).join(",")+")");
        QStringList shownTabs;
        for(auto bar : shell.findChildren<QTabBar *>(QString(),Qt::FindDirectChildrenOnly)) if(bar->isVisible() && shell.rect().intersects(bar->geometry()))
            for(int i=0;i<bar->count();++i) shownTabs<<bar->tabText(i)+QString("@%1,%2 %3x%4").arg(bar->x()).arg(bar->y()).arg(bar->width()).arg(bar->height());
        check(shownTabs.isEmpty(),"no Qt dock tab bar is shown in Evolve"+(shownTabs.isEmpty()?QString():" ("+shownTabs.join("|")+")"));
        // One click opens each panel from the docked arrangement, and the
        // rail's rows do not move.
        QList<QRect> rowRects;
        for(const auto &name : panels) if(auto r=row(name)) rowRects<<QRect(r->mapTo(&shell,QPoint()),r->size());
        bool each=true,still=true; QStringList misses;
        for(const auto &name : panels) {
            auto d=dockNamed(name);
            const bool clicked=click(row(name));
            const bool open=clicked && d && d->isVisible() && !d->isHidden() && dockedOpen(panels)==QStringList{name} && row(name)->isChecked();
            if(!open) { each=false; misses<<name+" ("+openRows()+")"; }
            QList<QRect> now;
            for(const auto &n : panels) if(auto r=row(n)) now<<QRect(r->mapTo(&shell,QPoint()),r->size());
            still=still && now==rowRects;
        }
        check(each,"one click on each rail row opens that panel and replaces the open one"+(misses.isEmpty()?QString():" (missed "+misses.join(", ")+")"));
        check(still,"the rail's rows keep their window coordinates while panels change");
        auto panelToggle=[&]() -> QToolButton * {
            auto active=chrome->activePanel();
            return active?active->findChild<QToolButton *>("panelCollapse"):nullptr;
        };
        auto drawerToggle=shell.findChild<QToolButton *>("drawerCollapse");
        {
            // From a collapsed panel area and a collapsed drawer, one click
            // opens each primary panel and either drawer pane.
            QStringList missed;
            for(const auto &name : WorkspaceChrome::primaryPanels()) {
                if(!chrome->panelCollapsed()) click(panelToggle());
                const bool collapsed=chrome->panelCollapsed();
                if(!collapsed || !click(row(name)) || dockedOpen(panels)!=QStringList{name}) missed<<name;
            }
            for(const auto &name : WorkspaceChrome::drawerPanes()) {
                if(!chrome->drawerCollapsed()) click(drawerToggle);
                const bool collapsed=chrome->drawerCollapsed();
                if(!collapsed || !click(row(name)) || dockedOpen(WorkspaceChrome::drawerPanes())!=QStringList{name}) missed<<name;
            }
            check(missed.isEmpty(),"from a collapsed panel area or drawer, one click opens each of Inspector, Evolution, Mesh, Selection, Console and History"+(missed.isEmpty()?QString():" (missed "+missed.join(",")+")"));
        }
        // The spec's first scenario: Mesh, collapse, Inspector; collapse the
        // drawer, History.
        click(row("mesh"));
        Verify::captureWindow(&shell,out,"evolve-rail-mesh");
        check(click(panelToggle()) && chrome->panelCollapsed() && dockedOpen(panels).isEmpty() && row("mesh")->isVisible() && !row("mesh")->isChecked(),
              "Collapse panel hides the panel and leaves the rail's selectors");
        const int wideViewport=shell.viewport->width();
        auto drawerMenu=shell.findChild<QMenu *>("windowDrawerMenu");
        const auto drawerActions=drawerMenu?drawerMenu->actions():QList<QAction *>{};
        const auto showPanel=std::find_if(drawerActions.cbegin(),drawerActions.cend(),
            [](QAction *action) { return action->text()=="Show panel"; });
        check(showPanel!=drawerActions.cend(),"Window > Drawer offers Show panel");
        check(click(row("inspector")) && dockNamed("inspector")->isVisible() && dockedOpen(panels)==QStringList{"inspector"},
              "after collapse, one click on Inspector opens it");
        log<<"MEASURED viewport width collapsed "<<wideViewport<<" with Inspector "<<shell.viewport->width()<<'\n';
        check(click(drawerToggle) && chrome->drawerCollapsed() && row("console")->isVisible() && row("history")->isVisible(),
              "Collapse drawer hides Console and History and keeps both selectors on the bottom edge");
        Verify::captureWindow(&shell,out,"evolve-drawer-collapsed");
        check(click(row("history")) && dockNamed("history")->isVisible() && dockNamed("console")->isHidden(),
              "after collapse, one click on History opens it");
        check(click(row("console")) && dockNamed("console")->isVisible() && dockNamed("history")->isHidden(),
              "one click on Console replaces History");
        // The local button disappears with the panel. Window > Drawer
        // retains the action that restores the last open panel.
        click(row("evolution"));
        click(panelToggle());
        const bool canShow=showPanel!=drawerActions.cend() && (*showPanel)->text()=="Show panel";
        if(canShow) (*showPanel)->trigger();
        QTest::qWait(150);
        check(canShow && dockedOpen(panels)==QStringList{"evolution"},"Show panel reopens the collapsed Evolution panel");
        // Ctrl+L opens Console and puts the caret in its input, from a
        // collapsed drawer.
        click(drawerToggle);
        shell.viewport->setFocus(); QTest::qWait(50);
        QTest::keyClick(&shell,Qt::Key_L,Qt::ControlModifier); QTest::qWait(200);
        check(dockNamed("console")->isVisible() && shell.input->hasFocus(),"Ctrl+L opens the Console from a collapsed drawer and focuses its input");
        // A closed panel clears its row.
        click(row("selection"));
        dockNamed("selection")->close(); QTest::qWait(150);
        check(!row("selection")->isChecked(),"closing the Selection panel clears its row");
        // A floating panel is raised in place and leaves the docked panel.
        click(row("inspector"));
        auto files=dockNamed("files");
        files->setFloating(true); files->show(); QTest::qWait(200);
        files->move(shell.geometry().center()-QPoint(150,100)); QTest::qWait(150);
        const QRect floatAt=files->geometry();
        files->hide(); QTest::qWait(100);
        check(click(row("files")) && files->isVisible() && files->isFloating() && files->geometry()==floatAt &&
              dockedOpen(panels)==QStringList{"inspector"} && row("files")->isChecked() && row("inspector")->isChecked(),
              "a rail click shows a floating panel where it was and keeps the docked panel");
        files->setFloating(false); QTest::qWait(150);
        click(row("inspector"));
        // Keyboard: Tab to a row, arrows move, Enter opens. The floating
        // panel took the active window; give it back first.
        WorkspaceEvidence::activate(shell); QTest::qWait(100);
        row("inspector")->setFocus(Qt::TabFocusReason); QTest::qWait(30);
        auto focused=[&] { auto w=QApplication::focusWidget(); return w?w:static_cast<QWidget *>(row("inspector")); };
        QTest::keyClick(focused(),Qt::Key_Down);
        const bool down=QApplication::focusWidget()==row("evolution");
        QTest::keyClick(focused(),Qt::Key_Down);
        QTest::keyClick(focused(),Qt::Key_Return);
        QTest::qWait(150);
        check(down && dockedOpen(panels)==QStringList{"mesh"} && QApplication::focusWidget()==row("mesh"),
              "Down moves between rail rows and Enter opens the focused panel");
        check(int(shell.historyRecords.size())==historyBefore,"opening, collapsing and closing panels sends no command");
        // A layout saved before the redesign: every panel open in one tab
        // group, and a detached panel. Restoring it keeps the current tab.
        {
            const QByteArray now=shell.saveState();
            for(const auto &name : panels) dockNamed(name)->show();
            dockNamed("evolution")->raise();
            dockNamed("history")->show();
            dockNamed("checkpoints")->setFloating(true);
            const QByteArray old=shell.saveState();   // before the deferred normalisation
            QTest::qWait(200);
            shell.restoreState(old);
            chrome->restored();
            QTest::qWait(200);
            log<<"MEASURED restored old layout: docked open "<<dockedOpen(panels).join(",")<<", floating checkpoints "
               <<dockNamed("checkpoints")->isFloating()<<'\n';
            check(dockedOpen(panels).size()==1 && dockedOpen(WorkspaceChrome::drawerPanes()).size()==1,
                  "an old all-tabs layout restores with one docked panel and one drawer pane");
            check(click(row("mesh")) && dockedOpen(panels)==QStringList{"mesh"},"after the old layout, one click opens Mesh");
            // Each primary panel and either drawer pane from the restored
            // layout, restoring it again before each click.
            QStringList missed;
            for(const auto &name : WorkspaceChrome::primaryPanels()+WorkspaceChrome::drawerPanes()) {
                shell.restoreState(old); chrome->restored(); QTest::qWait(150);
                const auto group=WorkspaceChrome::drawerPanes().contains(name)?WorkspaceChrome::drawerPanes():panels;
                if(!click(row(name)) || dockedOpen(group)!=QStringList{name}) missed<<name;
            }
            check(missed.isEmpty(),"from the restored old layout, one click opens each of Inspector, Evolution, Mesh, Selection, Console and History"+(missed.isEmpty()?QString():" (missed "+missed.join(",")+")"));
            shell.restoreState(old); chrome->restored(); QTest::qWait(150);
            check(click(row("checkpoints")) && dockNamed("checkpoints")->isVisible() && dockNamed("checkpoints")->isFloating(),
                  "the detached Checkpoints panel opens where it floats");
            dockNamed("checkpoints")->setFloating(false);
            shell.restoreState(now); chrome->restored(); QTest::qWait(150);
        }
        // Reset layout restores the default arrangement and keeps history.
        shell.resetLayout(); QTest::qWait(300);
        check(dockedOpen(panels)==QStringList{"inspector"} && dockedOpen(WorkspaceChrome::drawerPanes())==QStringList{"console"} &&
              int(shell.historyRecords.size())==historyBefore,"Reset layout opens Inspector and Console and keeps the command history");
        check(click(row("advancedAnalysis")) && dockNamed("advancedAnalysis")->isVisible(),"after Reset layout, one click opens Advanced Analysis");
        // History double-click replay sends exactly one recorded command.
        click(row("history"));
        wait(settled);
        QTest::qWait(250);
        auto list=shell.historyList;
        const int records=int(shell.historyRecords.size());
        QListWidgetItem *item=nullptr;
        for(int i=list?list->count()-1:-1;i>=0;--i) if(list->item(i)->data(Qt::UserRole).toString().startsWith("g ")) { item=list->item(i); break; }
        const QString replay=item?item->data(Qt::UserRole).toString():QString();
        int doubleClicks=0;
        if(list) QObject::connect(list,&QListWidget::itemDoubleClicked,&shell,[&doubleClicks](QListWidgetItem *) { ++doubleClicks; });
        if(item) {
            list->scrollToItem(item);
            const QRect r=list->visualItemRect(item);
            // The press/release/double-click/release sequence a real double
            // click produces (as verify_modeltree sends it).
            const QPoint c=r.center(),g=list->viewport()->mapToGlobal(c);
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease,QEvent::MouseButtonDblClick,QEvent::MouseButtonRelease}) {
                QMouseEvent e(type,c,g,Qt::LeftButton,type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(list->viewport(),&e);
            }
        }
        wait(settled);
        QTest::qWait(300);
        check(item && int(shell.historyRecords.size())==records+1 && shell.historyRecords.last().command==replay &&
              shell.historyRecords.last().origin=="History",
              "double-clicking "+replay+" in History sends that one command ("+QString::number(records)+" -> "+QString::number(shell.historyRecords.size())+
              (doubleClicks!=1?QString(", %1 double clicks").arg(doubleClicks):QString())+")");
        // Editor and Design have no rail or strip.
        for(int target : {1,2}) {
            WorkspaceEvidence::userSwitch(shell,target);
            check(!chrome->rail()->isVisible() && !chrome->strip()->isVisible(),names().value(target)+" shows no Evolve rail or strip");
        }
        WorkspaceEvidence::userSwitch(shell,0);
        check(chrome->rail()->isVisible() && chrome->strip()->isVisible() && dockedOpen(panels).size()==1,
              "back in Evolve the rail, the strip and one panel return");
        click(row("inspector")); click(row("console"));
    } else {
        log<<"SKIP Evolve panel rail: this build has none\n";
    }
#else
    log<<"SKIP Evolve panel rail: this build has none\n";
#endif

    // ---- 7. Design document strip and task row (Stage 4) ------------------
    WorkspaceEvidence::userSwitch(shell,2);
    wait([&] { return shell.designMode && shell.ribbon; });
    QTest::qWait(300);
    if(auto ribbon=shell.ribbon; ribbon && ribbon->findChild<QWidget *>("designDocumentStrip")) {
        const int historyBefore=int(shell.historyRecords.size());
        auto strip=ribbon->findChild<QWidget *>("designDocumentStrip");
        auto taskRow=ribbon->findChild<QWidget *>("designTaskRow");
        auto taskTabs=ribbon->findChild<QTabBar *>("designRibbonTabs");
        auto bar=shell.findChild<QWidget *>("workspaceBar");
        auto at=[&](QWidget *w) { return w?QRect(w->mapTo(&shell,QPoint()),w->size()):QRect(); };
        auto clickTask=[&](const QString &name) {
            for(int i=0;taskTabs && i<taskTabs->count();++i)
                if(taskTabs->tabText(i)==name && taskTabs->isTabVisible(i)) {
                    QTest::mouseClick(taskTabs,Qt::LeftButton,Qt::NoModifier,taskTabs->tabRect(i).center());
                    QTest::qWait(150);
                    return true;
                }
            return false;
        };
        auto rectText=[](const QRect &r) { return QString("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); };
        auto shown=[&](QWidget *w) { return w && w->isVisible() && !w->visibleRegion().isEmpty(); };
        check(!shell.findChild<QToolButton *>("ribbonWorkspace"),"the Design ribbon has no workspace selector");
        log<<"MEASURED header "<<rectText(at(bar))<<" strip "<<rectText(at(strip))
           <<" task row "<<rectText(at(taskRow))<<'\n';
        check(bar && strip && taskRow && at(bar).bottom()<at(strip).top() && at(strip).bottom()<at(taskRow).top(),
              "the workspace bar, the document strip and the task row stack in that order");
        // The strip: name, disk state and Save, Undo, Redo.
        QStringList inStrip;
        for(const QString id : {"design.save","design.undo","design.redo"})
            if(auto b=ribbon->button(id); b && strip->isAncestorOf(b) && b->isVisible()) inStrip<<id.mid(7);
        const QString expectedName=shell.designPath.isEmpty()?(shell.design.name.isEmpty()?QString("Untitled"):shell.design.name)
                                                              :QFileInfo(shell.designPath).fileName();
        const bool clean=!shell.designPath.isEmpty() && shell.designUndo.isClean();
        check(ribbon->documentName()==expectedName && ribbon->documentState()==(clean?"Saved":"Unsaved") && inStrip.size()==3,
              "the document strip shows "+ribbon->documentName()+", "+ribbon->documentState()+" and "+inStrip.join(", "));
        auto nameLabel=ribbon->findChild<QLabel *>("ribbonDocument");
        check(nameLabel && nameLabel->toolTip().contains(QFileInfo(shell.designPath).fileName()) && nameLabel->focusPolicy()!=Qt::NoFocus,
              "the strip's name keeps the full path in its tooltip and takes keyboard focus");
        // An edit marks the document Unsaved; the strip's Undo restores Saved.
        {
            const QString nameBefore=shell.design.name;
            auto edited=shell.design; edited.name+=" (edited)";
            shell.applyDesignEdit(edited,"rename design");
            QTest::qWait(100);
            const QString dirtyState=ribbon->documentState();
            auto undo=ribbon->button("design.undo");
            if(undo) QTest::mouseClick(undo,Qt::LeftButton);
            QTest::qWait(150);
            check(dirtyState=="Unsaved" && ribbon->documentState()==(clean?"Saved":"Unsaved") && shell.design.name==nameBefore,
                  "an edit shows Unsaved and one click on the strip's Undo restores "+ribbon->documentState());
        }
        // The task row is Ribbon::build's tabs; SKETCH appears only while a sketch is open.
        QStringList built,visible;
        for(const auto &tab : Ribbon::build(Actions::all())) if(!tab.contextual) built<<tab.name;
        for(int i=0;taskTabs && i<taskTabs->count();++i) if(taskTabs->isTabVisible(i)) visible<<taskTabs->tabText(i);
        log<<"MEASURED task row: "<<visible.join(" | ")<<'\n';
        check(visible==built && built.size()==6,"the task row is Ribbon::build's six tasks: "+visible.join(", "));
        // One click on each task opens it and raises its panel.
        const QList<QPair<QString,QDockWidget *>> tasks={{"DESIGN",shell.propertiesDock},{"FLUID",shell.designFluidDock},
            {"MESH",shell.designMeshDock},{"STUDY",shell.designStudyDock},{"RESULTS",shell.designResultsDock},{"RESEARCH",shell.designResearchDock}};
        QStringList missed;
        for(const auto &task : tasks)
            if(!clickTask(task.first) || ribbon->currentTab()!=task.first || !shown(task.second)) missed<<task.first;
        check(missed.isEmpty(),"one click on each task opens it and raises its panel"+(missed.isEmpty()?QString():" (missed "+missed.join(", ")+")"));
        // Raising a panel selects its task.
        missed.clear();
        for(const auto &task : tasks) {
            clickTask(task.first=="DESIGN"?"FLUID":"DESIGN");
            task.second->raise(); QTest::qWait(150);
            if(ribbon->currentTab()!=task.first) missed<<task.first;
        }
        check(missed.isEmpty(),"raising each task's panel selects that task"+(missed.isEmpty()?QString():" (missed "+missed.join(", ")+")"));
        // Research: its page and panel.
        clickTask("RESEARCH");
        int researchButtons=0;
        for(auto b : ribbon->findChildren<QToolButton *>()) if(b->objectName().startsWith("ribbon_") && b->isVisible() && b->isEnabled() && !strip->isAncestorOf(b)) ++researchButtons;
        check(ribbon->currentTab()=="RESEARCH" && shown(shell.designResearchDock) && researchButtons>0,
              QString("Research shows its panel and %1 enabled commands").arg(researchButtons));
        // Sketch entry and a direct Finish sketch from any task.
        clickTask("DESIGN");
        auto finish=ribbon->findChild<QToolButton *>("ribbonFinishSketch");
        check(finish && !finish->isVisible(),"Finish sketch is hidden while no sketch is open");
        const int undoBeforeSketch=shell.designUndo.index();
        if(auto create=ribbon->button("design.sketch_new")) QTest::mouseClick(create,Qt::LeftButton);
        QTest::qWait(200);
        if(auto plane=shell.findChild<QPushButton *>("sketchPlaneXY"); plane && plane->isVisible()) QTest::mouseClick(plane,Qt::LeftButton);
        wait([&] { return !shell.sketchEditing.isEmpty(); },5000);
        QTest::qWait(200);
        visible.clear();
        for(int i=0;taskTabs && i<taskTabs->count();++i) if(taskTabs->isTabVisible(i)) visible<<taskTabs->tabText(i);
        check(!shell.sketchEditing.isEmpty() && visible.contains("SKETCH") && ribbon->currentTab()=="SKETCH" && finish && finish->isVisible(),
              "Create sketch on XY opens the SKETCH task and shows Finish sketch ("+visible.join(", ")+")");
        missed.clear();
        for(const auto &task : tasks) { clickTask(task.first); if(!finish || !finish->isVisible()) missed<<task.first; }
        check(missed.isEmpty() && !shell.sketchEditing.isEmpty(),"Finish sketch stays one click away on every task while sketching"+(missed.isEmpty()?QString():" (missed "+missed.join(", ")+")"));
        if(finish) QTest::mouseClick(finish,Qt::LeftButton);
        QTest::qWait(200);
        visible.clear();
        for(int i=0;taskTabs && i<taskTabs->count();++i) if(taskTabs->isTabVisible(i)) visible<<taskTabs->tabText(i);
        check(shell.sketchEditing.isEmpty() && !visible.contains("SKETCH") && finish && !finish->isVisible(),
              "one click on Finish sketch closes the sketch and the SKETCH task");
        while(shell.designUndo.index()>undoBeforeSketch) { shell.designUndo.undo(); QTest::qWait(50); }
        // The feature history stays beside the viewport; a click edits a feature.
        auto features=shell.historyBar;
        const auto document=shell.design.serialize();
        bool opened=false,cancelled=false;
        if(features && features->count()>0) {
            int index=0;
            for(int i=0;i<features->count();++i) if(shell.design.feature(features->idAt(i))) { index=i; break; }
            const QPoint c=features->itemRect(index).center();
            QTest::mouseClick(features,Qt::LeftButton,Qt::NoModifier,c);
            opened=wait([&] { return bool(shell.commandDialog); },3000);
            if(auto dialog=shell.commandDialog) if(auto cancel=dialog->findChild<QPushButton *>("commandDialogCancel")) {
                QTest::mouseClick(cancel,Qt::LeftButton);
                cancelled=wait([&] { return !shell.commandDialog; },3000);
            }
        }
        check(shown(features) && (!shell.historyDock || !shown(shell.historyDock)),
              "the feature history is shown under the Design viewport and Evolve's command History is not");
        check(opened && cancelled && shell.design.serialize()==document,
              "one click on a feature in the feature history opens its edit dialog, and Cancel leaves the document unchanged");
        // A detached panel: Float panel, the task raises it, Float panel docks it again.
        clickTask("DESIGN");
        QToolButton *floatButton=nullptr;
        if(auto title=shell.propertiesDock->titleBarWidget())
            for(auto b : title->findChildren<QToolButton *>()) if(b->accessibleName()=="Float panel") floatButton=b;
        if(floatButton) QTest::mouseClick(floatButton,Qt::LeftButton);
        QTest::qWait(300);
        const bool detached=shell.propertiesDock->isFloating();
        clickTask("FLUID"); clickTask("DESIGN");
        const bool raised=shell.propertiesDock->isVisible() && ribbon->currentTab()=="DESIGN";
        if(floatButton) QTest::mouseClick(floatButton,Qt::LeftButton);
        QTest::qWait(300);
        log<<"MEASURED Float panel button "<<(floatButton?"found":"missing")<<", detached "<<detached<<", raised "<<raised
           <<", floating after "<<shell.propertiesDock->isFloating()<<", shown "<<shown(shell.propertiesDock)
           <<", visible "<<shell.propertiesDock->isVisible()<<", area "<<int(shell.dockWidgetArea(shell.propertiesDock))
           <<", at "<<rectText(at(shell.propertiesDock))<<", tabbed with "<<shell.tabifiedDockWidgets(shell.propertiesDock).size()<<'\n';
        check(detached && raised && !shell.propertiesDock->isFloating() && shown(shell.propertiesDock),
              "Properties detaches with Float panel, its task shows it while floating, and Float panel docks it again");
        check(int(shell.historyRecords.size())==historyBefore,"the document strip, tasks, sketch and feature history send no engine command");
        Verify::captureWindow(&shell,out,"design-strip-tasks");

        // ---- Editor: groups under the common header, and the debug input --
        WorkspaceEvidence::userSwitch(shell,1);
        const QSize size=shell.size();
        shell.resize(1280,800); QTest::qWait(400);
        auto editorRibbon=shell.findChild<QWidget *>("editorRibbon");
        // Each group is shown whole or, when the row is too narrow, folded
        // into its menu button (QA-004), as at origin/main.
        QStringList groups,folded,clipped;
        for(auto g : shell.findChildren<QWidget *>()) {
            const QString name=g->objectName();
            const bool whole=name.startsWith("ribbonGroup_Editor_"),fold=name.startsWith("ribbonCollapsed_Editor_");
            if(!(whole||fold) || !g->isVisible()) continue;
            (whole?groups:folded)<<name.mid(whole?19:23);
            if(at(g).right()>=shell.width()) clipped<<name;
        }
        log<<"MEASURED Editor ribbon "<<rectText(at(editorRibbon))<<" groups "<<groups.join(" | ")<<" folded "<<folded.join(" | ")<<'\n';
        check(editorRibbon && editorRibbon->isVisible() && at(editorRibbon).top()-at(bar).bottom()<=2,
              "the Editor's ribbon sits directly under the common header");
        check(groups.size()+folded.size()==6 && clipped.isEmpty(),
              "all six Editor groups are reachable at 1280x800, whole or folded into their menu: "+(groups+folded).join(", "));
        shell.resize(size); QTest::qWait(300);
        // The Debug prompt: the Editor's Console tab offers its replies.
        const QString script=out.filePath("nav-debug.cmd");
        { QFile f(script); if(f.open(QIODevice::WriteOnly|QIODevice::Text)) f.write("navproc := {\n  printf \"first\\n\";\n  printf \"second\\n\";\n}\n"); }
        shell.dispatch("read \""+QDir::fromNativeSeparators(script)+"\"","Navigation script"); wait(settled);
        shell.dispatch("breakpoint navproc 3","Navigation breakpoint"); wait(settled);
        shell.dispatch("navproc","Navigation call");
        const bool atDebug=wait([&] { return !engine.inputContext().isEmpty() && engine.promptFor().startsWith("Debug"); },15000);
        QTest::qWait(300);
        auto bottom=shell.findChild<QTabWidget *>("ideBottom");
        if(bottom) for(int i=0;i<bottom->count();++i) if(bottom->tabText(i)=="Console") QTest::mouseClick(bottom->tabBar(),Qt::LeftButton,Qt::NoModifier,bottom->tabBar()->tabRect(i).center());
        QTest::qWait(200);
        auto debugBar=shell.findChild<QWidget *>("ideDebugBar");
        auto cont=shell.findChild<QToolButton *>("ideDebugContinue");
        const bool inputShown=shown(shell.input) && shell.input->isEnabled();
        check(atDebug && shown(debugBar) && inputShown,"at the Debug prompt the Editor's Console tab shows the debug replies and the command input");
        if(cont) QTest::mouseClick(cont,Qt::LeftButton);
        check(wait(settled,15000) && engine.inputContext().isEmpty(),"one click on Continue (q) returns the engine to its main prompt");
        WorkspaceEvidence::userSwitch(shell,0);
    } else {
        log<<"SKIP Design document strip: this build has none\n";
    }


    // ---- 8. Apply and open Evolve (Stage 5) -------------------------------
    WorkspaceEvidence::userSwitch(shell,2);
    wait([&] { return shell.designMode && shell.ribbon; });
    if(auto ribbon=shell.ribbon; ribbon && ribbon->findChild<QToolButton *>("ribbonApplyOpenEvolve")) {
        auto button=[&](const char *name) { return ribbon->findChild<QToolButton *>(name); };
        auto applyOpen=button("ribbonApplyOpenEvolve");
        auto cancelApply=button("ribbonCancelApply");
        auto shown=[&](QWidget *w) { return w && w->isVisible() && !w->visibleRegion().isEmpty(); };
        // The history records sent since `from` that name `file`.
        auto loadsOf=[&](int from,const QString &file) {
            int n=0;
            for(int i=from;i<shell.historyRecords.size();++i) if(shell.historyRecords[i].command.contains(file)) ++n;
            return n;
        };
        auto sentSince=[&](int from) {
            QStringList sent;
            for(int i=from;i<shell.historyRecords.size();++i) sent<<shell.historyRecords[i].command.left(60);
            return sent.join(" | ");
        };
        auto resolved=[&] { return !shell.handoff.pending(); };
        auto quiet=[&] { return resolved() && settled() && !shell.studyValidation; };
        auto toDesign=[&] { WorkspaceEvidence::userSwitch(shell,2); wait([&] { return shell.designMode; }); QTest::qWait(150); shell.refreshWorkspaceBar(); };
        auto saveAs=[&](Fluid::FluidDesign d,const QString &path) {
            QFile::remove(path);
            shell.design=d; shell.designPath=path; shell.designUndo.clear(); shell.renderDesign();
            const bool saved=shell.runDesignAction("design.save") && QFile::exists(path);
            shell.refreshWorkspaceBar();
            return saved;
        };
        auto same=[](const QString &a,const QString &b) { return !a.isEmpty() && QFileInfo(a)==QFileInfo(b); };
        auto strip=[&] {
            return ribbon->documentState()+" / "+ribbon->applyState()+" / "+ribbon->liveRelation();
        };

        // A. Success: one double click submits one load and shows Evolve.
        WorkspaceEvidence::userSwitch(shell,0); wait(settled);
        // The engine segfaults (signal 11) when a datafile is loaded while a
        // breakpoint set by the debug check above is still listed; the state
        // it publishes after the load most likely reads the replaced
        // procedure (src/bridge.c add_breakpoints). src/ is unchanged on this
        // branch, so main's engine does the same. Clear the breakpoints first.
        shell.dispatch("unset breakpoints","Navigation breakpoints cleared"); wait(settled);
        check(shell.openModel(cubePath,"Open") && wait([&] { return settled() && same(shell.loadedModelPath,cubePath); },60000),
              "Stage 5: cube.fe is the live model");
        toDesign();
        const QString applied=out.filePath("apply-drop.fe");
        auto drop=cleanDrop(); drop.name="Apply drop";
        check(saveAs(drop,applied),"the Design document saved as apply-drop.fe");
        log<<"MEASURED strip before Apply: "<<strip()<<'\n';
        check(ribbon->documentState()=="Saved" && ribbon->applyState()=="Not applied" &&
              ribbon->liveRelation()=="Evolve is running a different cube.fe",
              "before Apply the strip reads Saved and Not applied, and names cube.fe as another file");
        check(shown(button("ribbonOpenDesign")) && shown(button("ribbonNewDesign")) && !shown(button("ribbonOpenEmbeddedDesign")),
              "with another file live, the strip offers Open design and New design");
        check(shown(applyOpen) && applyOpen->isEnabled() && !shown(cancelApply),"Apply and open Evolve is offered for the saved design");
        check(shell.dispatch("print 1","Apply busy check") &&
              !shell.applyAndOpenEvolve("Design") && shell.studyStatus.contains("The engine is busy") &&
              shell.studyStatus.contains("then click Apply again") && !shell.studyValidation &&
              wait(settled),
              "Apply explains an in-flight command and can be retried when the engine is ready");
        int before=int(shell.historyRecords.size());
        quint64 generation=engine.stateGeneration;
        // A real double click through the window (press, release, press,
        // release); the widget overload sends no releases, so no click.
        QTest::mouseDClick(shell.windowHandle(),Qt::LeftButton,Qt::NoModifier,applyOpen->mapTo(&shell,applyOpen->rect().center()));
        // The ribbon's click reaches the shell through its action route; the
        // request is pending once that has run.
        wait([&] { return shell.handoff.pending(); },2000);
        const bool running=shell.handoff.pending() && !applyOpen->isEnabled() && shown(cancelApply);
        QString why;
        const bool second=shell.applyAndOpenEvolve("Design",&why);
        check(running && !second && why.contains("already running"),
              "a double click starts one request: Apply is disabled and Cancel shown while it runs, and a second request is refused ("+why+")");
        check(wait(quiet,90000),"the Apply request resolves");
        log<<"MEASURED Apply sent: "<<sentSince(before)<<"; message "<<shell.handoffMessage<<'\n';
        check(shell.workspace()==Shell::Workspace::Evolve && same(shell.loadedModelPath,applied) && engine.stateGeneration>generation,
              "Apply and open Evolve applies apply-drop.fe and then shows Evolve with it live");
        check(loadsOf(before,"apply-drop.fe")==1,QString("one click submitted one load of apply-drop.fe (%1)").arg(loadsOf(before,"apply-drop.fe")));
        check(shell.handoffMessage=="Applied apply-drop.fe." && shell.transcript->toPlainText().contains("[Apply and open Evolve: Applied apply-drop.fe.]"),
              "the transcript and the status bar say Applied apply-drop.fe.");
        Verify::captureWindow(&shell,out,"apply-open-evolve-applied");

        // A stale completion cannot move the user: evolving the applied model
        // from Design keeps Design, and the binding stays Applied.
        toDesign();
        log<<"MEASURED strip after Apply: "<<strip()<<'\n';
        check(ribbon->documentState()=="Saved" && ribbon->applyState()=="Applied" &&
              ribbon->liveRelation()=="Live model apply-drop.fe is this design" && !shown(button("ribbonNewDesign")),
              "back in Design the strip reads Saved and Applied, and the live model is this design");
        Verify::captureWindow(&shell,out,"design-applied");
        generation=engine.stateGeneration;
        // Evolving changes the model's revision; its generation changes only
        // when a model is loaded.
        const quint64 revision=engine.stateRevision;
        shell.dispatch("g 2","Stage 5 evolve"); wait(settled);
        QTest::qWait(300); shell.refreshWorkspaceBar();
        check(shell.designMode && engine.stateGeneration==generation && engine.stateRevision>revision && ribbon->applyState()=="Applied",
              "evolving after Apply keeps Design shown and the binding Applied");

        // Unsaved and Changed since apply are separate facts.
        {   auto edited=shell.design; edited.features[0].dims["width"]="1.2";
            shell.applyDesignEdit(edited,"Widen"); QTest::qWait(100); shell.refreshWorkspaceBar(); }
        const QString editedState=ribbon->documentState(),editedApply=ribbon->applyState();
        shell.runDesignAction("design.save"); QTest::qWait(100); shell.refreshWorkspaceBar();
        log<<"MEASURED strip after an edit: "<<editedState<<" / "<<editedApply<<"; after Save: "<<strip()<<'\n';
        check(editedState=="Unsaved" && editedApply=="Changed since apply" &&
              ribbon->documentState()=="Saved" && ribbon->applyState()=="Changed since apply" &&
              ribbon->liveRelation()=="Live model apply-drop.fe holds an earlier version",
              "an edit reads Unsaved and Changed since apply; after Save it reads Saved and still Changed since apply");
        Verify::captureWindow(&shell,out,"design-changed-since-apply");

        // B. Failure: the disposable engine rejects the design; nothing loads.
        const QString broken=out.filePath("apply-broken.fe");
        auto bad=cleanDrop(); bad.name="Apply broken"; bad.userText="stage5_not_a_keyword 1\n";
        check(saveAs(bad,broken),"a design with an invalid datafile line saved as apply-broken.fe");
        before=int(shell.historyRecords.size());
        const QString liveBefore=shell.loadedModelPath; const QString brokenId=shell.design.id;
        QTest::mouseClick(applyOpen,Qt::LeftButton);
        check(wait(quiet,90000),"the rejected Apply resolves");
        log<<"MEASURED rejected Apply: "<<shell.handoffMessage<<" | study "<<shell.studyStatus.left(160)<<" | sent "<<sentSince(before)<<'\n';
        check(shell.designMode && shell.loadedModelPath==liveBefore && loadsOf(before,"apply-broken.fe")==0 &&
              shell.design.id==brokenId && shell.handoffMessage.startsWith("Apply of apply-broken.fe failed"),
              "a design the disposable engine rejects loads nothing: Design stays with its document and apply-drop.fe stays live");
        check(shell.studyStatus.contains("Generated datafile line") && shell.studyStatus.contains("Detach"),
              "rejected Apply shows the diagnostic location and how to inspect the generated source");
        check(ribbon->applyState()=="Not applied" && ribbon->liveRelation()=="Evolve is running a different apply-drop.fe" &&
              shown(button("ribbonOpenEmbeddedDesign")) && shown(applyOpen) && applyOpen->isEnabled(),
              "after the failure the strip offers the live datafile's own design, and Apply is offered again");
        // Open its design: the ordinary Open design path for the live file.
        QTest::mouseClick(button("ribbonOpenEmbeddedDesign"),Qt::LeftButton);
        QTest::qWait(300); shell.refreshWorkspaceBar();
        check(same(shell.designPath,applied) && shell.design.id==shell.liveDesignId && shell.designUndo.isClean() &&
              ribbon->applyState()=="Changed since apply",
              "one click on Open its design opens apply-drop.fe's design, and it reads Changed since apply");

        // C. Cancel and Stop while it validates: nothing loads.
        before=int(shell.historyRecords.size());
        QTest::mouseClick(applyOpen,Qt::LeftButton);
        const bool cancelValidating=shell.handoff.pending() && shell.handoff.currentPhase()==Handoff::Phase::Validating;
        QTest::mouseClick(cancelApply,Qt::LeftButton);
        const bool cancelled=resolved() && !shell.studyValidation && shell.handoffMessage.contains("cancelled");
        QTest::qWait(2500);
        check(cancelValidating && cancelled && shell.designMode && shell.loadedModelPath==liveBefore && loadsOf(before,"apply-drop.fe")==0,
              "Cancel while it validates ends the request at once; Design stays and nothing is loaded ("+shell.handoffMessage+")");
        before=int(shell.historyRecords.size());
        QTest::mouseClick(applyOpen,Qt::LeftButton);
        const bool stopValidating=shell.handoff.pending();
        shell.requestStop();
        const bool stopped=resolved() && shell.handoffMessage.contains("Stopped");
        QTest::qWait(2500);
        check(stopValidating && stopped && shell.designMode && shell.loadedModelPath==liveBefore && loadsOf(before,"apply-drop.fe")==0 &&
              int(shell.historyRecords.size())==before,
              "Stop while it validates cancels the request and sends nothing ("+shell.handoffMessage+")");

        // D. Superseded: another model opened while the design validates.
        before=int(shell.historyRecords.size());
        QTest::mouseClick(applyOpen,Qt::LeftButton);
        const bool supersedeValidating=shell.handoff.pending() && shell.handoff.currentPhase()==Handoff::Phase::Validating;
        shell.openModel(cubePath,"Open");
        check(wait(quiet,90000),"the superseded Apply resolves");
        QTest::qWait(500);
        log<<"MEASURED superseded: "<<shell.handoffMessage<<" | sent "<<sentSince(before)<<'\n';
        check(supersedeValidating && shell.designMode && same(shell.loadedModelPath,cubePath) &&
              loadsOf(before,"apply-drop.fe")==0 && loadsOf(before,"cube.fe")==1 && shell.handoffMessage.contains("superseded"),
              "opening cube.fe while the design validates supersedes the Apply: Design stays, cube.fe stays live and the late validation loads nothing");
        shell.refreshWorkspaceBar();
        check(ribbon->applyState()=="Not applied" && ribbon->liveRelation()=="Evolve is running a different cube.fe",
              "the strip then names cube.fe as the live model");

        // E. The user's own choice outranks the request: applied, stays put.
        before=int(shell.historyRecords.size());
        QTest::mouseClick(applyOpen,Qt::LeftButton);
        WorkspaceEvidence::userSwitch(shell,1);
        check(wait(quiet,90000),"the Apply resolves after the user chose the Editor");
        log<<"MEASURED applied while away: "<<shell.handoffMessage<<" | sent "<<sentSince(before)<<'\n';
        check(shell.editorMode && same(shell.loadedModelPath,applied) && loadsOf(before,"apply-drop.fe")==1 &&
              shell.handoffMessage.contains("you chose another workspace"),
              "choosing the Editor while it validates keeps the Editor; apply-drop.fe is applied once and the message says Evolve was not opened");

        // F. The Editor: the live model's source, and Apply and open Evolve.
        auto ws=shell.editorWorkspace;
        auto openLive=shell.findChild<QToolButton *>("ideOpenLiveSource");
        auto applyEditor=shell.findChild<QToolButton *>("ideApplyOpenEvolve");
        if(ws && openLive && applyEditor) {
            const QString editorFile=out.filePath("editor-apply.fe");
            QFile::remove(editorFile); QFile::copy(cubePath,editorFile);
            QString problem;
            ws->openFile(editorFile,&problem); QTest::qWait(400);
            log<<"MEASURED Editor row: "<<ws->liveRelationText()<<'\n';
            check(ws->liveRelationText()=="Different live model: apply-drop.fe" && shown(openLive) && shown(applyEditor) && applyEditor->isEnabled(),
                  "in the Editor, editor-apply.fe names the different live model and offers Open live source and Apply and open Evolve");
            const int documents=ws->documentCount();
            QTest::mouseClick(openLive,Qt::LeftButton); QTest::qWait(400);
            const bool openedLive=ws->currentIndex()>=0 && same(ws->pathAt(ws->currentIndex()),applied);
            check(openedLive && ws->documentCount()==documents+1 && ws->liveRelationText()=="Applied source",
                  "one click on Open live source opens apply-drop.fe, and it reads Applied source");
            ws->setCurrent(ws->indexOfPath(QFileInfo(editorFile).absoluteFilePath())); QTest::qWait(300);
            QTest::mouseClick(openLive,Qt::LeftButton); QTest::qWait(300);
            check(ws->documentCount()==documents+1 && same(ws->pathAt(ws->currentIndex()),applied),
                  "with apply-drop.fe already open, Open live source shows that buffer and opens nothing new");
            // Apply and open Evolve from the Editor.
            ws->setCurrent(ws->indexOfPath(QFileInfo(editorFile).absoluteFilePath())); QTest::qWait(300);
            before=int(shell.historyRecords.size()); generation=engine.stateGeneration;
            QTest::mouseDClick(shell.windowHandle(),Qt::LeftButton,Qt::NoModifier,applyEditor->mapTo(&shell,applyEditor->rect().center()));
            const bool editorRunning=shell.handoff.pending() || shell.workspace()==Shell::Workspace::Evolve;
            check(wait(quiet,90000),"the Editor's Apply resolves");
            log<<"MEASURED Editor Apply: "<<shell.handoffMessage<<" | sent "<<sentSince(before)<<'\n';
            check(editorRunning && shell.workspace()==Shell::Workspace::Evolve && same(shell.loadedModelPath,editorFile) &&
                  loadsOf(before,"editor-apply.fe")==1 && engine.stateGeneration>generation,
                  "one double click on the Editor's Apply and open Evolve loads editor-apply.fe once and shows Evolve");
            WorkspaceEvidence::userSwitch(shell,1); QTest::qWait(400);
            const QString appliedRow=ws->liveRelationText();
            if(auto ed=ws->currentEditor()) { ed->append("\n// stage 5 route edit\n"); QTest::qWait(400); }
            const QString unsavedRow=ws->liveRelationText();
            ws->save(ws->currentIndex(),&problem); QTest::qWait(400);
            const QString savedRow=ws->liveRelationText();
            log<<"MEASURED Editor rows: "<<appliedRow<<" | "<<unsavedRow<<" | "<<savedRow<<'\n';
            check(appliedRow=="Applied source" && unsavedRow=="Unsaved, changed since apply" && savedRow=="Changed since apply",
                  "the Editor row reads Applied source, then Unsaved, changed since apply, then Changed since apply after Save");
            Verify::captureWindow(&shell,out,"editor-live-row");
            // A script is not a datafile: Apply and open Evolve is not offered.
            const int script=ws->indexOfPath(QFileInfo(out.filePath("nav-debug.cmd")).absoluteFilePath());
            if(script>=0) {
                ws->setCurrent(script); QTest::qWait(300);
                check(!applyEditor->isVisible(),"a command script is not offered Apply and open Evolve");
            }
        } else {
            check(false,"the Editor's live-model row exists");
        }

        // G. New design from the strip, and a sketch blocks Apply.
        toDesign();
        check(ribbon->liveRelation()=="Evolve is running a different editor-apply.fe" && shown(button("ribbonNewDesign")),
              "in Design the strip names editor-apply.fe as another file and offers New design");
        QTest::mouseClick(button("ribbonNewDesign"),Qt::LeftButton);
        QTest::qWait(300); shell.refreshWorkspaceBar();
        log<<"MEASURED New design: path '"<<shell.designPath<<"' name '"<<ribbon->documentName()<<"' state "<<ribbon->documentState()<<" apply enabled "<<applyOpen->isEnabled()<<" tip '"<<applyOpen->toolTip()<<"'\n";
        check(shell.designPath.isEmpty() && ribbon->documentName()=="Untitled design" && ribbon->documentState()=="Unsaved" &&
              !applyOpen->isEnabled() && applyOpen->toolTip()=="Save the design before Apply.",
              "one click on New design starts an untitled design, and Apply waits for Save");
        check(saveAs(cleanDrop(),out.filePath("apply-sketch.fe")),"a design saved for the sketch check");
        if(auto create=ribbon->button("design.sketch_new")) QTest::mouseClick(create,Qt::LeftButton);
        QTest::qWait(200);
        if(auto plane=shell.findChild<QPushButton *>("sketchPlaneXY"); plane && plane->isVisible()) QTest::mouseClick(plane,Qt::LeftButton);
        wait([&] { return !shell.sketchEditing.isEmpty(); },5000);
        QTest::qWait(200);
        auto hint=ribbon->findChild<QLabel *>("ribbonFinishToApply");
        QString sketchWhy;
        const bool refused=!shell.applyAndOpenEvolve("Design",&sketchWhy);
        check(!shell.sketchEditing.isEmpty() && !applyOpen->isVisible() && hint && hint->isVisible() && refused && sketchWhy.contains("finish the sketch"),
              "while sketching, the strip shows Finish sketch to apply in place of Apply and open Evolve");
        if(auto finish=ribbon->findChild<QToolButton *>("ribbonFinishSketch")) QTest::mouseClick(finish,Qt::LeftButton);
        QTest::qWait(200);
        check(shell.sketchEditing.isEmpty() && applyOpen->isVisible() && !(hint && hint->isVisible()),
              "after Finish sketch, Apply and open Evolve returns");
        WorkspaceEvidence::userSwitch(shell,0);
    } else {
        log<<"SKIP Apply and open Evolve: this build has none\n";
    }

    log<<"summary "<<(passed?"passed":"failed")<<" "<<count<<" checks\n";
    log.flush();
    return passed?0:1;
}
