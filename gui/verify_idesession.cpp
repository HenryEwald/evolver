// Editor workspace Task 31 (D-238): the Editor and the session in the real
// window, through the production keys, gutter and menus: Apply (F5), Run
// procedure through the ▶ menu, Run selection from a script, "text differs"
// after an edit, the shared Console, History's "editor" origin and Design
// Detach. Every number is compared with a fresh evolver.exe run of the same
// bytes.
// Checkpoint E captures are written beside checks.txt.
#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "engine.h"
#include "shell.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/previewmodel.h"
#include "viewport.h"
#include "selection.h"
#include "theme.h"
#include "ide/documentstate.h"
#include "fluid/templates.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QToolButton>
#include <QtTest/QTest>

using namespace Ide;
namespace {
QByteArray readAll(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray(); }
bool writeAll(const QString &path,const QByteArray &b) { QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(b)==b.size(); }

// A fresh CLI run of `file` with `input` on stdin; all output.
QString runCli(const QString &file,const QByteArray &input)
{
    QProcess p;
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("EVOLVERPATH",QDir::current().filePath("fe")+u';'+QDir::current().filePath("doc"));
    p.setProcessEnvironment(env);
    p.setWorkingDirectory(QFileInfo(file).absolutePath());
    p.start(QDir::current().filePath("bin/evolver.exe"),{file});
    if(!p.waitForStarted(10000)) return {};
    p.write(input); p.closeWriteChannel();
    if(!p.waitForFinished(120000)) { p.kill(); return {}; }
    return QString::fromUtf8(p.readAllStandardOutput()+p.readAllStandardError());
}

QString lastMatch(const QString &text,const QRegularExpression &re)
{
    QString out;
    for(auto it=re.globalMatch(text);it.hasNext();) out=it.next().captured(1);
    return out;
}
}

