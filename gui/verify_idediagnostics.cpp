// Editor workspace Task 26 (D-238): diagnostics and format in the real window,
// through the production keys and panels: a typed misspelling (the mockup's
// first Problems row), the preview engine against a fresh CLI run of the same
// bytes, the quick fixes of Ctrl+. and of the Problems lightbulb, card D's
// broken face loop, card F's format with its token guard, and #define after
// read. The misspelling and #define are warnings, as in the engine.
// Checkpoint D captures are written beside checks.txt.
#include "verify_workspacecommon.h"
#include "engine.h"
#include "shell.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/feformat.h"
#include "ide/problemspanel.h"
#include "theme.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QToolButton>
#include <QTreeWidget>
#include <QWidgetAction>
#include <QtTest/QTest>

using namespace Ide;
namespace {
QByteArray readAll(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray(); }
bool writeAll(const QString &path,const QByteArray &b) { QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(b)==b.size(); }

bool sideBySide(const QString &mockup,const QRect &region,const QImage &capture,const QString &path)
{
    const QImage m=QImage(mockup).copy(region);
    if(m.isNull() || capture.isNull()) return false;
    const QImage c=capture.height()>m.height()*2?capture.scaledToHeight(m.height()*2,Qt::SmoothTransformation):capture;
    QImage out(m.width()+c.width()+24,qMax(m.height(),c.height())+28,QImage::Format_RGB32);
    out.fill(QColor("#15181c"));
    QPainter p(&out);
    p.setPen(QColor("#c3cad3"));
    p.drawText(QPoint(8,16),"mockup"); p.drawText(QPoint(m.width()+20,16),"Editor");
    p.drawImage(QPoint(4,24),m); p.drawImage(QPoint(m.width()+20,24),c);
    p.end();
    return out.save(path);
}

// A fresh CLI run of a file: exit code, the first diagnostic line, all output.
struct CliRun { int exit=-1; QString first, all; };
CliRun runCli(const QString &file)
{
    CliRun r;
    QProcess p;
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("EVOLVERPATH",QDir::current().filePath("fe")+u';'+QDir::current().filePath("doc"));
    p.setProcessEnvironment(env);
    p.setWorkingDirectory(QFileInfo(file).absolutePath());
    p.start(QDir::current().filePath("bin/evolver.exe"),{"-x",file});
    if(!p.waitForStarted(10000)) return r;
    p.write("q\nq\n"); p.closeWriteChannel();
    if(!p.waitForFinished(30000)) { p.kill(); return r; }
    r.exit=p.exitCode();
    r.all=QString::fromUtf8(p.readAllStandardOutput()+p.readAllStandardError());
    static const QRegularExpression diag(QStringLiteral("(?:[A-Z]+ )?(?:ERROR|WARNING) \\d+:[^\\r\\n]*"));
    const auto m=diag.match(r.all);
    if(m.hasMatch()) r.first=m.captured(0).trimmed();
    return r;
}

int countCode(const QVector<Problem> &all,const QString &code,int line=-1)
{
    int n=0;
    for(const auto &p:all) if(p.code==code && (line<0 || p.range.line==line)) ++n;
    return n;
}
}

