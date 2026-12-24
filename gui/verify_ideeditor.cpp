// Editor workspace Task 9 (D-238): the Editor core in the real window,
// through the production workspace selector and editor. Checkpoint A
// captures (dark and light) are written beside checks.txt.
#include "verify_workspacecommon.h"
#include "verify_input.h"
#include "engine.h"
#include "shell.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/breadcrumbbar.h"
#include "ide/feindex.h"
#include "ide/findbar.h"
#include "ide/minimap.h"
#include "refreshprobe.h"
#include "theme.h"

#include <QApplication>
#include <algorithm>
#include <QComboBox>
#include <QDockWidget>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QStatusBar>
#include <QPlainTextEdit>
#include <QTabBar>
#include <QTabWidget>
#include <QMenuBar>
#include <QMenu>
#include <QTimer>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QTemporaryDir>
#include <QTextStream>
#include <QtTest/QTest>

using namespace Ide;
namespace {
using SB=QsciScintillaBase;
QByteArray readAll(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray(); }
}

int verifyIdeEditor(Shell &shell,Engine &active,const QString &directory)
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

    QTemporaryDir temp; const QString copy=QDir(temp.path()).filePath("mound.fe");
    const QByteArray original=readAll(QDir::current().filePath("fe/mound.fe"));
    { QFile f(copy); f.open(QIODevice::WriteOnly); f.write(original); }
    check(!original.isEmpty(),"fe/mound.fe read from the repository");

    auto mode=WorkspaceEvidence::selector(shell);
    check(mode && mode->itemText(1)=="Editor","the workspace selector names Editor in place of Author");
    note(QString("Explore window %1x%2").arg(shell.width()).arg(shell.height()));
    if(mode) mode->setCurrentIndex(1);
    QTest::qWait(200);
    if(shell.editorWorkspace) note(QString("Editor minimum %1x%2, ribbon %3")
        .arg(shell.editorWorkspace->minimumSizeHint().width()).arg(shell.editorWorkspace->minimumSizeHint().height())
        .arg(shell.editorWorkspace->ribbon()->sizeHint().height()));
    auto *ws=shell.editorWorkspace;
    check(ws && ws->isVisible() && shell.findChild<QWidget *>("ribbonPage_Editor") &&
          shell.findChild<QWidget *>("ribbonPage_Editor")->isVisible(),"Editor workspace and its ribbon are shown");
    if(!ws) { log<<"ROUTE FAIL\n"; return 1; }
    for(const char *name:{"ideProjectTree","ideOutline","ideBookmarks","ideTabs","ideBreadcrumbs","ideBottom",
                          "ideProblems","ideReferences","ideEngineOutput","ideSearch","ideConsole","idePreview",
                          "ideInspector"})
        if(!ws->findChild<QWidget *>(name)) check(false,QString("object %1 exists").arg(name));
    // F19 moves the Editor row to the shared window status bar.
    for(const char *name:{"ideStatusPosition","ideStatusEncoding","ideStatusNewline"})
        check(shell.statusBar()->findChild<QLabel *>(name)!=nullptr,QString("object %1 exists").arg(name));
    check(!shell.modelDock->isVisible(),"Explore docks are hidden in the Editor");
    // Minimized runs start at the saved size without -qwindowgeometry.
    shell.resize(1600,shell.height());
    QCoreApplication::processEvents();
    check(shell.width()==1600,"start the folding check at exactly 1600 px");
    check(shell.width()<=1600,QString("the Editor fits the 1600 px route window (%1x%2)").arg(shell.width()).arg(shell.height()));
    // Checkpoint F: every shown ribbon label fits its button and no two
    // shown buttons overlap. Buttons hidden inside a folded group (QA-004)
    // are not on screen, so they are not measured; a group folds into one
    // menu button only when the row is too narrow, never at 1600 px.
    auto ribbonFits=[&](const QString &at) {
        QStringList squeezed; int previous=-1;
        auto buttons=ws->ribbon()->findChildren<QToolButton *>();
        int foldedShown=0;
        for(auto *b:buttons) if(b->objectName().startsWith("ribbonCollapsed_Editor_") && b->isVisibleTo(ws->ribbon())) ++foldedShown;
        buttons.erase(std::remove_if(buttons.begin(),buttons.end(),[&](QToolButton *b) {
            return !b->isVisibleTo(ws->ribbon()); }),buttons.end());
        std::sort(buttons.begin(),buttons.end(),[&](QToolButton *a,QToolButton *b) {
            return a->mapTo(ws->ribbon(),QPoint()).x()<b->mapTo(ws->ribbon(),QPoint()).x(); });
        for(auto *b:buttons) {
            QStringList items;
            if(b->menu()) for(auto *a:b->menu()->actions()) items<<a->text();
            note(QString("%1 %2 %3 [%4]").arg(at,b->parentWidget()->objectName(),b->objectName(),items.join(", ")));
            const int left=b->mapTo(ws->ribbon(),QPoint()).x(),text=b->fontMetrics().horizontalAdvance(b->text());
            if(b->width()<text+4 || left<previous)
                squeezed<<QString("%1 (width %2, text %3, left %4, previous right %5)")
                    .arg(b->text()).arg(b->width()).arg(text).arg(left).arg(previous);
            previous=left+b->width();
        }
        note(QString("Editor ribbon %1 px of %2, minimum %3").arg(ws->ribbon()->width()).arg(shell.width())
             .arg(ws->ribbon()->minimumSizeHint().width()));
        check(!buttons.isEmpty() && squeezed.isEmpty() && previous<=ws->ribbon()->width(),
              "every Editor ribbon label fits its button at "+at+" "+squeezed.join(", "));
        return foldedShown;
    };
    check(ribbonFits("1600 px")==0,"no Editor ribbon group folds at 1600 px");
    {   // QA-004: at 1024 px the groups fold into menu buttons instead of overlapping.
        const QSize wide=shell.size();
        shell.resize(1024,shell.height());
        for(int i=0;i<20 && shell.width()!=1024;++i) QTest::qWait(10);
        QCoreApplication::processEvents();
        note(QString("narrow window %1x%2, ribbon %3").arg(shell.width()).arg(shell.height()).arg(ws->ribbon()->width()));
        check(ribbonFits("1024 px")>0,"some Editor ribbon groups fold into menu buttons at 1024 px");
        check(shell.width()==1024,"exercise folding at exactly 1024 px");
        auto *view=ws->ribbon()->findChild<QToolButton *>("ribbonCollapsed_Editor_View");
        auto *mapButton=ws->ribbon()->findChild<QToolButton *>("ribbon_editor_minimap");
        auto toggleMap=[&] {
            if(!view || !view->isVisible() || !view->menu() || !mapButton || mapButton->isVisible()) return false;
            auto *menu=view->menu();
            const bool before=mapButton->isChecked();
            QTimer pick;
            pick.setSingleShot(true);
            QObject::connect(&pick,&QTimer::timeout,menu,[&] {
                for(auto *a:menu->actions()) {
                    if(a->text()=="Minimap" && a->isEnabled() && a->isChecked()==before && menu->isVisible()) {
                        QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,menu->actionGeometry(a).center());
                        break;
                    }
                }
                if(menu->isVisible()) menu->close();
            });
            pick.start(0);
            QTest::mouseClick(view,Qt::LeftButton);
            return mapButton->isChecked()!=before;
        };
        check(toggleMap() && toggleMap(),"folded View toggles Minimap and restores it on reopening");
        shell.resize(wide);
        for(int i=0;i<20 && shell.size()!=wide;++i) QTest::qWait(10);
        QCoreApplication::processEvents();
        check(ribbonFits("1600 px after the narrow window")==0,"the folded groups expand again at 1600 px");
        check(shell.width()==1600 && mapButton && mapButton->isVisible() && view && !view->isVisible(),
              "Minimap returns to the expanded View group at exactly 1600 px");
    }
    {   // QA-008: a 1366x768 screen at 150% gives 911 logical px; the Editor must fit it.
        const QSize wide=shell.size();
        shell.resize(900,shell.height());
        for(int i=0;i<20 && shell.width()!=900;++i) QTest::qWait(10);
        QCoreApplication::processEvents();
        note(QString("Editor at 900 px request: window %1, minimum hint %2").arg(shell.width()).arg(shell.minimumSizeHint().width()));
        check(shell.width()<=900 && shell.minimumSizeHint().width()<=900,"the Editor workspace fits a 900 px wide window");
        shell.resize(wide);
        for(int i=0;i<20 && shell.size()!=wide;++i) QTest::qWait(10);
        QCoreApplication::processEvents();
    }
    // QA-021: a 1280x720 screen at 125% gives 1024x576 logical px; QA-022: a
    // 1366x768 screen at 150% gives 911x512. The Editor with the History and
    // Console docks shown must fit both without growing the window.
    for(const QSize small : {QSize(1024,576),QSize(911,512)}) {
        const QSize wide=shell.size();
        auto history=shell.findChild<QDockWidget *>("history");
        auto console=shell.findChild<QDockWidget *>("console");
        const bool hidden=history && !history->isVisible(), consoleHidden=console && !console->isVisible();
        if(hidden) history->show();
        // As a person does: Window > Console.
        if(consoleHidden) console->toggleViewAction()->trigger();
        for(int i=0;i<50 && console && console->isVisible();++i) QTest::qWait(10);
        QTest::qWait(50);   // let the main-window layout settle its new minimum
        // QA-022: the Console dock is empty while the Editor borrows its
        // widget, so showing it brings the Editor's Console tab forward instead.
        auto bottomTabs=shell.findChild<QTabWidget *>("ideBottom");
        const bool consoleTab=console && !console->isVisible() && bottomTabs && bottomTabs->currentWidget()
                              && bottomTabs->currentWidget()->objectName()=="ideConsole" && bottomTabs->currentWidget()->isAncestorOf(shell.transcript);
        note(QString("console dock: was hidden %1, visible %2, widget %3, editor mode %4, bottom tab %5")
             .arg(consoleHidden).arg(console && console->isVisible()).arg(console && console->widget()?"set":"none").arg(shell.editorMode)
             .arg(bottomTabs && bottomTabs->currentWidget()?bottomTabs->currentWidget()->objectName():QString("-")));
        if(small.height()==576) check(consoleTab,"in the Editor, showing the Console dock brings the Editor Console tab forward instead of an empty dock");
        // Shrink through the compact ribbon size as a window drag does.
        // Qt clamps a single resize against the previous toolbar minimum.
        if(small.height()<576) {
            shell.resize(small.width(),576);
            QTest::qWait(50);
        }
        shell.resize(small);
        for(int i=0;i<20 && shell.size()!=small;++i) QTest::qWait(10);
        QCoreApplication::processEvents();
        note(QString("Editor with History at %5x%6 request: window %1x%2, minimum hint %3, central %4")
             .arg(shell.width()).arg(shell.height()).arg(shell.minimumSizeHint().height())
             .arg(shell.centralWidget()->minimumSizeHint().height()).arg(small.width()).arg(small.height()));
        {   QStringList parts;
            parts << QString("menu bar %1").arg(shell.menuBar()->minimumSizeHint().height());
            for(auto bar : shell.findChildren<QToolBar *>()) if(bar->isVisible())
                parts << QString("toolbar %1 %2 (hint %3)").arg(bar->objectName()).arg(bar->height()).arg(bar->minimumSizeHint().height());
            for(auto dock : shell.findChildren<QDockWidget *>()) if(dock->isVisible())
                parts << QString("dock %1 %2 (min %3)").arg(dock->objectName()).arg(dock->height()).arg(dock->minimumSizeHint().height());
            parts << QString("status bar %1").arg(shell.statusBar()->minimumSizeHint().height());
            note("heights: "+parts.join(", ")); }
        check(history && history->isVisible() && consoleTab && shell.width()<=small.width() && shell.height()<=small.height()
              && shell.minimumSizeHint().height()<=small.height(),
              small.height()==576 ? QString("the Editor workspace with the History and Console docks fits a 576 px high window")
                                  : QString("the Editor workspace with the History and Console docks fits a 911x512 window"));
        if(hidden) history->hide();
        shell.resize(wide);
        for(int i=0;i<20 && shell.size()!=wide;++i) QTest::qWait(10);
        QCoreApplication::processEvents();
    }

    // Close the startup source to exercise the empty Editor.
    const int startupDoc=ws->indexOfPath(shell.loadedModelPath);
    check(startupDoc>=0 && startupDoc==ws->currentIndex() && ws->closeDocument(startupDoc),
          "the Editor opens the startup source and can close it");
    // QA-018: with no document the buttons that act on one are disabled and
    // say why; opening a document enables them.
    const QStringList documentButtons{"save","save_all","undo","redo","format","renumber","comment","find","replace",
        "snippet","constraint","quantity","elements","validate","split"};
    auto documentButtonState=[&](bool wantEnabled) {
        QStringList wrong;
        for(const auto &id:documentButtons) {
            auto b=ws->ribbon()->findChild<QToolButton *>("ribbon_editor_"+id);
            if(!b || b->isEnabled()!=wantEnabled || (!wantEnabled && b->toolTip()!="no document")) wrong<<id;
        }
        return wrong;
    };
    if(ws->currentIndex()<0) {
        const QStringList wrong=documentButtonState(false);
        check(wrong.isEmpty(),"with no document the document buttons are disabled with \"no document\" "+wrong.join(","));
        // QA-027: an empty minimap strip is not drawn beside the empty-state text.
        check(ws->minimapWidget() && !ws->minimapWidget()->isVisibleTo(ws),"with no document the empty minimap is hidden");
    } else check(false,"the Editor starts with no document open");

    QElapsedTimer opened; opened.start();
    QString why;
    check(ws->openFile(copy,&why),"opens a copy of fe/mound.fe "+why);
    {
        const QStringList wrong=documentButtonState(true);
        check(wrong.isEmpty(),"after Open the document buttons are enabled "+wrong.join(","));
    }
    note(QString("open to editor %1 ms").arg(opened.elapsed()));
    FeEditor *ed=ws->currentEditor();
    if(!ed) { log<<"ROUTE FAIL\n"; return 1; }
    auto tabs=ws->findChild<QTabBar *>("ideTabs");
    check(tabs && tabs->tabText(0)=="mound.fe","the tab is titled mound.fe");
    auto label=[&](const char *name) { auto l=shell.statusBar()->findChild<QLabel *>(name); return l?l->text():QString(); };
    check(label("ideStatusEncoding")=="UTF-8" && (label("ideStatusNewline")=="LF" || label("ideStatusNewline")=="CRLF"),
          "status shows the encoding and newline ("+label("ideStatusEncoding")+", "+label("ideStatusNewline")+")");
    ed->SendScintilla(SB::SCI_COLOURISE,0UL,-1L); QTest::qWait(50);

    // Section words (1-based lines 18, 32, 50, 58, 61).
    bool sections=true;
    for(int line:{18,32,50,58,61}) {
        const long pos=ed->SendScintilla(SB::SCI_POSITIONFROMLINE,long(line-1));
        sections=sections && ed->SendScintilla(SB::SCI_GETSTYLEAT,(unsigned long)pos)==int(Style::SectionWord);
    }
    check(sections,"section words of lines 18, 32, 50, 58 and 61 are styled as sections");
    auto styleOfWord=[&](int line,const QString &word) {
        const int column=int(ed->lineText(line).indexOf(word));
        return column<0?-1:int(ed->SendScintilla(SB::SCI_GETSTYLEAT,(unsigned long)ed->positionFromLineIndex(line,column)));
    };
    check(styleOfWord(18,"constraint")==int(Style::Attribute) && styleOfWord(32,"constraint")==int(Style::Attribute) &&
          styleOfWord(26,"fixed")==int(Style::Attribute),
          QString("vertex and edge attributes are styled as attributes (%1 %2 %3)")
          .arg(styleOfWord(18,"constraint")).arg(styleOfWord(32,"constraint")).arg(styleOfWord(26,"fixed")));
    check(styleOfWord(51,"-6")==int(Style::NegativeReference),"face references are styled with their sign");
    const long face2=ed->SendScintilla(SB::SCI_POSITIONFROMLINE,51L);
    check(ed->SendScintilla(SB::SCI_GETSTYLEAT,(unsigned long)face2)==int(Style::ElementLabel),
          "face 2's label on line 52 is styled as an element label");

    // Fold the vertices section.
    ed->setCursorPosition(17,0); ed->foldAtCaret(true); QTest::qWait(50);
    check(!ed->SendScintilla(SB::SCI_GETLINEVISIBLE,18L) && !ed->SendScintilla(SB::SCI_GETLINEVISIBLE,29L) &&
          ed->SendScintilla(SB::SCI_GETLINEVISIBLE,31L),"folding vertices hides lines 19-30 and keeps edges visible");
    ed->foldAtCaret(false); QTest::qWait(30);
    check(ed->SendScintilla(SB::SCI_GETLINEVISIBLE,18L),"unfolding shows the vertices again");

    // Four carets on vertices 5-8 (lines 23-26).
    const QString before=ed->text();
    ed->setFocus(); QTest::qWait(30);
    ed->setCursorPosition(22,0);
    for(int i=0;i<3;++i) QTest::keyClick(ed,Qt::Key_Down,Qt::ControlModifier|Qt::AltModifier);
    check(ed->selectionCount()==4,QString("Ctrl+Alt+Down adds carets (%1)").arg(ed->selectionCount()));
    QTest::keyClick(ed,Qt::Key_X);
    const QString typed=ed->text();
    check(typed.size()==before.size()+4 && ed->lineText(22).startsWith('x') && ed->lineText(25).startsWith('x'),
          "typing with 4 carets inserts 4 characters");
    QTest::keyClick(ed,Qt::Key_Escape);
    ed->undo();
    check(ed->text()==before,"one Undo removes all four");

    // Alt+drag column selection.
    auto pointOf=[&](int line,int column) {
        const long pos=ed->positionFromLineIndex(line,column);
        return QPoint(int(ed->SendScintilla(SB::SCI_POINTXFROMPOSITION,0UL,pos))+1,
                      int(ed->SendScintilla(SB::SCI_POINTYFROMPOSITION,0UL,pos))+4);
    };
    ed->setFirstVisibleLine(10);
    QTest::mousePress(ed->viewport(),Qt::LeftButton,Qt::AltModifier,pointOf(19,4));
    VerifyInput::mouseMove(ed->viewport(),pointOf(22,8)); QTest::qWait(30);
    QTest::mouseRelease(ed->viewport(),Qt::LeftButton,Qt::AltModifier,pointOf(22,8));
    check(ed->SendScintilla(SB::SCI_SELECTIONISRECTANGLE)!=0,"Alt+drag makes a column selection");
    ed->setCursorPosition(0,0);

    // Bracket match on line 9: `#define WALLT  (-cos(angle*pi/180))`.
    const QString line9=ed->lineText(8);
    const int open=int(line9.indexOf('(')), close=int(line9.lastIndexOf(')'));
    const long openPos=ed->positionFromLineIndex(8,open);
    check(ed->SendScintilla(SB::SCI_BRACEMATCH,(unsigned long)openPos,0L)==ed->positionFromLineIndex(8,close),
          "the ( on line 9 matches the last ) of the line");

    // Ctrl+/ toggles a line comment on line 7.
    const QString line7=ed->lineText(6);
    ed->setCursorPosition(6,3); QTest::keyClick(ed,Qt::Key_Slash,Qt::ControlModifier);
    check(ed->lineText(6)=="// "+line7,"Ctrl+/ comments line 7");
    QTest::keyClick(ed,Qt::Key_Slash,Qt::ControlModifier);
    check(ed->lineText(6)==line7,"Ctrl+/ again restores it");

    // Auto-close and auto-indent in the read section.
    const int last=ed->lines()-1;
    ed->setCursorPosition(last,int(ed->lineText(last).size()));
    QTest::keyClicks(ed,"zz := ");
    QTest::keyClick(ed,Qt::Key_BraceLeft,Qt::NoModifier,'{');
    check(ed->lineText(last).endsWith("zz := {}"),"{ auto-closes to {} ("+ed->lineText(last)+")");
    QTest::keyClick(ed,Qt::Key_Return);
    check(ed->lineText(last+1)=="    " && ed->lineText(last+2)=="}","Return inside {} indents 4 and moves } down");
    while(ed->isUndoAvailable() && ed->text()!=before) ed->undo();
    check(ed->text()==before,"Undo returns to the opened text");

    // Save: unchanged text saves the identical bytes; one edit changes one line.
    check(ws->save(0,&why) && readAll(copy)==original,"saving the unchanged text writes identical bytes");
    QString edited=ed->lineText(4); edited.replace("= 90","= 45"); ed->replaceLine(4,edited);
    check(ws->save(0,&why),"save after one edit");
    const QList<QByteArray> a=original.split('\n'), b=readAll(copy).split('\n');
    int different=0; for(int i=0;i<qMin(a.size(),b.size());++i) if(a[i]!=b[i]) ++different;
    check(a.size()==b.size() && different==1 && b[4].contains("= 45"),
          QString("only the edited line's bytes differ (%1 lines)").arg(different));
    check(tabs->tabText(0)=="mound.fe","the saved tab has no unsaved mark");
    ed->replaceLine(4,ed->lineText(4).replace("= 45","= 90"));
    ws->save(0,&why);

    // Task 12: the index of the current revision drives semantic styles,
    // the outline, the breadcrumbs and the fold summaries.
    QElapsedTimer indexed; indexed.start();
    while(!ws->indexAt(0) && indexed.elapsed()<5000) QTest::qWait(20);
    check(ws->indexAt(0)!=nullptr,QString("the index arrives for the current revision (%1 ms)").arg(indexed.elapsed()));
    check(styleOfWord(8,"angle")==int(Style::Parameter) && styleOfWord(13,"WALLT")==int(Style::MacroUse) &&
          styleOfWord(64,"re;")==int(Style::Procedure),
          QString("semantic styles: angle, WALLT and re (%1 %2 %3)").arg(styleOfWord(8,"angle"))
              .arg(styleOfWord(13,"WALLT")).arg(styleOfWord(64,"re;")));
    auto outlineView=ws->findChild<QTreeView *>("ideOutline");
    QStringList top;
    if(outlineView) for(int i=0;i<outlineView->model()->rowCount();++i) top<<outlineView->model()->index(i,0).data().toString();
    check(top==QStringList({"Declarations","vertices","edges","faces","bodies","read"}),"outline top level: "+top.join(", "));
    ed->setCursorPosition(51,14); QTest::qWait(50);
    auto crumbBar=dynamic_cast<BreadcrumbBar *>(ws->findChild<QWidget *>("ideBreadcrumbs"));
    const QString minus=QString(QChar(0x2212));
    check(crumbBar && crumbBar->texts()==QStringList({"mound.fe","faces","face 2","edge "+minus+"10"}),
          "breadcrumbs mound.fe > faces > face 2 > edge -10: "+(crumbBar?crumbBar->texts().join(" > "):QString()));
    check(outlineView && outlineView->currentIndex().data().toString()=="face 2","the caret selects face 2 in the outline");
    if(outlineView) {
        const auto vertices=outlineView->model()->index(1,0);
        emit outlineView->clicked(vertices); QTest::qWait(30);
        int l=0,c=0; ed->getCursorPosition(&l,&c);
        check(l==17,QString("clicking vertices in the outline moves the caret to line 18 (%1)").arg(l+1));
    }
    {   // A stale result is dropped: type, and the index waits for the new revision.
        const quint64 before=ws->stateAt(0)->revision;
        ed->setCursorPosition(6,0); QTest::keyClicks(ed,"x");
        check(!ws->indexAt(0) && ws->stateAt(0)->revision>before,"an edit makes the shown index stale");
        ed->undo();
        indexed.restart(); while(!ws->indexAt(0) && indexed.elapsed()<5000) QTest::qWait(20);
        check(ws->indexAt(0) && ws->indexAt(0)->revision==ws->stateAt(0)->revision,"the next index matches the new revision");
    }
    ed->setFirstVisibleLine(0); ed->setCursorPosition(17,0); ed->foldAtCaret(true); QTest::qWait(100);
    bool foldHint=false;
    for(const auto &h:ed->hints()) if(h.line==17 && h.kind==InlayHint::Kind::Fold && h.text.contains("12 vertices")) foldHint=true;
    check(foldHint,"the vertices fold summary is ready");
    check(ed->grab().save(out.filePath("editor-fold-dark.png")),"capture editor-fold-dark.png");
    ed->foldAtCaret(false); QTest::qWait(30);

    {   // Task 32: the minimap (plan 5.1, mockup `.mini`).
        Minimap *map=ws->minimapWidget();
        check(map && map->isVisible() && map->width()==62 && map->editor()==ed,"the 62 px minimap follows the current editor");
        if(map) {
            QTest::qWait(250);
            const auto &bars=map->bars();
            check(bars.size()==ed->lines(),QString("one minimap bar per line (%1 of %2)").arg(bars.size()).arg(ed->lines()));
            check(bars.size()>51 && bars[17].style==Style::SectionWord && bars[19].style==Style::Number &&
                  bars[51].style==Style::NegativeReference && bars[0].style==Style::Comment,
                  "bars take the line's class: section, vertex coordinates, signed face references, comment");
            ed->setFirstVisibleLine(0); QTest::qWait(30);
            const QRect window=map->viewWindow();
            check(window.top()==4 && window.height()>20,QString("the view window starts at the top (y %1, h %2)").arg(window.top()).arg(window.height()));
            QTest::mouseClick(map,Qt::LeftButton,{},QPoint(30,map->height()-6)); QTest::qWait(30);
            check(ed->firstVisibleLine()>0 && map->viewWindow().top()>window.top(),
                  QString("a click near the end scrolls the editor (first line %1)").arg(ed->firstVisibleLine()+1));
            auto *button=ws->ribbon()->findChild<QToolButton *>("ribbon_editor_minimap");
            if(button) { button->click(); QTest::qWait(30); }
            check(button && !map->isVisible() && !button->isChecked(),"View › Minimap hides the minimap");
            if(button) { button->click(); QTest::qWait(30); }
            check(map->isVisible() && button && button->isChecked(),"View › Minimap shows it again");
            ed->setFirstVisibleLine(0);
        }
    }
    {   // Task 32: View › Split, a second view of the same document.
        auto *button=ws->ribbon()->findChild<QToolButton *>("ribbon_editor_split");
        if(button) { button->click(); QTest::qWait(60); }
        FeEditor *split=ws->splitEditor();
        check(button && button->isChecked() && split && split->isVisible() && ws->splitShown(),"View › Split shows a second editor");
        if(split) {
            check(split->SendScintilla(SB::SCI_GETDOCPOINTER)==ed->SendScintilla(SB::SCI_GETDOCPOINTER),
                  "both views share one Scintilla document");
            check(split->mapToGlobal(QPoint()).x()>ed->mapToGlobal(QPoint()).x()+ed->width() && split->width()>200 && ed->width()>200,QString("the views are side by side (%1 px and %2 px)").arg(ed->width()).arg(split->width()));
            const QString before=ed->text();
            split->setCursorPosition(6,0); split->setFocus(); QTest::keyClicks(split,"q");
            check(ed->lineText(6).startsWith('q') && ws->stateAt(0)->revision>0,"typing in the split view edits the document");
            ed->undo();
            check(ed->text()==before && split->text()==before,"Undo in the first view undoes it in both");
            button->click(); QTest::qWait(30);
            check(!split->isVisible() && !ws->splitShown(),"View › Split again closes the second view");
        }
    }
    {   // Task 32 (IDE-9): a 50,000-line vertices file opens in large-file mode.
        QStringList lines{QStringLiteral("// Task 32 large-file check"),QStringLiteral("vertices")};
        for(int i=1;i<=50000;++i) lines<<QString("%1  %2 %3 0").arg(i).arg(i*0.001,0,'f',3).arg(i*0.002,0,'f',3);
        lines<<QStringLiteral("edges")<<QStringLiteral("1  1 2")<<QString();
        const QString big=QDir(temp.path()).filePath("large.fe");
        { QFile f(big); f.open(QIODevice::WriteOnly); f.write(lines.join('\n').toUtf8()); }
        // Latency audit section 3: probe counts for the large-file Open and a keypress near EOF.
        const auto probeCounts=[&](const QString &window,qint64 ms) {
            QStringList names=RefreshProbe::counts().keys(); names.sort();
            QStringList rows;
            for(const auto &name:names) {
                const auto c=RefreshProbe::counts().value(name);
                rows<<QString("%1 %2 in %3 ms").arg(name).arg(c.calls).arg(c.ns/1e6,0,'f',1);
            }
            note(QString("large-file %1 (%2 ms): %3").arg(window).arg(ms).arg(rows.join("; ")));
        };
        RefreshProbe::reset();
        QElapsedTimer opening; opening.start();
        check(ws->openFile(big,&why),"opens the 50,000-line file "+why);
        const auto openReturn=opening.elapsed();
        const int bi=ws->currentIndex(); FeEditor *be=ws->currentEditor();
        check(ws->largeFileMode(bi),QString("it is in large-file mode (opened in %1 ms)").arg(opening.elapsed()));
        probeCounts(QString("openFile return %1 ms").arg(openReturn),opening.elapsed());
        QTest::qWait(600);
        check(label("ideStatusLanguage").contains("large file"),"the status bar says large file: "+label("ideStatusLanguage"));
        check(!ws->indexAt(bi),"the index does not run on open");
        check(be && be->SendScintilla(SB::SCI_GETLINEVISIBLE,1L) && !be->SendScintilla(SB::SCI_GETLINEVISIBLE,2L) &&
              !be->SendScintilla(SB::SCI_GETLINEVISIBLE,50001L),"the element sections start folded");
        check(be && be->hints().isEmpty(),"no inlay hints in large-file mode");
        {
            be->setCursorPosition(50000,0); be->ensureLineVisible(50000); QTest::qWait(200);
            RefreshProbe::reset();
            QElapsedTimer key; key.start();
            QTest::keyClicks(be,"x");
            const auto keyReturn=key.elapsed();
            be->viewport()->repaint();
            probeCounts(QString("keypress near EOF, key return %1 ms, repainted").arg(keyReturn),key.elapsed());
            RefreshProbe::reset();
            QElapsedTimer later; later.start(); QTest::qWait(600);
            probeCounts("600 ms after the EOF keypress",later.elapsed());
            be->undo(); be->setCursorPosition(0,0); QTest::qWait(100);
        }
        be->setCursorPosition(0,0); QTest::keyClicks(be,"x"); QTest::qWait(600);
        check(!ws->indexAt(bi),"an edit does not start the index");
        be->undo();
        ws->refreshOutline(bi);
        QElapsedTimer indexed; indexed.start(); while(!ws->indexAt(bi) && indexed.elapsed()<10000) QTest::qWait(20);
        check(ws->indexAt(bi) && be->hints().isEmpty(),QString("Outline refresh builds the index on request (%1 ms), still without hints").arg(indexed.elapsed()));
        ws->closeDocument(bi); QTest::qWait(30);
        check(ws->currentEditor()==ed,"closing it returns to mound.fe");
    }

    // F3 (FIX-085): a legacy file refuses a character its encoding cannot
    // store. The refusal keeps the file, the dirty mark and Undo; Validate
    // names the character instead of checking substitute bytes. A deliberate
    // conversion saves UTF-8 that reopens to the shown text, and a leading
    // insertion keeps every untouched line's newline.
    {
        const QString legacyPath=QDir(temp.path()).filePath("legacy.fe");
        const QByteArray legacy="// caf\xE9\r\nPARAMETER angle = 90\n// x\r\n";
        { QFile f(legacyPath); f.open(QIODevice::WriteOnly); f.write(legacy); }
        const auto previousAsk=ws->askYesNo;
        QStringList asked; bool answer=false;
        ws->askYesNo=[&](const QString &q) { asked<<q; return answer; };
        QString lwhy;
        check(ws->openFile(legacyPath,&lwhy),"F3: opens a Latin-1 file with mixed newlines "+lwhy);
        const int li=ws->currentIndex(); FeEditor *le=ws->currentEditor();
        const QString legacyEncoding=label("ideStatusEncoding");
        check(le && (legacyEncoding=="System" || legacyEncoding=="Latin-1") && label("ideStatusNewline")=="Mixed",
              "F3: the status bar shows the legacy encoding and Mixed newlines ("+legacyEncoding+")");
        const QString shown=le?le->text():QString();
        if(le) le->insertAt(QString::fromUtf8("\xC4\x80"),1,0);
        QTest::qWait(30);
        const QString wide=le?le->text():QString();
        const bool refused=!ws->save(li,&lwhy);
        check(refused && lwhy.contains("U+0100") && lwhy.contains("line 2") && asked.size()==1,
              "F3: declining conversion refuses the save and names the character: "+lwhy);
        check(readAll(legacyPath)==legacy,"F3: the refused save leaves the file's bytes untouched");
        check(le && le->isModified() && le->text()==wide && tabs->tabText(li).endsWith(QString::fromUtf8(" ●")),
              "F3: the refused edit stays in the buffer and the tab stays dirty");
        check(!ws->inSync(li),"F3: the refused text is not in sync");
        ws->validateNow(li); QTest::qWait(50);
        const PreviewOutcome po=ws->previewOutcome(li);
        bool named=false; for(const auto &p:ws->problemsAt(li)) named|=p.message.contains("U+0100");
        check(po.ran && !po.accepted && po.failure.contains("U+0100") && named,
              "F3: Validate does not check substitute bytes and Problems names the character: "+po.failure);
        if(le) le->undo();
        check(le && le->text()==shown,"F3: Undo after the refusal restores the shown text");
        if(le) le->redo();
        answer=true;
        lwhy.clear(); const bool convertedSave=ws->save(li,&lwhy);
        check(convertedSave && asked.size()==2,"F3: accepting the conversion saves "+lwhy);
        const QByteArray converted=readAll(legacyPath);
        const DocumentState reopened=DocumentState::fromBytes(converted);
        check(reopened.encodingName()=="UTF-8" && le && reopened.text()==le->text() && label("ideStatusEncoding")=="UTF-8",
              "F3: the converted file is UTF-8 and reopens to the shown text");
        check(converted==QByteArray("// caf\xC3\xA9\r\n\xC4\x80PARAMETER angle = 90\n// x\r\n"),
              "F3: the conversion keeps each line's newline");
        if(le) le->insertAt("top\n",0,0);
        const bool topSaved=ws->save(li,&lwhy);
        check(topSaved && readAll(legacyPath)=="top\r\n"+converted,
              "F3: a leading insertion keeps every untouched line's newline");
        ws->askYesNo=previousAsk;
        ws->closeDocument(li); QTest::qWait(30);
        check(ws->currentEditor()==ed,"F3: closing the legacy file returns to mound.fe");
    }

    // F1 (FIX-081): Save compares the file's bytes with the version the Editor
    // read. A same-length rewrite with the old timestamp is still a conflict;
    // declining keeps the other version and the dirty buffer; replacing keeps
    // the other version beside the file.
    {
        const QString sharedPath=QDir(temp.path()).filePath("shared.fe");
        const QByteArray first="PARAMETER angle = 90\n";
        { QFile f(sharedPath); f.open(QIODevice::WriteOnly); f.write(first); }
        const auto previousAsk=ws->askYesNo;
        QStringList asked; bool answer=false;
        ws->askYesNo=[&](const QString &q) { asked<<q; return answer; };
        QString swhy;
        check(ws->openFile(sharedPath,&swhy),"F1: opens a shared file "+swhy);
        const int si=ws->currentIndex(); FeEditor *se=ws->currentEditor();
        const QDateTime stamp=QFileInfo(sharedPath).lastModified();
        const QByteArray other="PARAMETER angle = 45\n";
        { QFile f(sharedPath); f.open(QIODevice::WriteOnly); f.write(other); f.setFileTime(stamp,QFileDevice::FileModificationTime); }
        if(se) se->insertAt("// mine\n",0,0);
        const bool declined=!ws->save(si,&swhy);
        check(declined && swhy.contains("changed on disk") && asked.size()==1 && readAll(sharedPath)==other &&
              se && se->isModified(),"F1: a same-length, same-time rewrite refuses Save and keeps both versions: "+swhy);
        answer=true; swhy.clear();
        const bool replaced=ws->save(si,&swhy);
        const QStringList kept=QDir(temp.path()).entryList({"shared.fe.external-*"},QDir::Files);
        check(replaced && readAll(sharedPath)=="// mine\nPARAMETER angle = 90\n" && kept.size()==1 &&
              readAll(QDir(temp.path()).filePath(kept.value(0)))==other && se && !se->isModified(),
              "F1: an explicit replace writes the Editor text and keeps the other version ("+kept.join(",")+")");
        // Again at once: the second version must not take the first copy's name.
        const QByteArray third="PARAMETER angle = 30\n";
        { QFile f(sharedPath); f.open(QIODevice::WriteOnly); f.write(third); }
        const bool twice=ws->save(si,&swhy);
        QList<QByteArray> versions;
        for(const auto &k:QDir(temp.path()).entryList({"shared.fe.external-*"},QDir::Files)) versions<<readAll(QDir(temp.path()).filePath(k));
        check(twice && versions.size()==2 && versions.contains(other) && versions.contains(third),
              QString("F1: a second replace at once keeps both other versions (%1 copies)").arg(versions.size()));
        // A declined reload, then Save: the conflict is still there.
        asked.clear(); answer=false; swhy.clear();
        const QByteArray fourth="PARAMETER angle = 15\n";
        { QFile f(sharedPath); f.open(QIODevice::WriteOnly); f.write(fourth);
          f.setFileTime(stamp.addSecs(60),QFileDevice::FileModificationTime); }
        ws->checkDisk();
        const bool offered=asked.size()==1 && asked[0].contains("Reload");
        ws->checkDisk();
        const bool quiet=asked.size()==1;
        if(se) se->insertAt("// more\n",0,0);
        const bool later=!ws->save(si,&swhy);
        check(offered && quiet && later && asked.size()==2 && swhy.contains("changed on disk") && readAll(sharedPath)==fourth && se && se->isModified(),
              "F1: Save after a declined reload asks again and keeps both versions: "+swhy);
        answer=true; swhy.clear();
        check(ws->save(si,&swhy),"F1: the replace after a declined reload saves "+swhy);
        asked=QStringList{{},{}}; answer=false; swhy.clear();
        const bool clean=ws->save(si,&swhy);
        check(clean && asked.size()==2,"F1: a save over the Editor's own last write asks nothing");
        QFile::remove(sharedPath); swhy.clear();
        const bool deleted=!ws->save(si,&swhy);
        check(deleted && swhy.contains("deleted") && !QFileInfo::exists(sharedPath),"F1: a deleted file is not silently recreated: "+swhy);
        swhy.clear();
        const bool forked=!ws->saveAs(si,copy,&swhy);
        check(forked && swhy.contains("another Editor tab"),"F1: Save As onto a file open in another tab is refused: "+swhy);
        ws->askYesNo=previousAsk;
        if(se) se->setModified(false);
        ws->closeDocument(si); QTest::qWait(30);
    }

    // FIX-234 to FIX-238: the find bar edits only what it shows as matched.
    {
        QString fwhy;
        auto make=[&](const QString &name,const QByteArray &bytes) {
            const QString path=QDir(temp.path()).filePath(name);
            QFile f(path); f.open(QIODevice::WriteOnly); f.write(bytes); f.close(); return path; };
        const QString pathA=make("find-a.fe","// a\n"), pathB=make("find-b.fe","// b\n");
        const bool opened=ws->openFile(pathA,&fwhy) && ws->openFile(pathB,&fwhy);
        check(opened,"Find: opens two files "+fwhy);
        FindBar *find=ws->findBar();
        auto *inSelection=find->findChild<QToolButton *>("ideFindSelection"), *one=find->findChild<QToolButton *>("ideReplaceOne"),
             *every=find->findChild<QToolButton *>("ideReplaceAll");
        auto show=[&](const QString &path) { ws->setCurrent(ws->indexOfPath(path)); QTest::qWait(20); return ws->currentEditor(); };
        auto key=[&](FeEditor *e,int k,Qt::KeyboardModifiers m=Qt::NoModifier) { e->setFocus(); QTest::keyClick(e,Qt::Key(k),m); };
        // Starts each case: the bar closed, tab A shown with this text and no selection.
        auto start=[&](const QString &text) {
            if(!find->isHidden()) find->dismiss();
            find->findEdit()->clear(); find->replaceEdit()->clear();
            FeEditor *e=show(pathA); e->setText(text); e->setCursorPosition(0,0); return e; };
        auto escaped=[](QString t) { return t.replace(u'\n',QStringLiteral("\\n")); };
        if(opened && inSelection && one && every) {
            // FIX-234
            FeEditor *fa=start("x angle\ny angle\n");
            fa->setSelection(1,2,1,7); key(fa,Qt::Key_H,Qt::ControlModifier);
            find->replaceEdit()->setText("theta"); inSelection->setChecked(true); every->click();
            check(fa->text()=="x angle\ny theta\n","FIX-234: one selected word limits Replace all to that word: "+escaped(fa->text()));
            fa=start("x angle\ny angle\n");
            find->findEdit()->setText("angle"); fa->setCursorPosition(0,0); key(fa,Qt::Key_H,Qt::ControlModifier);
            find->replaceEdit()->setText("theta"); inSelection->setChecked(true); every->click();
            check(fa->text()=="x angle\ny angle\n","FIX-234: in selection without a selection replaces nothing: "+escaped(fa->text()));
            fa=start("x angle\ny angle\nz angle\n");
            find->findEdit()->setText("angle"); fa->setSelection(0,0,1,7); key(fa,Qt::Key_H,Qt::ControlModifier);
            const bool limited=inSelection->isChecked() && find->matches().size()==2;
            QTest::keyClick(find->findEdit(),Qt::Key_Escape); fa->setCursorPosition(0,0); key(fa,Qt::Key_H,Qt::ControlModifier);
            check(limited && !inSelection->isChecked() && find->matches().size()==3,
                  QString("FIX-234: reopening without a selection searches the whole file, button off (%1)").arg(find->matches().size()));

            // FIX-235: tabs.
            const QString lines="x angle\ny angle\nz angle\n";
            fa=start(lines); fa->setSelection(1,0,2,0); key(fa,Qt::Key_H,Qt::ControlModifier);
            find->findEdit()->setText("angle"); find->replaceEdit()->setText("theta");
            FeEditor *fb=show(pathB); fb->setText("0123456789 angle\n"); fb->setText(lines);
            every->click();
            check(fb->text()==lines,"FIX-235: a range selected in one tab edits nothing in another: "+escaped(fb->text()));
            fa=show(pathA); every->click();
            check(fa->text()=="x angle\ny theta\nz angle\n","FIX-235: back in its own tab the range still limits Replace all: "+escaped(fa->text()));
            // Edits that shorten, lengthen or move the range.
            fa=start("angle angle\nangle\n"); fa->setSelection(0,0,1,0); key(fa,Qt::Key_H,Qt::ControlModifier);
            find->findEdit()->setText("angle"); find->replaceEdit()->setText("a");
            for(int i=0;i<4;++i) one->click();
            check(fa->text()=="a a\nangle\n","FIX-235: shorter replacements do not pull later text into the range: "+escaped(fa->text()));
            fa=start("angle angle\nangle\n"); fa->setSelection(0,0,1,0); key(fa,Qt::Key_H,Qt::ControlModifier);
            find->findEdit()->setText("angle"); find->replaceEdit()->setText("a_much_longer_name");
            one->click(); one->click();
            check(fa->text()=="a_much_longer_name a_much_longer_name\nangle\n","FIX-235: a longer replacement keeps the second match in the range: "+escaped(fa->text()));
            fa=start(QString::fromUtf8("x angle\n\xC3\xA9 angle\nz angle\n")); fa->setSelection(1,0,2,0); key(fa,Qt::Key_H,Qt::ControlModifier);
            find->findEdit()->setText("angle"); find->replaceEdit()->setText("theta");
            fa->insertAt(QString::fromUtf8("// \xC3\xA9 angle\n"),0,0); every->click();
            check(fa->text()==QString::fromUtf8("// \xC3\xA9 angle\nx angle\n\xC3\xA9 theta\nz angle\n"),"FIX-235: the range moves with text inserted above it: "+escaped(fa->text()));

            // FIX-236
            fb=show(pathB); fb->setText("0123456789012345\n"); fa=start("x angle\ny angle\n");
            key(fa,Qt::Key_F,Qt::ControlModifier); find->findEdit()->setText("angle");
            QTest::keyClick(find->findEdit(),Qt::Key_Escape);
            fb=show(pathB); fb->setCursorPosition(0,0);
            QString said; const auto status=ws->statusMessage;
            ws->statusMessage=[&](const QString &m) { said=m; if(status) status(m); };
            key(fb,Qt::Key_F3); ws->statusMessage=status;
            check(!fb->hasSelectedText() && find->matches().isEmpty(),"FIX-236: F3 in a tab without the word selects nothing: "+escaped(fb->selectedText()));
            check(said=="No match for angle","FIX-236: F3 with Find closed says there is no match: "+said);
            fa=start("x angle\ny angle\n"); key(fa,Qt::Key_F,Qt::ControlModifier); find->findEdit()->setText("angle");
            QTest::keyClick(find->findEdit(),Qt::Key_Escape);
            fa->insertAt("// new\n",0,0); fa->setCursorPosition(0,0); key(fa,Qt::Key_F3);
            int l1=0,c1=0,l2=0,c2=0; fa->getSelection(&l1,&c1,&l2,&c2);
            check(fa->selectedText()=="angle" && l1==1 && c1==2,QString("FIX-236: F3 after an edit with Find closed selects the word (line %1: %2)").arg(l1+1).arg(escaped(fa->selectedText())));

            // FIX-237: typing refreshes the results, also on a second visit.
            fa=start("x angle\n"); fb=show(pathB); fb->setText("none\n"); fa=show(pathA);
            key(fa,Qt::Key_F,Qt::ControlModifier); find->findEdit()->setText("angle");
            fa->insertAt("angle\n",0,0); QTest::qWait(250); const int firstVisit=int(find->matches().size());
            show(pathB); fa=show(pathA); fa->insertAt("angle\n",0,0); QTest::qWait(250); const int secondVisit=int(find->matches().size());
            check(firstVisit==2 && secondVisit==3,QString("FIX-237: typing refreshes Find on the first and second visit (%1, %2)").arg(firstVisit).arg(secondVisit));

            // FIX-238
            fa=start("x angle\ny angle\n"); key(fa,Qt::Key_H,Qt::ControlModifier);
            find->findEdit()->setText("angle"); find->replaceEdit()->setText("theta"); one->click();
            const QString replacedOnce=fa->text(); fa->undo();
            check(replacedOnce=="x theta\ny angle\n" && fa->text()=="x angle\ny angle\n",
                  "FIX-238: Replace acts on the selected first match, one Undo reverts it: "+escaped(replacedOnce)+" then "+escaped(fa->text()));
            if(!find->isHidden()) find->dismiss();
            find->findEdit()->clear(); find->replaceEdit()->clear();
        } else check(false,"Find: the bar's buttons exist");
        for(const QString &path:{pathA,pathB}) if(const int i=ws->indexOfPath(path); i>=0) { show(path)->setModified(false); ws->closeDocument(i); }
        ws->setCurrent(ws->indexOfPath(copy)); QTest::qWait(30);
        check(ws->currentEditor()==ed,"Find: closing both files returns to mound.fe");
    }

    // Captures for checkpoint A.
    ed->setFirstVisibleLine(0); ed->setCursorPosition(51,14);
    for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}) {
        Theme::setOverride(scheme); Theme::apply(*qApp); ws->applyTheme(scheme);
        QTest::qWait(250);
        const QString name=scheme==Theme::Scheme::Dark?"dark":"light";
        check(shell.grab().save(out.filePath("editor-"+name+".png")),"capture editor-"+name+".png");
        check(ed->grab().save(out.filePath("editor-detail-"+name+".png")),"capture editor-detail-"+name+".png");
        // QA-029: unselected bottom tabs must not draw a near-black frame edge (Fusion Shadow role).
        if(auto bottomTabs=shell.findChild<QTabWidget *>("ideBottom")) {
            auto bar=bottomTabs->tabBar(); const QImage img=bar->grab().toImage();
            const qreal dpr=img.devicePixelRatio(); int worst=255; QString worstTab;
            const auto &tk=Theme::tokens(scheme); const int limit=qGray(tk.border.rgb())-40;
            for(int i=0;i<bar->count();++i) {
                if(i==bar->currentIndex()) continue;
                const QRect r=bar->tabRect(i);
                for(int x=qRound((r.right()-2)*dpr);x<=qRound((r.right()+1)*dpr) && x<img.width();++x) {
                    int dark=0,rows=0;
                    for(int y=qRound((r.top()+r.height()/4)*dpr);y<qRound((r.bottom()-r.height()/4)*dpr) && y<img.height();++y,++rows)
                        if(qGray(img.pixel(qMax(0,x),y))<limit) ++dark;
                    if(rows && dark*2>rows) { const int g=qGray(img.pixel(qMax(0,x),qRound(r.center().y()*dpr))); if(g<worst){worst=g;worstTab=bar->tabText(i);} }
                }
            }
            check(worstTab.isEmpty(),QString("%1: unselected bottom tabs have no edge far darker than the theme border (gray below %4; darkest %2 at %3)").arg(name).arg(worst).arg(worstTab).arg(limit));
        } else check(false,"Editor bottom tab widget found");
    }
    Theme::setOverride(std::nullopt); Theme::apply(*qApp); ws->applyTheme(Theme::current());
    if(mode) mode->setCurrentIndex(0);
    QTest::qWait(100);
    check(shell.modelDock->isVisible() || !shell.modelDock->property("beforeEditorVisible").toBool(),
          "leaving the Editor restores the Explore docks");
    log<<(passed?"ROUTE PASS\n":"ROUTE FAIL\n");
    return passed?0:1;
}