int verifyIdeSession(Shell &shell,Engine &,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) { log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok; };
    auto note=[&](const QString &text) { log<<"MEASURED "<<text<<'\n'; log.flush(); };
    auto idle=[&](int ms) {
        QElapsedTimer t; t.start();
        QTest::qWait(50);
        while(!(shell.engine && shell.engine->ready && !shell.engine->busy()) && t.elapsed()<ms) QTest::qWait(20);
        QTest::qWait(100);
        return shell.engine && shell.engine->ready && !shell.engine->busy();
    };
    check(idle(30000),"real engine ready");

    QTemporaryDir temp;
    const QString copy=QDir(temp.path()).filePath("mound.fe");
    const QByteArray original=readAll(QDir::current().filePath("fe/mound.fe"));
    check(writeAll(copy,original),"a temporary copy of fe/mound.fe");
    auto mode=WorkspaceEvidence::selector(shell);
    if(mode) mode->setCurrentIndex(1);
    QTest::qWait(200);
    auto *ws=shell.editorWorkspace;
    QString why;
    check(ws && ws->openFile(copy,&why),"opens the copy "+why);
    FeEditor *ed=ws?ws->currentEditor():nullptr;
    if(!ed) { log<<"ROUTE FAIL\n"; return 1; }
    ws->askYesNo=[](const QString &) { return true; };
    const int doc=ws->currentIndex();
    auto *session=shell.findChild<QLabel *>("ideStatusSession");
    check(session && session->text()=="Session: not applied","before Apply the status says not applied: "+(session?session->text():QString()));
    ws->reindexNow(doc);
    { QElapsedTimer t; t.start(); while(!ws->indexAt(doc) && t.elapsed()<5000) QTest::qWait(20); QTest::qWait(100); }

    // Console tab: the console dock's own widget, not a copy.
    auto *bottom=shell.findChild<QTabWidget *>("ideBottom");
    auto *consolePage=shell.findChild<QWidget *>("ideConsole");
    check(consolePage && shell.transcript && consolePage->isAncestorOf(shell.transcript) && consolePage->isAncestorOf(shell.input),
          "the Console tab holds the session transcript and input (shared)");

    // ▶ on the read procedures (card J, legend 10).
    int gogoLine=-1;
    for(int i=0;i<ed->lines();++i) if(ed->lineText(i).startsWith("gogo :=")) gogoLine=i;
    const QVector<int> runs=ws->runLines(doc);
    check(gogoLine>=0 && runs.contains(gogoLine) && ed->hasRunMark(gogoLine) && runs.size()==6,
          QString("the read procedures re, gogo .. gogo5 get a run mark (%1 lines, gogo on line %2)").arg(runs.size()).arg(gogoLine+1));
    {
        const auto a=ws->availability(doc,RunAction::RunProcedure,"gogo",gogoLine);
        check(a.enabled && a.needsApply && a.label=="Apply file, then run gogo","before Apply the run menu offers: "+a.label);
    }

    // 1. Apply with F5.
    const quint64 before=shell.engine->stateGeneration;
    ed->setFocus(); ed->setCursorPosition(0,0);
    QElapsedTimer t; t.start();
    QTest::keyClick(ed,Qt::Key_F5);
    while(!ws->inSync(doc) && t.elapsed()<30000) QTest::qWait(20);
    note(QString("Apply to in sync: %1 ms").arg(t.elapsed()));
    check(ws->inSync(doc) && shell.engine->stateGeneration!=before,"F5 applies the file and the document is in sync");
    check(shell.modelOrigin==Shell::ModelOrigin::Editor && shell.modelOriginText().contains("Editor document"),
          "the simulation records an Editor origin: "+shell.modelOriginText());
    bool applyRecord=false;
    for(const auto &r:shell.historyRecords) if(r.origin.startsWith("Editor Apply") && r.command.contains("mound.fe")) applyRecord=true;
    check(applyRecord,"History records the load with origin Editor Apply");
    check(session->text().startsWith("mound.fe applied, rev ") && !session->text().contains("differs"),"status: "+session->text());
    idle(30000);

    // Task 29: session hints, the closed-loop hint, the binding, the
    // inspector and the preview.
    auto liveHint=[&](int line) {
        for(const auto &h:ed->hints()) if(h.kind==InlayHint::Kind::Live && h.line==line) return h.text;
        return QString();
    };
    int angleRow=-1, bodyRow=-1, face1=-1, face2=-1;
    for(int i=0;i<ed->lines();++i) {
        const QString l=ed->lineText(i).simplified();
        if(l.startsWith("PARAMETER angle")) angleRow=i;
        if(l.startsWith("1 1 2 3 4 5 volume")) bodyRow=i;
        if(l.startsWith("1 1 10 -5 -9")) face1=i;
        if(l.startsWith("2 2 11 -6 -10")) face2=i;
    }
    ws->sessionChanged(); QTest::qWait(50);
    QString publishedAngle;
    for(const auto &v:shell.engine->stateValues.value("parameters").toArray())
        if(v.toObject().value("name").toString()=="angle") publishedAngle=v.toObject().value("value").toString();
    check(angleRow>=0 && liveHint(angleRow)=="session: "+publishedAngle && publishedAngle=="90",
          "the angle line shows the published value verbatim: "+liveHint(angleRow));
    check(bodyRow>=0 && liveHint(bodyRow).startsWith("session volume "),"body 1 shows its published volume: "+liveHint(bodyRow));
    ed->setCursorPosition(face1,0); QTest::qWait(50);
    bool loopHint=false;
    for(const auto &h:ed->hints()) if(h.line==face1 && h.text==QString::fromUtf8("⟳ 1→2→6→5")) loopHint=true;
    check(loopHint,QString::fromUtf8("the caret on face 1 shows the closed loop ⟳ 1→2→6→5 (card D)"));
    {
        QElapsedTimer b; b.start();
        while(shell.authorBinding.state!=Shell::AuthorBinding::State::Bound &&
              shell.authorBinding.state!=Shell::AuthorBinding::State::Invalid && b.elapsed()<30000) QTest::qWait(20);
        note(QString("binding %1 ms: %2").arg(b.elapsed()).arg(shell.authorBindingText()));
        check(shell.authorBinding.state==Shell::AuthorBinding::State::Bound && shell.authorBinding.documentId==copy,
              "the binding of the applied labels completes: "+shell.authorBindingText());
    }
    ed->setCursorPosition(face2,0); QTest::qWait(100);
    auto *preview=shell.editorPreview;
    {
        QElapsedTimer b; b.start();
        while(!(ws->previewModel(doc) && ws->previewCaption().startsWith("matches the text")) && b.elapsed()<30000) QTest::qWait(20);
        note(QString("preview model %1 ms").arg(b.elapsed()));
    }
    const auto keyFor=[&](const Viewport::Pick &p) {
        const auto model=ws->previewModel(doc);
        return model && p.hit?model->keysOf(p.type,p.id).value(0):QString();
    };
    const auto face2Entries=shell.authorBinding.byAuthor.value("face:2");
    check(preview && !face2Entries.isEmpty() && preview->highlightType()==ElementKey::Facet,
          QString("the caret on face 2 highlights its engine facet in the preview (%1 entries)").arg(face2Entries.size()));
    auto *inspector=shell.findChild<QLabel *>("ideInspectorText");
    check(inspector && inspector->text().contains("Face 2") && inspector->text().contains("Edge loop") &&
          inspector->text().contains("closed") && inspector->text().contains("engine facet"),
          "the inspector lists face 2's loop, closure and its engine facet");
    auto *caption=shell.findChild<QLabel *>("idePreviewCaption");
    check(caption && caption->text().startsWith("matches the text"),"the preview caption: "+(caption?caption->text():QString()));
    QTest::qWait(200);
    check(shell.grab().save(out.filePath("preview-face2.png")),"capture preview-face2.png");
    // A click on a facet in the preview moves the caret to its face row.
    if(preview) {
        QTest::qWait(300);
        QPoint hit(-1,-1); Viewport::Pick found;
        for(int y=10;y<preview->height() && hit.x()<0;y+=6)
            for(int x=10;x<preview->width() && hit.x()<0;x+=6) {
                const auto p=preview->pickAt(QPoint(x,y));
                if(p.hit && p.type==ElementKey::Facet && !keyFor(p).isEmpty()) { hit=QPoint(x,y); found=p; }
            }
        const QString key=hit.x()>=0?keyFor(found):QString();
        ed->setCursorPosition(0,0);
        if(hit.x()>=0) { QTest::mouseClick(preview,Qt::LeftButton,Qt::NoModifier,hit); QTest::qWait(200); }
        const QString caretRow=ed->lineText(ed->caretLine());
        check(!key.isEmpty() && ws->elementKeyAt(doc,ed->caretLine())==key,
              QString("a preview click on a facet (%1) moves the caret to its row: line %2 \"%3\"").arg(key).arg(ed->caretLine()+1).arg(caretRow.trimmed()));
    }

    // 2. Run gogo through the ▶ menu.
    QStringList titles;
    ws->showMenu=[&](const QPoint &,QMenu *menu) {
        for(auto *a:menu->actions()) titles<<a->text();
        if(!menu->actions().isEmpty()) menu->actions().first()->trigger();
    };
    t.restart();
    emit ed->marginClicked(FeEditor::MarginSymbol,gogoLine,Qt::NoModifier);
    ws->showMenu=nullptr;
    check(!titles.isEmpty() && titles[0].endsWith("Run gogo in session"),"the ▶ menu runs gogo in the session: "+titles.join(" | "));
    check(idle(180000),QString("gogo finishes (%1 ms)").arg(t.elapsed()));
    bool gogoRecord=false;
    for(const auto &r:shell.historyRecords) if(r.origin=="editor" && r.kind==CommandHistory::Kind::Editor && r.command=="gogo") gogoRecord=true;
    check(gogoRecord,"History records gogo with origin editor");
    for(const auto &row:shell.historyRecords)
        if(row.origin=="editor" && row.command=="gogo")
            check(row.dependency==CommandHistory::Dependency::None,"literal Editor source remains opaque");

    // FIX-177: a datafile line never reaches the engine, also while the session
    // holds the same text. A line or selection of the read section does.
    {
        int dataLine=-1;
        for(int i=0;i<ed->lines();++i) if(ed->lineText(i).startsWith("PARAMETER angle = 90")) dataLine=i;
        auto *button=shell.findChild<QToolButton *>("ribbon_editor_run_selection");
        const auto records=shell.historyRecords.size();
        const QString before=shell.transcript->toPlainText();
        auto refused=[&](const QString &what) {
            QTest::qWait(200);
            QString why;
            check(button && !button->isEnabled() && button->toolTip().contains("datafile"),
                  what+": Run sel. is off with a reason: "+(button?button->toolTip():QString("no button")));
            QTest::keyClick(ed,Qt::Key_Return,Qt::ControlModifier);
            check(!ws->runSelection(doc,&why) && why.contains("datafile"),what+": Run selection refuses: "+why);
        };
        ed->setCursorPosition(dataLine,0);
        refused("a datafile line in sync");
        ed->setSelection(dataLine,0,gogoLine,4);
        refused("a selection from the datafile into read");
        ed->setSelection(gogoLine,4,dataLine,0);
        refused("the same selection made backwards");
        QTest::qWait(200);
        check(shell.historyRecords.size()==records && shell.transcript->toPlainText()==before,"the refused lines sent nothing to the engine");
        ed->setSelection(gogoLine,0,gogoLine,4);
        QTest::qWait(200);
        check(button && button->isEnabled(),"a selection in the read section can run");
        ed->setCursorPosition(gogoLine,0);
    }

    // 3. Run selection from an untitled script: the energy at 17 digits.
    ws->newDocument("printf \"E=%.17g\\n\", total_energy\ng 5\nprintf \"E=%.17g\\n\", total_energy\n",true,"session.cmd");
    FeEditor *script=ws->currentEditor();
    const int scriptDoc=ws->currentIndex();
    script->setFocus(); script->setCursorPosition(0,0);
    QTest::keyClick(script,Qt::Key_Return,Qt::ControlModifier);
    check(idle(30000),"Ctrl+Enter runs the current line of the script");
    static const QRegularExpression energy(QStringLiteral("E=([-0-9.eE+]+)"));
    const QString afterGogo=lastMatch(shell.transcript->toPlainText(),energy);
    const QString cliGogo=lastMatch(runCli(copy,"gogo\nprintf \"E=%.17g\\n\", total_energy\nq\nq\n"),energy);
    check(!afterGogo.isEmpty() && afterGogo==cliGogo,"the energy after gogo equals a fresh evolver.exe run: "+afterGogo+" vs "+cliGogo);
    script->setSelection(1,0,2,int(script->lineText(2).size()));
    QTest::keyClick(script,Qt::Key_Return,Qt::ControlModifier);
    check(idle(60000),"Ctrl+Enter runs the selected lines");
    const QString afterG5=lastMatch(shell.transcript->toPlainText(),energy);
    const QString cliG5=lastMatch(runCli(copy,"gogo\ng 5\nprintf \"E=%.17g\\n\", total_energy\nq\nq\n"),energy);
    check(!afterG5.isEmpty() && afterG5==cliG5,"after g 5 the energy equals the CLI: "+afterG5+" vs "+cliG5);
    bool g5Record=false;
    for(const auto &r:shell.historyRecords) if(r.origin=="editor" && r.command.startsWith("g 5")) g5Record=true;
    check(g5Record,"Run selection of g 5 is in History with origin editor");
    check(ws->availability(scriptDoc,RunAction::Apply).enabled==false,"a script is never applied as a model");

    // 4. Edit angle: text differs; F5 saves and applies again.
    ws->setCurrent(doc); ed->setFocus();
    int angleLine=-1;
    for(int i=0;i<ed->lines();++i) if(ed->lineText(i).startsWith("PARAMETER angle = 90")) angleLine=i;
    check(angleLine>=0,"finds the angle parameter");
    const int col=int(ed->lineText(angleLine).indexOf("90"));
    ed->setSelection(angleLine,col,angleLine,col+2);
    QTest::keyClicks(ed,"45");
    QTest::qWait(400);
    check(!ws->inSync(doc) && session->text().contains("text differs"),"after the edit the status says text differs: "+session->text());
    check(liveHint(angleRow).isEmpty() && liveHint(bodyRow).isEmpty(),"the session hints hide while the text differs");
    check(caption && caption->text().startsWith("last valid text"),"after the edit the preview shows the last valid text: "+(caption?caption->text():QString()));
    {
        const auto a=ws->availability(doc,RunAction::RunProcedure,"gogo",gogoLine);
        check(a.enabled && a.needsSave && a.label=="Save, apply, then run gogo","a dirty document offers: "+a.label);
        check(!ws->availability(doc,RunAction::RunSelection,{},angleLine).enabled,"Run selection is off for unsaved text outside read");
    }
    t.restart();
    QTest::keyClick(ed,Qt::Key_F5);
    while(!ws->inSync(doc) && t.elapsed()<30000) QTest::qWait(20);
    check(ws->inSync(doc) && readAll(copy).contains("PARAMETER angle = 45"),"F5 saves and applies the edit");
    ws->sessionChanged(); QTest::qWait(50);
    check(liveHint(angleRow)=="session: 45","after Apply the angle line shows session: 45");
    idle(30000);

    // 5. A breakpoint in gogo (F9), hit by Ctrl+F5, answered by Continue.
    auto published=[&] { return shell.engine->stateValues.value("breakpoints").toArray(); };
    ed->setFocus(); ed->setCursorPosition(gogoLine,0);
    QTest::keyClick(ed,Qt::Key_F9);
    check(idle(30000),"F9 sends the breakpoint");
    shell.engine->queryState(); idle(10000);
    {
        const auto list=published();
        const auto b=list.isEmpty()?QJsonObject():list.at(0).toObject();
        check(list.size()==1 && b.value("procedure").toString()=="gogo" && b.value("line").toString()==QString::number(gogoLine+1) &&
              b.value("active").toBool(),QString("the engine publishes breakpoint gogo line %1").arg(gogoLine+1));
        bool sent=false;
        for(const auto &r:shell.historyRecords) if(r.origin=="editor" && r.command==QString("breakpoint gogo %1").arg(gogoLine+1)) sent=true;
        check(sent,"History records the breakpoint command with origin editor");
    }
    ws->sessionChanged(); QTest::qWait(50);
    check(ed->hasBreakpoint(gogoLine),"the marker column shows the breakpoint on gogo");
    QTest::keyClick(ed,Qt::Key_F5,Qt::ControlModifier);
    t.restart();
    while(!ws->atDebugPrompt() && t.elapsed()<60000) QTest::qWait(20);
    ws->sessionChanged(); QTest::qWait(100);
    auto *debugBar=shell.findChild<QWidget *>("ideDebugBar");
    check(ws->atDebugPrompt() && shell.engine->promptFor().startsWith(QString("Debug (\"gogo\" line %1)").arg(gogoLine+1)),
          "Ctrl+F5 runs gogo and the engine stops at the breakpoint: "+shell.engine->promptFor().trimmed());
    check(bottom && bottom->currentWidget()==consolePage && debugBar && debugBar->isVisible(),
          "at the Debug prompt the Console tab is shown with the prompt buttons");
    auto *whereami=shell.findChild<QToolButton *>("ideDebugWhereami");
    const auto trace=shell.engine->stateValues["capabilities"].toObject()["whereami"];
    check(whereami && trace.isBool() && whereami->isEnabled()==trace.toBool() && !whereami->toolTip().isEmpty(),
          "Where am I follows the published stack trace capability: "+(whereami?whereami->toolTip():QString()));
    if(bottom) bottom->setCurrentWidget(consolePage);
    for(auto scheme:{Theme::Scheme::Dark}) {
        Theme::setOverride(scheme); Theme::apply(*qApp); ws->applyTheme(scheme);
        ed->setFirstVisibleLine(qMax(0,gogoLine-12)); QTest::qWait(200);
        check(shell.grab().save(out.filePath("breakpoint-dark.png")),"capture breakpoint-dark.png");
    }
    Theme::setOverride(std::nullopt); Theme::apply(*qApp); ws->applyTheme(Theme::current());
    // FIX-077: neither History gesture may answer the open Debug prompt.
    {
        const auto target=shell.currentPrompt();
        const auto rows=shell.historyRecords.size();
        const auto requestId=shell.engine->requestId();
        int stored=-1;
        for(const auto &r:shell.historyRecords) if(r.command.startsWith("g 5") && r.outcome=="ok") stored=r.id;
        auto *list=shell.findChild<QListWidget *>("historyList");
        QListWidgetItem *item=nullptr;
        for(int i=0;list && i<list->count();++i)
            if(list->item(i)->data(Shell::historyRecordRole).toInt()==stored) item=list->item(i);
        check(stored>=0 && item && !target.context.isEmpty(),"a completed g 5 row is in History at the Debug prompt");
        if(item) {
            list->clearSelection(); item->setSelected(true);
            emit list->customContextMenuRequested(list->visualItemRect(item).center());
            auto *menu=list->findChild<QMenu *>("historyContextMenu");
            auto *again=menu?menu->findChild<QAction *>("historyRunAgain"):nullptr;
            check(again && !again->isEnabled(),"Run again is off at the Debug prompt");
            if(menu) menu->close();
            emit list->itemDoubleClicked(item);
        }
        QTest::qWait(300);
        const auto now=shell.currentPrompt();
        check(now.session==target.session && now.execution==target.execution && now.id==target.id &&
              now.context==target.context && ws->atDebugPrompt() && shell.engine->requestId()==requestId &&
              shell.historyRecords.size()==rows,
              "a History double-click neither answers the Debug prompt nor adds a row");
    }
    if(auto cont=shell.findChild<QToolButton *>("ideDebugContinue")) QTest::mouseClick(cont,Qt::LeftButton);
    check(idle(180000) && !ws->atDebugPrompt(),"Continue (q) leaves the Debug prompt and gogo finishes");
    bool continued=false;
    for(const auto &r:shell.historyRecords) if(r.command=="q") continued=true;
    check(continued,"Continue sent the ordinary prompt reply q");
    ws->sessionChanged();
    debugBar=shell.findChild<QWidget *>("ideDebugBar");
    check(debugBar && !debugBar->isVisible(),"the prompt buttons hide again");
    // Clearing it: the engine has no unset for one breakpoint (2333).
    ed->setFocus(); ed->setCursorPosition(gogoLine,0);
    QTest::keyClick(ed,Qt::Key_F9);
    idle(30000); shell.engine->queryState(); idle(10000); ws->sessionChanged();
    bool unsetAll=false;
    for(const auto &r:shell.historyRecords) if(r.origin=="editor" && r.command=="unset breakpoints") unsetAll=true;
    check(unsetAll && published().isEmpty() && !ed->hasBreakpoint(gogoLine),
          "F9 again clears it with unset breakpoints (unset_one_breakpoint is false)");

    // Captures: the Editor with the Console tab, in both themes.
    if(bottom) bottom->setCurrentWidget(consolePage);
    for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}) {
        Theme::setOverride(scheme); Theme::apply(*qApp); ws->applyTheme(scheme);
        ed->setFirstVisibleLine(qMax(0,gogoLine-12)); ed->setCursorPosition(gogoLine,0); QTest::qWait(200);
        const QString name=scheme==Theme::Scheme::Dark?"dark":"light";
        check(shell.grab().save(out.filePath("session-"+name+".png")),"capture session-"+name+".png");
    }
    Theme::setOverride(std::nullopt); Theme::apply(*qApp); ws->applyTheme(Theme::current());

    // 6. Design Detach (Task 30): template 01's generated source opens as an
    // untitled Editor document through the Study panel's own button, and
    // nothing is loaded.
    {
        const auto library=Fluid::templateLibrary();
        auto design=library.isEmpty()?std::nullopt:Fluid::loadTemplate(library.first().resource,&why);
        check(design.has_value(),"loads template "+(library.isEmpty()?QString():library.first().resource)+" "+why);
        if(design) {
            shell.design=*design; shell.designPath.clear(); shell.designUndo.clear();
            QStringList problems;
            const QString expected=Ide::DocumentState::fromBytes(shell.designFileBytes(&problems)).text();
            const int documents=ws->documentCount();
            const auto generation=shell.engine->stateGeneration;
            check(shell.showDesignPanel("Study"),"the Study panel opens");
            QTest::qWait(100);
            auto detach=shell.findChild<QPushButton *>("designStudy_detach");
            check(detach!=nullptr,"Study detach production control");
            if(detach) detach->click();
            QTest::qWait(200);
            const int i=ws->currentIndex();
            auto tabs=ws->findChild<QTabBar *>("ideTabs");
            check(shell.editorMode && ws->documentCount()==documents+1 && i==documents && ws->pathAt(i).isEmpty() &&
                  ws->currentEditor() && ws->currentEditor()->text()==expected && problems.isEmpty(),
                  "Detach opens the generated source as an untitled Editor document");
            check(tabs && tabs->tabText(i).startsWith("design.fe"),"the detached document is named design.fe: "+(tabs?tabs->tabText(i):QString()));
            check(shell.engine->stateGeneration==generation && shell.loadedDesignHash.isEmpty(),"Detach loads nothing");
            check(shell.grab().save(out.filePath("detach.png")),"capture detach.png");
            ws->closeDocument(i);                     // askYesNo discards the untitled copy
            if(mode) mode->setCurrentIndex(1);
        }
    }

    // FIX-078: a failed read can leave the old definition callable.
    const QString procedure="receipt_probe";
    auto calls=[&] {
        int count=0;
        for(const auto &row:shell.historyRecords)
            if(row.origin=="editor" && row.command==procedure) ++count;
        return count;
    };
    // Why a run was refused, for a failing check.
    auto state=[&] {
        return QString(" [%1; ready %2, busy %3, last command %4]").arg(why).arg(shell.engine->ready).arg(shell.engine->busy())
            .arg(shell.historyRecords.isEmpty()?QString():shell.historyRecords.last().command.left(60));
    };
    auto readThenRun=[&](const QString &file,const QByteArray &bytes) {
        const QString path=QDir(temp.path()).filePath(file);
        if(!writeAll(path,bytes) || !ws->openFile(path,&why)) return false;
        if(!ws->runProcedure(ws->currentIndex(),procedure,&why) || !idle(30000)) return false;
        ws->sessionChanged();
        ws->sessionChanged();
        return idle(30000);
    };
    check(readThenRun("valid.cmd","receipt_probe := { print 314159; }\n") &&
          ws->inSync(ws->currentIndex()) && calls()==1,"successful read calls its procedure exactly once");
    const int start=shell.historyRecords.size();
    const bool broken=readThenRun("broken.cmd","print (1 + );\n");
    check(broken && shell.historyRecords.size()>start && shell.historyRecords.at(start).outcome=="error" &&
          !ws->inSync(ws->currentIndex()) && calls()==1,"failed read neither synchronizes nor calls the old procedure"+state());
    const int nestedStart=shell.historyRecords.size();
    const bool nested=writeAll(QDir(temp.path()).filePath("inner.cmd"),"print (1 + );\n") &&
        readThenRun("outer.cmd",QString("receipt_probe := { print 271828; }\nread \"%1\"\n")
            .arg(QDir(temp.path()).filePath("inner.cmd")).toUtf8());
    check(nested && shell.historyRecords.size()>nestedStart && shell.historyRecords.at(nestedStart).outcome=="error" &&
          !ws->inSync(ws->currentIndex()) && calls()==1,
          "a script whose nested read fails neither synchronizes nor calls its new procedure"+state());

    const QString changed=QDir(temp.path()).filePath("changed.cmd");
    const bool started=writeAll(changed,"receipt_probe := { print 42; }\n") &&
        ws->openFile(changed,&why) && ws->runProcedure(ws->currentIndex(),procedure,&why);
    if(started) ws->currentEditor()->setText("receipt_probe := { print 43; }\n");
    check(started && idle(30000) && !ws->inSync(ws->currentIndex()) && calls()==1,
          "an edit before completion cancels the procedure and preserves the unsaved buffer"+state());

    const QString slow=QDir(temp.path()).filePath("slow.cmd");
    const bool running=writeAll(slow,"g 100000\n") && ws->openFile(slow,&why) &&
        ws->runProcedure(ws->currentIndex(),procedure,&why);
    const int slowDoc=ws->currentIndex();
    if(running) ws->stopRun();
    check(running && idle(30000) && !ws->inSync(slowDoc) && calls()==1,
          "Stop cancels a script and its pending procedure"+state());
    const bool replacing=ws->runProcedure(slowDoc,procedure,&why);
    if(replacing) shell.restartRequested();
    check(replacing && idle(30000) && !ws->inSync(slowDoc) && calls()==1,
          "restart interrupts the read without releasing its procedure"+state());

    // Load a working datafile, then try to replace it at the same path.
    const QString samePath=QDir(temp.path()).filePath("replacement.fe");
    const bool applied=writeAll(samePath,original) && ws->openFile(samePath,&why) &&
        ws->applyDocument(ws->currentIndex(),&why) && idle(30000);
    const int replacement=ws->currentIndex();
    check(applied && ws->inSync(replacement),"first Apply of the replacement fixture succeeds"+state());
    if(applied) ws->currentEditor()->setText("vertices\n1 invalid coordinate\n");
    const bool submitted=applied && ws->save(replacement,&why) && ws->runProcedure(replacement,procedure,&why);
    const int load=shell.modelLoadRecord;
    t.restart();
    while(submitted && load>=0 && t.elapsed()<30000 &&
          (shell.historyRecords.at(load).outcome=="sent" || shell.historyRecords.at(load).outcome=="running"))
        QTest::qWait(20);
    QTest::qWait(100);
    check(submitted && load>=0 && shell.historyRecords.at(load).outcome=="error" &&
          !ws->inSync(replacement) && calls()==1,"failed same-path Apply cannot release a procedure");

    // Leaving the Editor gives the console back to its dock.
    if(mode) mode->setCurrentIndex(0);
    QTest::qWait(200);
    check(shell.consoleDock->widget() && shell.consoleDock->widget()->isAncestorOf(shell.transcript),
          "leaving the Editor returns the console to its dock");
    log<<(passed?"ROUTE PASS\n":"ROUTE FAIL\n");
    return passed?0:1;
}
