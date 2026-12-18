// Editor workspace Task 22 (D-238): navigation and search in the real window,
// through the production keys, panels and popups: F12, Shift+F12 (card K),
// Alt+F12, Back, bookmarks, Go to anything (card H), the find bar, project
// search with its replace preview (card G) and the F2 rename preview with
// Apply and Undo. Checkpoint C captures are written beside checks.txt.
#include "verify_workspacecommon.h"
#include "engine.h"
#include "shell.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/feindex.h"
#include "ide/findbar.h"
#include "ide/gotobox.h"
#include "ide/peekview.h"
#include "ide/referencespanel.h"
#include "ide/renamepreview.h"
#include "ide/searchpanel.h"
#include "theme.h"

#include <QApplication>
#include <QAbstractButton>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QSplitter>
#include <QTabWidget>
#include <QPainter>
#include <QPushButton>
#include <QLabel>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTextStream>
#include <QToolButton>
#include <QTreeWidget>
#include <QtTest/QTest>

#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#endif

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
// A widget's own capture (device pixels follow the screen's ratio).
QImage shot(QWidget *w) { return w->grab().toImage(); }
}

int verifyIdeNavigation(Shell &shell,Engine &active,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) { log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok; };
    auto note=[&](const QString &text) { log<<"MEASURED "<<text<<'\n'; log.flush(); };
    QElapsedTimer wait; wait.start();
    while(!(active.ready && !active.busy()) && wait.elapsed()<30000) QTest::qWait(20);
    check(active.ready,"real engine ready");
    const QString mockup=QDir::current().filePath("planning/ide/mockup-v1.png");

    // A project folder with a copy of mound.fe and a script that uses angle.
    QTemporaryDir temp;
    const QString copy=QDir(temp.path()).filePath("mound.fe"), script=QDir(temp.path()).filePath("mound_sweep.cmd");
    const QByteArray original=readAll(QDir::current().filePath("fe/mound.fe"));
    const QByteArray sweep="// Sweep the contact angle.\r\nangle := 60; gogo\r\nprint angle\r\n";
    check(writeAll(copy,original) && writeAll(script,sweep),"a project folder with mound.fe and mound_sweep.cmd");
    auto mode=WorkspaceEvidence::selector(shell);
    if(mode) mode->setCurrentIndex(1);
    QTest::qWait(200);
    auto *ws=shell.editorWorkspace;
    QString why;
    check(ws && ws->openFile(copy,&why),"opens the copy of fe/mound.fe "+why);
    FeEditor *ed=ws?ws->currentEditor():nullptr;
    if(!ed) { log<<"ROUTE FAIL\n"; return 1; }
    ws->askYesNo=[](const QString &) { return true; };
    auto waitIndex=[&] {
        QElapsedTimer t; t.start();
        while(!ws->indexAt(ws->currentIndex()) && t.elapsed()<5000) QTest::qWait(20);
        return ws->indexAt(ws->currentIndex())!=nullptr;
    };
    check(waitIndex(),"the index is ready");
    ed->setFocus(); QTest::qWait(50);
    auto caret=[&] { int l=0,c=0; ws->currentEditor()->getCursorPosition(&l,&c); return l; };
    const int face2=51, minus10=int(ed->lineText(face2).indexOf("-10"));

    // F12 from face 2's -10 to edge 10 (line 42), Alt+Left back.
    ed->setCursorPosition(face2,minus10+1);
    QTest::keyClick(ed,Qt::Key_F12);
    check(caret()==41,QString("F12 from -10 on line 52 lands on edge 10, line 42 (line %1)").arg(caret()+1));
    QTest::keyClick(ed,Qt::Key_Left,Qt::AltModifier);
    check(caret()==face2,QString("Alt+Left returns to line 52 (line %1)").arg(caret()+1));
    QTest::keyClick(ed,Qt::Key_Right,Qt::AltModifier);
    check(caret()==41,"Alt+Right goes forward to line 42 again");
    QTest::keyClick(ed,Qt::Key_Left,Qt::AltModifier);

    // Shift+F12 on vertex 6 (line 24): the card K groups.
    ed->setCursorPosition(23,0);
    QTest::keyClick(ed,Qt::Key_F12,Qt::ShiftModifier);
    auto *refs=ws->referencesPanel();
    const auto &r=refs->result();
    QStringList groups; for(const auto &g:r.groups) groups<<QString("%1 %2").arg(g.title).arg(g.items.size());
    check(r.valid && r.subject=="vertex 6" && groups==QStringList({"as an edge end 3","on face loops (through edges) 3","in read commands 0"}),
          "Shift+F12 on vertex 6 gives the card K groups: "+groups.join(" | "));
    check(refs->isVisible() && refs->tree()->topLevelItemCount()==3,"the References tab shows them");
    QTest::qWait(100);
    const QImage cardK=shot(refs);
    check(cardK.save(out.filePath("card-K.png")),"capture card-K.png");
    {   // Activating a row moves the caret there.
        auto *row=refs->tree()->topLevelItem(1)->child(1);
        refs->tree()->setCurrentItem(row);
        emit refs->tree()->itemActivated(row,0);
        check(caret()==51,"activating face 2 in References moves the caret to line 52");
    }

    {   // The activity bar: every button does something.
        auto button=[&](const char *n) { return ws->findChild<QToolButton *>(QString("ideActivity_")+n); };
        auto *side=ws->findChild<QSplitter *>("ideSide");
        auto *outlineView=ws->findChild<QWidget *>("ideOutline");
        auto *marks=ws->findChild<QListWidget *>("ideBookmarks");
        auto *bottom=ws->findChild<QTabWidget *>("ideBottom");
        bool ok=side && button("Files") && button("Search") && button("Outline") && button("Bookmarks") && button("Settings");
        check(ok,"the activity bar has its five buttons");
        if(ok) {
            QTest::mouseClick(button("Bookmarks"),Qt::LeftButton); QTest::qWait(30);
            check(side->isVisible() && button("Bookmarks")->isChecked() && !button("Files")->isChecked() && marks && ws->window()->focusWidget()==marks,
                  "Bookmarks shows the side panel and focuses the bookmark list");
            QTest::mouseClick(button("Outline"),Qt::LeftButton); QTest::qWait(30);
            check(button("Outline")->isChecked() && !button("Bookmarks")->isChecked() && outlineView && ws->window()->focusWidget()==outlineView,
                  "Outline becomes the current pane");
            QTest::mouseClick(button("Outline"),Qt::LeftButton); QTest::qWait(30);
            check(!side->isVisible(),"a second click on the current pane hides the side panel");
            QTest::mouseClick(button("Files"),Qt::LeftButton); QTest::qWait(30);
            check(side->isVisible() && button("Files")->isChecked(),"Files shows the side panel again");
            QTest::mouseClick(button("Search"),Qt::LeftButton); QTest::qWait(30);
            check(bottom && bottom->currentWidget()==ws->searchPanel(),"Search opens the project search tab");
            QStringList items; bool shown=false;
            ws->showMenu=[&](const QPoint &,QMenu *m) { shown=true; for(auto *a:m->actions()) if(!a->isSeparator() && a->isVisible()) items<<a->text(); };
            QTest::mouseClick(button("Settings"),Qt::LeftButton); QTest::qWait(30);
            ws->showMenu=nullptr;
            check(shown && items.contains("Minimap") && items.contains("Split view") && items.contains("Math view") && items.contains("Appearance…"),
                  "Settings opens the editor options menu: "+items.join(", "));
            ed->setFocus();
        }
    }

    // Alt+F12: the peek of edge 10 under face 2.
    ed->setFocus(); ed->setFirstVisibleLine(30); ed->setCursorPosition(face2,minus10+1);
    QTest::keyClick(ed,Qt::Key_F12,Qt::AltModifier);
    PeekView *peek=ws->peekView(ws->currentIndex());
    check(peek && peek->isVisible() && peek->targetLine()==41 && peek->editor()->isReadOnly(),"Alt+F12 peeks edge 10 read-only");
    QTest::qWait(100);
    const QImage peekShot=ed->viewport()->grab().toImage();
    check(peekShot.save(out.filePath("peek.png")),"capture peek.png");
    if(peek) QTest::keyClick(peek->editor(),Qt::Key_Escape);
    check(peek && !peek->isVisible() && caret()==face2,"Esc closes the peek and stays on line 52");

    // Bookmarks: Ctrl+F2 on edge 13, an edit above, then an edit outside.
    ed->setFocus(); ed->setCursorPosition(44,0);
    QTest::keyClick(ed,Qt::Key_F2,Qt::ControlModifier);
    check(ed->bookmarkLines()==QVector<int>({44}) && ws->bookmarkList()->count()==1,"Ctrl+F2 bookmarks line 45");
    ed->insertAt("// a note\n",10,0);
    check(ed->bookmarkLines()==QVector<int>({45}),"an edit above moves the bookmark to line 46");
    ed->undo(); QTest::qWait(50);
    {   // Three lines added at the top on disk; the bookmark finds its text again.
        QByteArray changed="// one\r\n// two\r\n// three\r\n"+original;
        QTest::qWait(1100);                     // a new modification time
        check(writeAll(copy,changed),"the file changes outside the Editor");
        ws->checkDisk(); waitIndex();
        check(ed->bookmarkLines()==QVector<int>({47}) && ed->lineText(47).startsWith("13"),
              QString("after the reload the bookmark is on edge 13, line 48 (%1)").arg(ed->bookmarkLines().value(0)+1));
        QTest::qWait(1100);
        writeAll(copy,original); ws->checkDisk(); waitIndex();
        check(ed->bookmarkLines()==QVector<int>({44}),"restoring the file puts it back on line 45");
    }
    const QImage marks=shot(ws->bookmarkList());
    check(marks.save(out.filePath("bookmarks.png")),"capture bookmarks.png");
    ed->setFocus(); ed->setCursorPosition(44,0);
    QTest::keyClick(ed,Qt::Key_F2,Qt::ControlModifier);
    check(ed->bookmarkLines().isEmpty() && ws->bookmarkList()->count()==0,"Ctrl+F2 again removes it (and its saved entry)");

    // Ctrl+P face 7 (card H); Ctrl+Shift+O @gogo; Ctrl+G :45.
    GoToBox *go=ws->goToBox();
    ed->setFocus(); ed->setCursorPosition(0,0);
    QTest::keyClick(ed,Qt::Key_P,Qt::ControlModifier);
    check(go->isVisible() && go->input()->text().isEmpty(),"Ctrl+P opens Go to anything");
    QTest::keyClicks(go->input(),"face 7");
    QStringList rows; for(const auto &c:go->rows()) rows<<c.label;
    check(rows.mid(0,3)==QStringList({"face 7","edge 7","vertex 7"}),"face 7 first, then edge 7 and vertex 7: "+rows.join(", "));
    QTest::qWait(100);
    const QImage cardH=shot(go);
    check(cardH.save(out.filePath("card-H.png")),"capture card-H.png");
    QTest::keyClick(go->input(),Qt::Key_Return);
    check(!go->isVisible() && caret()==55,QString("Enter goes to face 7, line 56 (line %1)").arg(caret()+1));
    ed->setFocus();
    QTest::keyClick(ed,Qt::Key_O,Qt::ControlModifier|Qt::ShiftModifier);
    QTest::keyClicks(go->input(),"gogo");
    check(go->input()->text()=="@gogo" && go->rows().size()==5,QString("Ctrl+Shift+O @gogo lists 5 procedures (%1)").arg(go->rows().size()));
    QTest::keyClick(go->input(),Qt::Key_Escape);
    ed->setFocus();
    QTest::keyClick(ed,Qt::Key_G,Qt::ControlModifier);
    QTest::keyClicks(go->input(),"45"); QTest::keyClick(go->input(),Qt::Key_Return);
    check(caret()==44,"Ctrl+G :45 goes to line 45");
    ed->setFocus();
    QTest::keyClick(ed,Qt::Key_T,Qt::ControlModifier);
    {   QElapsedTimer t; t.start(); while(!ws->projectIndexReady() && t.elapsed()<10000) QTest::qWait(20);
        note(QString("project index of 2 files: %1 ms").arg(t.elapsed())); }
    QTest::keyClicks(go->input(),"gogo");
    int moundProcedures=0;
    for(const auto &result:go->rows())
        if(QFileInfo(result.path)==QFileInfo(copy)) ++moundProcedures;
    check(moundProcedures==5 && go->projectScope(),"Ctrl+T searches the project's symbols");
    QTest::keyClick(go->input(),Qt::Key_Escape);

    // The find bar: Ctrl+F angle, F3, Esc. A diagnostic survives Find.
    using SB=QsciScintillaBase;
    ed->SendScintilla(SB::SCI_SETINDICATORCURRENT,21UL);
    ed->SendScintilla(SB::SCI_INDICATORFILLRANGE,0UL,1L);
    ed->setFocus(); ed->setCursorPosition(0,0);
    QTest::keyClick(ed,Qt::Key_F,Qt::ControlModifier);
    FindBar *find=ws->findBar();
    QTest::keyClicks(find->findEdit(),"angle");
    const int inFile=int(ed->text().count("angle",Qt::CaseInsensitive));
    check(find->isVisible() && find->matches().size()==inFile,QString("Ctrl+F angle: %1 matches, every one in the file (%2)").arg(find->matches().size()).arg(inFile));
    QTest::keyClick(find->findEdit(),Qt::Key_F3);
    check(find->current()==1,"F3 moves to the next match");
    QTest::keyClick(find->findEdit(),Qt::Key_F3,Qt::ShiftModifier);
    check(find->current()==0,"Shift+F3 moves back");
    const QImage findShot=shot(find);
    check(findShot.save(out.filePath("find-bar.png")),"capture find-bar.png");
    QTest::keyClick(find->findEdit(),Qt::Key_Escape);
    check(!find->isVisible(),"Esc closes the find bar");
    check(ed->SendScintilla(SB::SCI_INDICATORVALUEAT,21UL,0L)!=0,"Find preserves diagnostic indicator");
    ed->SendScintilla(SB::SCI_SETINDICATORCURRENT,21UL);
    ed->SendScintilla(SB::SCI_INDICATORCLEARRANGE,0UL,1L);

    // Card G: project search for angle without comments, the preview, Cancel.
    ed->setFocus();
    QTest::keyClick(ed,Qt::Key_F,Qt::ControlModifier|Qt::ShiftModifier);
    SearchPanel *search=ws->searchPanel();
    search->queryEdit()->setText("angle");
    search->replaceEdit()->setText("theta");
    search->findChild<QAbstractButton *>("ideSearchComments")->setChecked(false);
    search->runSearch();
    QStringList files; for(const auto &f:search->matches()) files<<QString("%1 %2").arg(QFileInfo(f.path).fileName()).arg(f.matches.size());
    check(files==QStringList({"mound.fe 6","mound_sweep.cmd 2"}),"card G: angle outside comments: "+files.join(", "));
    bool preview=search->results()->topLevelItemCount()==2 &&
                 search->results()->topLevelItem(0)->child(0)->text(0).contains(QString::fromUtf8("angle → theta"));
    check(preview,"the replace preview shows old and new: "+(search->results()->topLevelItemCount()?search->results()->topLevelItem(0)->child(0)->text(0):QString()));
    QTest::qWait(100);
    const QImage cardG=shot(search);
    check(cardG.save(out.filePath("card-G.png")),"capture card-G.png");
    QString asked;
    ws->askYesNo=[&](const QString &q) { asked=q; return false; };
    search->findChild<QToolButton *>("ideSearchReplaceAll")->click();
    check(asked.contains("Replace 8 matches in 2 files"),"Replace all asks with the counts: "+asked);
    check(readAll(copy)==original && readAll(script)==sweep && ws->stateAt(ws->currentIndex())->toBytes(ed->text())==original,
          "Cancel changes nothing, on disk or in the editor");
    ws->askYesNo=[](const QString &) { return true; };

    // F2 on angle: the rename preview over mound.fe and the open script, Apply, Undo.
    check(ws->openFile(script,&why),"opens mound_sweep.cmd beside it");
    FeEditor *sweepEditor=ws->currentEditor();
    ws->setCurrent(ws->indexOfPath(copy)); ed=ws->currentEditor(); waitIndex();
    ed->setFocus(); ed->setCursorPosition(4,int(ed->lineText(4).indexOf("angle"))+1);
    QTest::keyClick(ed,Qt::Key_F2);
    RenamePreview *rename=ws->renamePreview();
    check(rename->isVisible() && rename->nameEdit()->text()=="angle","F2 opens the rename preview with angle");
    rename->nameEdit()->setText("edges");
    check(!rename->applyButton()->isEnabled(),"edges is refused: "+rename->plan().refusal);
    rename->nameEdit()->setText("theta");
    int inMound=0, inScript=0;
    for(const auto &f:rename->plan().files) { if(f==QFileInfo(copy).absoluteFilePath()) ++inMound; if(f==QFileInfo(script).absoluteFilePath()) ++inScript; }
    check(rename->applyButton()->isEnabled() && inMound==6 && inScript==2,
          QString("theta: 6 edits in mound.fe and 2 in the script (%1, %2)").arg(inMound).arg(inScript));
    QTest::qWait(100);
    const QImage renameShot=shot(rename);
    check(renameShot.save(out.filePath("rename-preview.png")),"capture rename-preview.png");
    rename->applyButton()->click();
    check(!rename->isVisible() && ed->lineText(4).startsWith("PARAMETER theta = 90") && sweepEditor->text().contains("print theta"),
          "Apply renames in both documents");
    check(ed->lineText(2).contains("Contact angle") && ed->lineText(67).contains("contact angle"),"the comments on lines 3 and 68 keep angle");
    ed->undo(); sweepEditor->undo();
    check(ws->stateAt(ws->indexOfPath(copy))->toBytes(ed->text())==original &&
          ws->stateAt(ws->indexOfPath(script))->toBytes(sweepEditor->text())==sweep,"one Undo in each document restores the bytes");
    check(readAll(copy)==original && readAll(script)==sweep,"the files on disk were never written");

    // Full-window captures with References and the peek, dark and light.
    ws->setCurrent(ws->indexOfPath(copy)); ed=ws->currentEditor();
    for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}) {
        Theme::setOverride(scheme); Theme::apply(*qApp); ws->applyTheme(scheme);
        QTest::qWait(150);
        ed->setFocus(); ed->setCursorPosition(23,0);
        QTest::keyClick(ed,Qt::Key_F12,Qt::ShiftModifier);
        ed->setFirstVisibleLine(30); ed->setCursorPosition(face2,minus10+1);
        QTest::keyClick(ed,Qt::Key_F12,Qt::AltModifier);
        QTest::qWait(150);
        const QString name=scheme==Theme::Scheme::Dark?"dark":"light";
        check(shell.grab().save(out.filePath("navigation-"+name+".png")),"capture navigation-"+name+".png");
        if(peek) QTest::keyClick(peek->editor(),Qt::Key_Escape);
        {   // Go to anything, the find bar and card G in this theme.
            ed->setFocus(); QTest::keyClick(ed,Qt::Key_P,Qt::ControlModifier); QTest::keyClicks(go->input(),"face 7"); QTest::qWait(80);
            check(shot(go).save(out.filePath("goto-"+name+".png")),"capture goto-"+name+".png");
            QTest::keyClick(go->input(),Qt::Key_Escape);
            ed->setFocus(); QTest::keyClick(ed,Qt::Key_F,Qt::ControlModifier); find->findEdit()->setText("angle"); QTest::qWait(80);
            check(shot(find).save(out.filePath("find-"+name+".png")),"capture find-"+name+".png");
            QTest::keyClick(find->findEdit(),Qt::Key_Escape);
            ed->setFocus(); QTest::keyClick(ed,Qt::Key_F,Qt::ControlModifier|Qt::ShiftModifier);
            search->queryEdit()->setText("angle"); search->replaceEdit()->setText("theta"); search->runSearch(); QTest::qWait(80);
            check(shot(search).save(out.filePath("search-"+name+".png")),"capture search-"+name+".png");
        }
        if(scheme==Theme::Scheme::Dark) {
            check(sideBySide(mockup,QRect(526,2970,474,328),cardK,out.filePath("card-K-side-by-side.png")),"side by side card-K-side-by-side.png");
            check(sideBySide(mockup,QRect(526,2583,474,362),cardH,out.filePath("card-H-side-by-side.png")),"side by side card-H-side-by-side.png");
            check(sideBySide(mockup,QRect(26,2583,474,362),cardG,out.filePath("card-G-side-by-side.png")),"side by side card-G-side-by-side.png");
        }
    }
    Theme::setOverride(std::nullopt); Theme::apply(*qApp); ws->applyTheme(Theme::current());
    if(mode) mode->setCurrentIndex(0);
    // F2 (FIX-082, FIX-095): a project edit commits the preview it showed or nothing.
    {
        ws->setCurrent(ws->indexOfPath(copy)); ed=ws->currentEditor();
        const QString extra=QDir(temp.path()).filePath("extra.cmd"), extra2=QDir(temp.path()).filePath("extra2.cmd");
        const QByteArray extraBytes="print angle\r\nangle := 30\n";                       // mixed line endings
        const QByteArray extra2Bytes="// caf\xC3\xA9 \xE2\x80\x94 multibyte\nprint angle\n";
        check(writeAll(extra,extraBytes) && writeAll(extra2,extra2Bytes),"F2: two closed scripts beside the two open documents");
        QString shown; const auto status=ws->statusMessage;
        ws->statusMessage=[&](const QString &m) { shown=m; if(status) status(m); };
        search->queryEdit()->setText("angle"); search->replaceEdit()->setText("theta");
        search->findChild<QAbstractButton *>("ideSearchComments")->setChecked(false);
        search->runSearch();
        int total=0; for(const auto &fm:search->matches()) total+=int(fm.matches.size());
        check(search->matches().size()==4 && total==11 && search->manifest().complete,
              QString("F2: angle in 4 files, 11 matches, complete search (%1, %2)").arg(search->matches().size()).arg(total));
        const QString edBefore=ed->text(), sweepBefore=sweepEditor->text();
        auto *replaceAllButton=search->findChild<QToolButton *>("ideSearchReplaceAll");
        const int angleColumn=int(ed->lineText(4).indexOf("angle"));
        // 1. The open document changes to an equal-length token between preview and commit.
        ws->askYesNo=[&](const QString &) {
            ed->setSelection(4,angleColumn,4,angleColumn+5); ed->replaceSelectedText("ANGLE"); return true;
        };
        replaceAllButton->click();
        log<<"F2 open stale: "<<shown<<'\n';
        check(shown.startsWith("Nothing changed") && shown.contains("mound.fe: changed since the preview") &&
              ed->lineText(4).contains("ANGLE") && !ed->text().contains("theta") && sweepEditor->text()==sweepBefore &&
              readAll(extra)==extraBytes && readAll(extra2)==extra2Bytes,
              "F2: an open document edited after the preview refuses the whole Replace all: "+shown);
        ed->undo();
        check(ed->text()==edBefore,"F2: Undo removes the concurrent edit");
        // 2. A closed file changes on disk between preview and commit.
        search->runSearch();
        const QByteArray extraChanged="print ANGLE\r\nangle := 30\n";
        ws->askYesNo=[&](const QString &) { return writeAll(extra,extraChanged); };
        replaceAllButton->click();
        log<<"F2 closed stale: "<<shown<<'\n';
        check(shown.contains("extra.cmd: changed since the preview") && readAll(extra)==extraChanged && readAll(extra2)==extra2Bytes &&
              ed->text()==edBefore && sweepEditor->text()==sweepBefore,
              "F2: a closed file changed on disk is not overwritten, and nothing else changes: "+shown);
        check(writeAll(extra,extraBytes),"F2: restore extra.cmd");
        // 3. The last closed write fails: the report counts what really changed.
        search->runSearch();
        ws->askYesNo=[](const QString &) { return true; };
        ws->projectWriter=[](QSaveFile &file,const QByteArray &bytes) -> qint64 {
            return file.fileName().endsWith("extra2.cmd")?0:file.write(bytes);
        };
        replaceAllButton->click();
        ws->projectWriter=nullptr;
        log<<"F2 failed commit: "<<shown<<'\n';
        check(shown.startsWith("Replaced 10 matches in 3 files; not changed: ") && shown.contains("extra2.cmd: incomplete write") &&
              shown.contains("; changed: ") && readAll(extra)=="print theta\r\ntheta := 30\n" && readAll(extra2)==extra2Bytes &&
              ed->lineText(4).contains("theta") && sweepEditor->text().contains("print theta"),
              "F2: a failed second write is reported with the exact counts and the files that did change: "+shown);
        ed->undo(); sweepEditor->undo();
        check(ed->text()==edBefore && sweepEditor->text()==sweepBefore,"F2: one Undo per open document restores both");
        check(writeAll(extra,extraBytes),"F2: restore extra.cmd again");
        // 4. A file opened after the preview, unchanged, takes the edit as an undoable change.
        search->runSearch();
        ws->askYesNo=[&](const QString &) { return ws->openFile(extra2,&why); };
        replaceAllButton->click();
        const int opened2=ws->indexOfPath(extra2);
        FeEditor *extra2Editor=opened2>=0?ws->editorAt(opened2):nullptr;
        log<<"F2 open after preview: "<<shown<<'\n';
        check(extra2Editor && extra2Editor->text().contains("print theta") && extra2Editor->text().contains(QString::fromUtf8("caf\xC3\xA9")) &&
              readAll(extra2)==extra2Bytes && shown.startsWith("Replaced 11 matches in 4 files") && !shown.contains("not changed"),
              "F2: a document opened after the preview gets the edit in the editor, not on disk: "+shown);
        if(extra2Editor) extra2Editor->undo();
        ed->undo(); sweepEditor->undo();
        check(extra2Editor && extra2Editor->text()==QString::fromUtf8(extra2Bytes) && ed->text()==edBefore && sweepEditor->text()==sweepBefore,
              "F2: Undo restores every open document");
        check(writeAll(extra,extraBytes),"F2: restore extra.cmd a third time");
        if(opened2>=0) ws->closeDocument(opened2);
        // 5. Rename: a document edited between the preview and Apply refuses the rename.
        ws->setCurrent(ws->indexOfPath(copy)); ed=ws->currentEditor(); waitIndex();
        ed->setFocus(); ed->setCursorPosition(4,angleColumn+1);
        QTest::keyClick(ed,Qt::Key_F2);
        rename->nameEdit()->setText("theta");
        const int printAt=int(sweepEditor->lineText(2).indexOf("angle"));
        sweepEditor->setSelection(2,printAt,2,printAt+5); sweepEditor->replaceSelectedText("ANGLE");
        const bool canApply=rename->applyButton()->isEnabled();
        rename->applyButton()->click();
        log<<"F2 rename stale: "<<shown<<'\n';
        check(canApply && shown.startsWith("Nothing changed") && shown.contains("mound_sweep.cmd: changed since the preview") &&
              ed->text()==edBefore && readAll(extra)==extraBytes,
              "F2: a rename whose preview is stale changes nothing: "+shown);
        sweepEditor->undo();
        if(rename->isVisible()) rename->hide();
        check(sweepEditor->text()==sweepBefore,"F2: Undo removes the edit made during the rename preview");
#ifdef Q_OS_WIN
        // 6. FIX-095: an unreadable file makes the search partial and Replace all refuses it.
        int fd=-1;
        _wsopen_s(&fd,reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(extra).utf16()),_O_RDONLY|_O_BINARY,_SH_DENYRW,_S_IREAD);
        search->runSearch();
        const QString summaryText=search->findChild<QLabel *>("ideSearchSummary")->text();
        QString asked2;
        ws->askYesNo=[&](const QString &q) { asked2=q; return true; };
        replaceAllButton->click();
        if(fd>=0) _close(fd);
        log<<"F2 partial: "<<summaryText<<" | "<<shown<<'\n';
        check(fd>=0 && summaryText.contains("partial search") && summaryText.contains("extra.cmd: cannot read") && asked2.isEmpty() &&
              shown.contains("needs a search of every file") && ed->text()==edBefore && readAll(extra2)==extra2Bytes,
              "FIX-095: an unreadable file is named, and Replace all refuses the partial search: "+summaryText);
#endif
        ws->askYesNo=[](const QString &) { return true; };
        ws->statusMessage=status;
        QFile::remove(extra); QFile::remove(extra2);
        search->runSearch();
    }
    {
        auto *closing=new EditorWorkspace(&shell);
        check(closing->openFile(copy,&why),"open a second workspace for close during indexing");
        closing->openGoTo("@",true);
        check(closing->closeDocument(closing->currentIndex()),"close indexed document with delivery pending");
        QElapsedTimer elapsed; elapsed.start();
        delete closing;
        check(elapsed.elapsed()<2000,"workspace closes without waiting for the project scan");
    }
    QTest::qWait(100);
    log<<(passed?"ROUTE PASS\n":"ROUTE FAIL\n");
    return passed?0:1;
}
