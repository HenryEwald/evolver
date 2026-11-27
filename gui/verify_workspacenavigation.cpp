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
        for(int target : order) {
            const int from=WorkspaceEvidence::current(shell);
            const QString name=names().value(from)+" to "+names().value(target)+" by keyboard";
            const auto before=snapshot();
            auto start=WorkspaceEvidence::barButton(shell,from);
            start->setFocus(Qt::TabFocusReason);
            QTest::qWait(50);
            const int steps=(target-from+3)%3;
            for(int i=0;i<steps;++i) QTest::keyClick(QApplication::focusWidget(),Qt::Key_Right);
            const bool onTarget=QApplication::focusWidget()==WorkspaceEvidence::barButton(shell,target);
            QTest::keyClick(QApplication::focusWidget(),Qt::Key_Return);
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
        QTest::keyClick(QApplication::focusWidget(),Qt::Key_Left);
        const bool wrapped=QApplication::focusWidget()==WorkspaceEvidence::barButton(shell,2);
        QTest::keyClick(QApplication::focusWidget(),Qt::Key_Home);
        const bool home=QApplication::focusWidget()==WorkspaceEvidence::barButton(shell,0);
        QTest::keyClick(QApplication::focusWidget(),Qt::Key_End);
        const bool end=QApplication::focusWidget()==WorkspaceEvidence::barButton(shell,2);
        QTest::keyClick(QApplication::focusWidget(),Qt::Key_Space);
        const bool spaced=WorkspaceEvidence::settle(shell,2);
        check(wrapped && home && end && spaced,"Left wraps, Home and End move, Space chooses");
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

    log<<"summary "<<(passed?"passed":"failed")<<" "<<count<<" checks\n";
    log.flush();
    return passed?0:1;
}