int verifyIdeDiagnostics(Shell &shell,Engine &active,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) { log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok; };
    auto note=[&](const QString &text) { log<<"MEASURED "<<text<<'\n'; log.flush(); };
    auto ruling=[&](const QString &text) { log<<"RULING "<<text<<'\n'; log.flush(); };
    QElapsedTimer wait; wait.start();
    while(!(active.ready && !active.busy()) && wait.elapsed()<30000) QTest::qWait(20);
    check(active.ready,"real engine ready");
    const QString mockup=QDir::current().filePath("planning/ide/mockup-v1.png");

    QTemporaryDir temp, cliTemp;          // the CLI copies stay out of the project tree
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
    auto *state=ws->stateAt(doc);
    auto bytes=[&] { return state->toBytes(ed->text()); };
    auto problemsNow=[&] { return ws->problemsAt(doc); };
    auto *status=shell.findChild<QLabel *>("ideStatusPreview");
    auto *counts=shell.findChild<QLabel *>("ideStatusProblems");
    auto *panel=ws->problemsPanel();
    auto *output=ws->engineOutput();
    auto *bottom=shell.findChild<QTabWidget *>("ideBottom");
    check(panel && output && bottom && status && counts,"Problems, Engine output and the status fields exist");
    if(!panel || !output || !bottom || !status || !counts) { log<<"ROUTE FAIL\n"; return 1; }
    // The preview of the current text has finished.
    auto waitPreview=[&](int ms) {
        QElapsedTimer t; t.start();
        while((ws->previewRunning(doc) || !ws->previewOutcome(doc).ran) && t.elapsed()<ms) QTest::qWait(20);
        return ws->previewOutcome(doc).ran;
    };
    QElapsedTimer first; first.start();
    check(waitPreview(10000),"the preview engine checks the file after it opens");
    note(QString("first preview %1 ms after open: %2").arg(first.elapsed()).arg(status->text()));
    check(ws->previewOutcome(doc).accepted && status->text().startsWith("Preview: accepted"),"mound.fe is accepted: "+status->text());
    check(countCode(problemsNow(),"IDE-L08")==1 && countCode(problemsNow(),"IDE-L06")==1 && counts->text()==QString::fromUtf8("✖ 0  ⚠ 0  ⓘ 2"),
          "two local infos (skipped face 6, open body), no errors: "+counts->text());

    // 1. Type no_refne in place of no_refine on line 46 (edge 14).
    const int edge14=45;
    const int col=int(ed->lineText(edge14).indexOf("no_refine"));
    ed->setFocus(); ed->setCursorPosition(edge14,col+7);
    QElapsedTimer typed; typed.start();
    QTest::keyClick(ed,Qt::Key_Backspace);
    check(ed->lineText(edge14).contains("no_refne") && !ed->lineText(edge14).contains("no_refine"),"typed no_refne on line 46");
    while(countCode(problemsNow(),"IDE-L01",edge14)==0 && typed.elapsed()<3000) QTest::qWait(10);
    const qint64 local=typed.elapsed();
    check(countCode(problemsNow(),"IDE-L01",edge14)==1 && local<=1000,QString("the local warning appears within 1 s (%1 ms)").arg(local));
    QString l01;
    for(const auto &p:problemsNow()) if(p.code=="IDE-L01") l01=p.message;
    check(l01=="Unknown edge attribute no_refne. Closest datafile keyword: no_refine.","the mockup's Problems text: "+l01);
    check(counts->text().startsWith(QString::fromUtf8("✖ 0")) && !counts->text().contains(QString::fromUtf8("⚠ 0")),
          "the status counts it as a warning, as the engine does (WARNING 2110): "+counts->text());
    const QByteArray typo=bytes();
    { const bool done=waitPreview(5000-int(typed.elapsed())); const qint64 ms=typed.elapsed();
      check(done && ms<=5000,QString("the preview engine answers within 5 s (%1 ms after the keystroke)").arg(ms)); }
    const auto typoPreview=ws->previewOutcome(doc);
    const QString typoFile=QDir(cliTemp.path()).filePath("typo.fe");
    writeAll(typoFile,typo);
    const CliRun cliTypo=runCli(typoFile);
    check(!cliTypo.first.isEmpty(),QString("a fresh evolver.exe -x run of the same bytes: exit %1, %2").arg(cliTypo.exit).arg(cliTypo.first));
    // R-1: the engine only warns about an unknown token in an element row.
    check(typoPreview.accepted==(cliTypo.exit==0),QString("the preview's verdict matches the CLI exit code (accepted %1, exit %2)")
          .arg(typoPreview.accepted).arg(cliTypo.exit));
    check(output->plainOutput().contains(cliTypo.first),"Engine output holds the CLI's first diagnostic line verbatim: "+cliTypo.first);
    bool engineRow=false;
    for(const auto &m:typoPreview.messages)
        if((cliTypo.first.contains(m.text.trimmed()) || m.text.contains(cliTypo.first)) && m.line==46) engineRow=true;
    check(engineRow,"the preview names line 46 for it");
    if(typoPreview.accepted)
        ruling("R-1 (Task 26): the card expects the preview to reject no_refne at line 46; the engine (and evolver.exe -x) "
               "only warn: \""+cliTypo.first+"\", exit 0. The preview reports the warning at line 46 and is accepted; "
               "the rejection path is checked with card D's broken face loop below.");
    check(status->text().startsWith("Preview: accepted") && status->text().endsWith(QString::fromUtf8("· 1 warning")),"the status says accepted with 1 warning: "+status->text());

    // 2. Card D: face 2 lists 6 for -6 (line 52).
    const int face2=51;
    const int minus6=int(ed->lineText(face2).indexOf("-6"));
    ed->setCursorPosition(face2,minus6+1);
    typed.restart();
    QTest::keyClick(ed,Qt::Key_Backspace);
    check(ed->lineText(face2)=="2   2 11 6 -10","face 2 now lists 6");
    while(countCode(problemsNow(),"IDE-L05",face2)==0 && typed.elapsed()<3000) QTest::qWait(10);
    { const qint64 ms=typed.elapsed();
      check(countCode(problemsNow(),"IDE-L05",face2)==1 && ms<=1000,QString("the broken loop is an error within 1 s (%1 ms)").arg(ms)); }
    Problem broken;
    for(const auto &p:problemsNow()) if(p.code=="IDE-L05") broken=p;
    check(broken.fixes.size()==2 && broken.fixes[0].first==QString("Change 6 to %1").arg(QChar(0x2212))+"6" &&
          broken.fixes[1].first=="Reverse the whole loop","card D's fixes in order: "+(broken.fixes.isEmpty()?QString():broken.fixes[0].first));
    bool hint=false;
    for(const auto &h:ed->hints()) if(h.kind==InlayHint::Kind::Error && h.line==face2 && h.text=="loop breaks at vertex 7") hint=true;
    check(hint,"the row says \"loop breaks at vertex 7\" after its text");
    const QByteArray both=bytes();
    { const bool done=waitPreview(5000-int(typed.elapsed())); const qint64 ms=typed.elapsed();
      check(done && ms<=5000,QString("the preview engine answers within 5 s (%1 ms after the keystroke)").arg(ms)); }
    const auto bothPreview=ws->previewOutcome(doc);
    const QString bothFile=QDir(cliTemp.path()).filePath("broken.fe");
    writeAll(bothFile,both);
    const CliRun cliBoth=runCli(bothFile);
    static const QRegularExpression error2112(QStringLiteral("DATAFILE ERROR 2112:[^\\r\\n]*"));
    const QString cliError=error2112.match(cliBoth.all).captured(0).trimmed();
    check(cliBoth.exit!=0 && !cliError.isEmpty(),QString("evolver.exe -x rejects the same bytes: exit %1, %2").arg(cliBoth.exit).arg(cliError));
    check(!bothPreview.accepted && rejectedLine(bothPreview)==52 && status->text()=="Preview: rejected line 52",
          "the preview rejects at line 52: "+status->text());
    check(output->plainOutput().contains(cliError),"Engine output holds the engine's error verbatim");
    check(output->plainOutput().contains(cliBoth.first),"and the CLI's first diagnostic line: "+cliBoth.first);
    bool previewRow=false;
    for(const auto &p:problemsNow())
        if(p.source==SourceEngine && p.severity==LintError && p.range.line==face2 &&
           p.message.startsWith("Preview engine rejected the file at line 52")) previewRow=true;
    check(previewRow,"Problems has the mockup's preview row at line 52");

    // Captures in this state: the whole window in both themes, card D, Problems, Engine output.
    auto showLines=[&] { ed->setFirstVisibleLine(30); ed->setCursorPosition(face2,minus6); ed->setFocus(); };
    QImage cardD;
    for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}) {
        Theme::setOverride(scheme); Theme::apply(*qApp); ws->applyTheme(scheme);
        bottom->setCurrentWidget(panel);
        showLines(); QTest::qWait(200);
        const QString name=scheme==Theme::Scheme::Dark?"dark":"light";
        check(shell.grab().save(out.filePath("diagnostics-"+name+".png")),"capture diagnostics-"+name+".png");
        check(panel->grab().save(out.filePath("problems-"+name+".png")),"capture problems-"+name+".png");
        bottom->setCurrentWidget(output); QTest::qWait(100);
        check(output->grab().save(out.filePath("engine-output-"+name+".png")),"capture engine-output-"+name+".png");
        bottom->setCurrentWidget(panel);
        // Ctrl+. on the broken row: the problem text and its fixes (card D).
        showLines(); ed->setCursorPosition(face2,minus6); QTest::qWait(100);
        QStringList titles; bool shown=false;
        ws->showMenu=[&](const QPoint &at,QMenu *menu) {
            for(auto *a:menu->actions()) if(!qobject_cast<QWidgetAction *>(a)) titles<<a->text();
            // Drawn without showing it: a popup at a point off the desktop would
            // be moved onto a real screen. The rows above the caret, then the menu.
            menu->ensurePolished(); menu->resize(menu->sizeHint());
            const QImage drawn=menu->grab().toImage();
            const QPoint inside=ed->viewport()->mapFromGlobal(at);
            const int lh=int(ed->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT,0UL));
            const QRect crop(0,qMax(0,inside.y()-4*lh),qMin(ed->viewport()->width(),qMax(ed->viewport()->width()*3/5,inside.x()+menu->width()+8)),
                             4*lh+menu->height()+lh);
            QImage pic=ed->viewport()->grab(crop).toImage();
            QPainter p(&pic);                    // logical coordinates: the images carry their pixel ratio
            p.drawImage(QPoint(inside.x(),inside.y()-crop.y()),drawn);
            p.end();
            if(scheme==Theme::Scheme::Dark) cardD=pic;
            check(!drawn.isNull() && pic.save(out.filePath("card-D-"+name+".png")),"capture card-D-"+name+".png");
            shown=true;
        };
        QTest::keyClick(ed,Qt::Key_Period,Qt::ControlModifier);
        // The line has two problems. The engine's error comes first: Learn has a guide for it.
        check(shown && titles.size()==3 && titles[0]=="Fix guide" && titles[1].endsWith(broken.fixes.value(0).first) && titles[2].endsWith("Reverse the whole loop"),
              "Ctrl+. lists card D's fixes: "+titles.join(" | "));
        ws->showMenu=nullptr;
    }
    Theme::setOverride(std::nullopt); Theme::apply(*qApp); ws->applyTheme(Theme::current());
    check(sideBySide(mockup,QRect(26,2210,474,350),cardD,out.filePath("card-D-side-by-side.png")),"side by side card-D-side-by-side.png");

    // 3. The quick fix of the typo through Ctrl+. on line 46.
    QString applied;
    ws->showMenu=[&](const QPoint &,QMenu *menu) {
        for(auto *a:menu->actions()) if(!qobject_cast<QWidgetAction *>(a)) { applied=a->text(); a->trigger(); break; }
    };
    ed->setFocus(); ed->setCursorPosition(edge14,col+2);
    QTest::keyClick(ed,Qt::Key_Period,Qt::ControlModifier);
    ws->showMenu=nullptr;
    QByteArray faceOnly=original; faceOnly.replace("2   2 11 -6 -10","2   2 11 6 -10");
    check(applied.endsWith("Replace with no_refine") && bytes()==faceOnly,"Ctrl+. Replace with no_refine restores line 46 byte for byte ("+applied+")");
    // 4. Flip sign through the Problems lightbulb.
    QElapsedTimer t; t.start();
    while(countCode(problemsNow(),"IDE-L01")>0 && t.elapsed()<3000) QTest::qWait(20);
    bottom->setCurrentWidget(panel); QTest::qWait(50);
    int row=-1;
    for(int i=0;i<panel->shown().size();++i) if(panel->shown()[i].code=="IDE-L05") row=i;
    check(row>=0 && panel->tree()->topLevelItem(row)->text(3).contains("Change 6 to"),"the Problems row shows the lightbulb fix");
    if(row>=0) emit panel->tree()->itemClicked(panel->tree()->topLevelItem(row),3);
    check(bytes()==original,"the lightbulb's Change 6 to -6 restores the file byte for byte");
    t.restart();
    while(!(countCode(problemsNow(),"IDE-L05")==0 && countCode(problemsNow(),"IDE-L01")==0) && t.elapsed()<3000) QTest::qWait(20);
    check(countCode(problemsNow(),"IDE-L05")==0 && countCode(problemsNow(),"IDE-L01")==0,"the local error and warning are gone");
    { const bool done=waitPreview(6000); check(done && ws->previewOutcome(doc).accepted,"the preview accepts the restored file: "+status->text()); }

    // 5. Card F: format the edges (lines 33-48) with Ctrl+K Ctrl+F.
    auto rowsShot=[&](int line,int count) {
        ed->setFirstVisibleLine(qMax(0,line-3)); QTest::qWait(120);
        const int lh=int(ed->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT,0UL));
        const long pos=ed->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE,(unsigned long)line);
        const int y=int(ed->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION,0UL,pos));
        return ed->viewport()->grab(QRect(0,y,ed->viewport()->width()*11/20,count*lh)).toImage();
    };
    const QString beforeFormat=ed->text();
    ed->setFocus(); ed->setSelection(32,0,47,int(ed->lineText(47).size()));
    QTest::keyClick(ed,Qt::Key_K,Qt::ControlModifier); QTest::keyClick(ed,Qt::Key_F,Qt::ControlModifier);
    const QString afterFormat=ed->text();
    const QStringList a=beforeFormat.split(u'\n'), b=afterFormat.split(u'\n');
    bool inside=a.size()==b.size(), changedInside=false;
    for(int i=0;i<a.size() && i<b.size();++i) {
        if(a[i]!=b[i] && (i<32 || i>47)) inside=false;
        if(a[i]!=b[i]) changedInside=true;
    }
    check(changedInside && inside,"Ctrl+K Ctrl+F changes only the selected edge rows");
    check(sameTokens(beforeFormat,afterFormat,false),"the guard: the token stream is unchanged");
    check(ed->lineText(44)=="13   9 10  no_refine fixed  /* for table top */" && ed->lineText(47)=="16  12  9  no_refine fixed",
          "edges 13-16 as in card F: "+ed->lineText(44)+" / "+ed->lineText(47));
    {   // Card F: rows 13-16 before and after, one above the other.
        ed->undo(); const QImage before=rowsShot(44,4);
        ed->redo(); const QImage after=rowsShot(44,4);
        QImage cardF(qMax(before.width(),after.width()),before.height()+after.height()+int(40*before.devicePixelRatio()),QImage::Format_RGB32);
        cardF.setDevicePixelRatio(before.devicePixelRatio()); cardF.fill(QColor("#1d2126"));
        QPainter p(&cardF); p.setPen(QColor("#8b949e"));
        const int h=int(before.height()/before.devicePixelRatio());
        p.drawText(QPoint(6,14),"before"); p.drawImage(QPoint(0,20),before);
        p.drawText(QPoint(6,h+34),"after"); p.drawImage(QPoint(0,h+40),after); p.end();
        check(ed->lineText(44)=="13   9 10  no_refine fixed  /* for table top */","redo gives the formatted rows back");
        check(sideBySide(mockup,QRect(1026,2210,474,350),cardF,out.filePath("card-F-side-by-side.png")),"side by side card-F-side-by-side.png");
    }
    ed->undo();
    check(bytes()==original,"one Undo restores the bytes");
    QTest::keyClick(ed,Qt::Key_F,Qt::ShiftModifier|Qt::AltModifier);
    check(sameTokens(beforeFormat,ed->text(),false) && ed->text()!=beforeFormat,"Shift+Alt+F formats the whole file with the same tokens");
    ed->undo();
    check(bytes()==original,"and one Undo restores it");

    // 6. #define after read.
    const int last=ed->lines()-1;
    ed->setCursorPosition(last,int(ed->lineText(last).size()));
    QTest::keyClick(ed,Qt::Key_Return);
    QTest::keyClicks(ed,"#define X 1");
    t.restart();
    while(countCode(problemsNow(),"IDE-L11")==0 && t.elapsed()<3000) QTest::qWait(10);
    const qint64 defineMs=t.elapsed();
    Problem define;
    for(const auto &p:problemsNow()) if(p.code=="IDE-L11") define=p;
    check(define.severity==LintWarning && define.range.line==last+1 && defineMs<=1000,
          QString("#define after read is a warning, as in the engine (WARNING 2853) (%1 ms): %2").arg(defineMs).arg(define.message));
    for(int i=0;i<40 && bytes()!=original;++i) ed->undo();
    check(bytes()==original,"Undo restores the file");
    check(readAll(copy)==original,"the file on disk was never written");

    // 7. FIX-156: a check reads the surface and runs no command of the file.
    {
        const QString scripted=QDir(temp.path()).filePath("scripted.fe");
        const QStringList before=QDir(temp.path()).entryList(QDir::Files);
        QByteArray source=original.left(original.lastIndexOf("\nread"));
        source+="\nread\nprintf \"ran\\n\" >>> \"canary.txt\"\nr\ndump \"canary.dmp\"\n";
        check(writeAll(scripted,source) && ws->openFile(scripted,&why),"opens a datafile whose read section writes files "+why);
        const int sd=ws->currentIndex();
        QElapsedTimer s; s.start();
        while((ws->previewRunning(sd) || !ws->previewOutcome(sd).ran) && s.elapsed()<10000) QTest::qWait(20);
        QStringList after=QDir(temp.path()).entryList(QDir::Files); after.removeAll("scripted.fe");
        check(ws->previewOutcome(sd).ran && ws->previewOutcome(sd).accepted,"FIX-156: the preview accepts its surface");
        check(after==before,"FIX-156: the check runs no command: files beside the document "+after.join(", "));
        check(output->toPlainText().section(u'\n',0,0).contains("read section was not run"),"FIX-156: Engine output says the read section was not run");
        ws->closeDocument(sd); QTest::qWait(30);
    }

    if(mode) mode->setCurrentIndex(0);
    QTest::qWait(100);
    log<<(passed?"ROUTE PASS\n":"ROUTE FAIL\n");
    return passed?0:1;
}
