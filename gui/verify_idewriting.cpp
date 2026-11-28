// Editor workspace Task 17 (D-238): writing help in the real window, through
// the production editor, popups and keys: cards A, B, C, I and L and the
// hover card of the main window. Checkpoint B captures are written beside
// checks.txt, each with the mockup region it covers.
#include "verify_workspacecommon.h"
#include "engine.h"
#include "shell.h"
#include "ide/completionpopup.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/feindex.h"
#include "ide/hovercard.h"
#include "ide/structurehelp.h"
#include "theme.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QTemporaryDir>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Ide;
namespace {
using SB=QsciScintillaBase;
QByteArray readAll(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray(); }

// The capture beside its mockup region (planning/ide/mockup-v1.png pixels).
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
// A logical (widget) rectangle of a grab, which is in device pixels.
QImage around(const QImage &grab,const QRect &logical)
{
    const qreal r=grab.devicePixelRatio();
    const QRect device(qRound(logical.x()*r),qRound(logical.y()*r),qRound(logical.width()*r),qRound(logical.height()*r));
    return grab.copy(device.intersected(QRect(QPoint(0,0),grab.size())));
}
}

int verifyIdeWriting(Shell &shell,Engine &active,const QString &directory)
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

    QTemporaryDir temp; const QString copy=QDir(temp.path()).filePath("mound.fe");
    const QByteArray original=readAll(QDir::current().filePath("fe/mound.fe"));
    { QFile f(copy); f.open(QIODevice::WriteOnly); f.write(original); }
    auto mode=WorkspaceEvidence::selector(shell);
    if(mode) mode->setCurrentIndex(1);
    QTest::qWait(200);
    auto *ws=shell.editorWorkspace;
    QString why;
    check(ws && ws->openFile(copy,&why),"opens a copy of fe/mound.fe "+why);
    FeEditor *ed=ws?ws->currentEditor():nullptr;
    if(!ed) { log<<"ROUTE FAIL\n"; return 1; }
    const int document=ws->currentIndex();
    auto *popup=ws->completionPopup(document);
    auto *structure=ws->structureHelp(document);
    auto *hover=ws->hoverCard(document);
    const QString originalText=ed->text();
    auto waitIndex=[&] {
        QElapsedTimer t; t.start();
        while(!ws->indexAt(document) && t.elapsed()<5000) QTest::qWait(20);
        return ws->indexAt(document)!=nullptr;
    };
    auto restore=[&] {
        if(popup->isVisible()) QTest::keyClick(ed,Qt::Key_Escape);
        ed->endSnippet();
        ed->setText(originalText); waitIndex(); QTest::qWait(50);
    };
    auto caretAtEnd=[&](int line) { ed->setCursorPosition(line,int(ed->lineText(line).size())); };
    // The main selection read from Scintilla: QScintilla's selectedText() is
    // refreshed only when the window repaints, which an off-desktop window skips.
    auto selected=[&] {
        const long a=ed->SendScintilla(SB::SCI_GETSELECTIONSTART), b=ed->SendScintilla(SB::SCI_GETSELECTIONEND);
        return QString::fromUtf8(ed->bytes(int(a),int(b)).left(int(b-a)));
    };
    check(waitIndex(),"the index is ready");
    ed->setFocus(); QTest::qWait(50);
    const bool dark=Theme::current()==Theme::Scheme::Dark;
    note(QString("theme %1").arg(dark?"dark":"light"));

    // Card A: edge 13 (line 45) after `9 10 co`.
    ed->replaceLine(44,"13   9 10 "); caretAtEnd(44);
    QElapsedTimer typed; typed.start();
    QTest::keyClicks(ed,"co");
    note(QString("completion after the second character: %1 ms").arg(typed.elapsed()));
    check(popup->isVisible() && !popup->items().isEmpty() && popup->items()[0].label=="constraint" &&
          popup->items()[0].detail=="edge attribute","card A: the popup opens with constraint first");
    QImage cardC, cardI; QRect rectB, rectC, rectI, rectL;
    const QImage cardA=ed->viewport()->grab().toImage(); const QRect rectA=popup->geometry().adjusted(-160,-60,20,20);
    check(cardA.save(out.filePath("card-A.png")),"capture card-A.png");
    QTest::keyClick(ed,Qt::Key_Return);
    check(ed->lineText(44)=="13   9 10 constraint" && !popup->isVisible(),"Enter inserts constraint: "+ed->lineText(44));
    QTest::keyClicks(ed," ");
    check(popup->isVisible() && popup->items().size()==1 && popup->items()[0].label=="1" &&
          popup->items()[0].detail=="the table top (x3 = 0)","after constraint and a space: 1 with its formula");
    QTest::keyClick(ed,Qt::Key_Tab);
    check(ed->lineText(44)=="13   9 10 constraint 1","Tab accepts 1: "+ed->lineText(44));
    {   // Accepting applies to every caret: two rows typed with two carets.
        ed->replaceLine(45,"14 10 11 ");
        ed->replaceLine(44,"13   9 10 ");
        ed->setCursorPosition(44,int(ed->lineText(44).size()));
        ed->SendScintilla(SB::SCI_ADDSELECTION,(unsigned long)ed->SendScintilla(SB::SCI_GETLINEENDPOSITION,45L),
                          ed->SendScintilla(SB::SCI_GETLINEENDPOSITION,45L));
        QTest::keyClicks(ed,"no");
        if(popup->isVisible()) QTest::keyClick(ed,Qt::Key_Return);
        check(ed->lineText(44)=="13   9 10 no_refine" && ed->lineText(45)=="14 10 11 no_refine",
              "accepting completes both carets: "+ed->lineText(44)+" / "+ed->lineText(45));
    }
    restore();

    // Card B: the method catalog after `method fac`.
    ed->replaceLine(6,"quantity wet energy method "); caretAtEnd(6);
    QTest::keyClicks(ed,"fac");
    const CompletionItem *area=nullptr,*sq=nullptr,*two=nullptr;
    for(const auto &i:popup->items()) {
        if(i.label=="facet_area") area=&i;
        if(i.label=="facet_2form_sq_integral") sq=&i;
        if(i.label=="facet_2form_integral") two=&i;
    }
    check(popup->isVisible() && area && area->detail.endsWith(u'H') && two && two->detail.endsWith(u'H') && sq &&
          !sq->detail.endsWith(u'H'),"card B: methods with marks; facet_2form_sq_integral has no H (src/quantity.c)");
    const QImage cardB=ed->viewport()->grab().toImage(); rectB=popup->geometry().adjusted(-160,-60,20,20);
    check(cardB.save(out.filePath("card-B.png")),"capture card-B.png");
    QTest::keyClick(ed,Qt::Key_Escape);
    check(!popup->isVisible(),"Esc closes the popup");
    restore();

    // Card C: the structure help changes as x1, x2 and x3 are typed.
    ed->replaceLine(9,"boundary 2 parameters 1"); caretAtEnd(9);
    QStringList lists;
    for(const QString &part:{QStringLiteral("x1: cos(p1)"),QStringLiteral("x2: sin(p1)"),QStringLiteral("x3: 0")}) {
        if(popup->isVisible()) QTest::keyClick(ed,Qt::Key_Escape);
        QTest::keyClick(ed,Qt::Key_Return);
        QTest::keyClicks(ed,part);
        if(popup->isVisible()) QTest::keyClick(ed,Qt::Key_Escape);
        QTest::qWait(30);
        lists<<(structure->isVisible()?structure->checklist():QStringLiteral("(hidden)"));
        if(part.startsWith("x2")) {
            cardC=ed->viewport()->grab().toImage(); rectC=structure->geometry().adjusted(-60,-80,60,40);
            check(cardC.save(out.filePath("card-C.png")),"capture card-C.png");
        }
    }
    const QString ok=QString(QChar(0x2713)), open=QString(QChar(0x25CB));
    check(lists==QStringList({ok+"x1 "+open+"x2 "+open+"x3",ok+"x1 "+ok+"x2 "+open+"x3",ok+"x1 "+ok+"x2 "+ok+"x3"}),
          "card C: the checklist follows typing: "+lists.join(" | "));
    restore();

    // The main window's hover card on -10 of face 2 (line 52), opened by the
    // pointer resting 450 ms and closed 300 ms after it leaves.
    auto pointAt=[&](int line,int column) {
        const long pos=ed->SendScintilla(SB::SCI_POSITIONFROMLINE,long(line))+column;
        return QPoint(int(ed->SendScintilla(SB::SCI_POINTXFROMPOSITION,0UL,pos))+3,
                      int(ed->SendScintilla(SB::SCI_POINTYFROMPOSITION,0UL,pos))+5);
    };
    ed->setFirstVisibleLine(30); QTest::qWait(50);
    {   const QPoint p=pointAt(51,13);
        QMouseEvent move(QEvent::MouseMove,p,ed->viewport()->mapToGlobal(p),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(ed->viewport(),&move);
        QTest::qWait(250);
        const bool early=hover->isVisible();
        QTest::qWait(450);
        check(!early && hover->isVisible(),"the hover opens after 450 ms, not before");
        const auto &r=hover->record();
        check(r.title.startsWith("edge 10") && r.rows.size()>=3 && r.rows[0].label=="In face 2",
              "the hover on -10 shows edge 10 and its use in face 2: "+r.title);
        const QImage card=ed->viewport()->grab().toImage();
        check(card.save(out.filePath("hover.png")),"capture hover.png");
        check(sideBySide(mockup,QRect(700,983,404,202),around(card,hover->geometry().adjusted(-120,-40,20,20)),
                         out.filePath("hover-side-by-side.png")),"side by side hover-side-by-side.png");
        QEvent leave(QEvent::Leave); QApplication::sendEvent(ed->viewport(),&leave);
        QTest::qWait(450);
        check(!hover->isVisible(),"the hover closes after the pointer leaves");
    }

    // Card I: the manual on hover and F1, with the no-Hessian warning.
    ed->replaceLine(6,"quantity wet energy method facet_2form_sq_integral");
    waitIndex();
    ed->ensureLineVisible(64); QTest::qWait(30);       // Task 33: the window is shorter without the Author docks
    ws->showHoverAt(ed,pointAt(64,38));
    {   const auto &r=hover->record();
        bool warned=false; for(const auto &row:r.rows) if(row.state==2 && row.value.contains("wet")) warned=true;
        check(hover->isVisible() && r.kind=="keyword" && r.manualAnchor=="commands.htm#hessian" && warned,
              "card I: hessian shows the manual and warns about quantity wet");
        cardI=ed->viewport()->grab().toImage(); rectI=hover->geometry().adjusted(-120,-40,20,20);
        check(cardI.save(out.filePath("card-I.png")),"capture card-I.png");
    }
    hover->hide();
    QUrl opened;
    ws->openManual=[&](const QUrl &url) { opened=url; };
    ed->setCursorPosition(64,38); ed->setFocus();
    QTest::keyClick(ed,Qt::Key_F1);
    check(opened.fileName()=="commands.htm" && opened.fragment()=="hessian" && QFileInfo(opened.toLocalFile()).isFile(),
          "F1 opens commands.htm#hessian: "+opened.toString());
    ws->openManual=nullptr;
    restore();

    // Card L: the contact-angle wall snippet and its tab walk.
    ed->replaceLine(16,""); ed->setCursorPosition(16,0);
    QTest::keyClicks(ed,"wall");
    int row=-1;
    for(int i=0;i<popup->items().size();++i) if(popup->items()[i].snippet && popup->items()[i].insertText=="snippet:contact_wall") row=i;
    check(popup->isVisible() && row>=0,"the wall snippet is offered in the header");
    for(int i=0;i<row;++i) QTest::keyClick(ed,Qt::Key_Down);
    QTest::keyClick(ed,Qt::Key_Return);
    check(ed->snippetActive() && selected()=="2","the snippet starts on its first stop (constraint 2)");
    const QImage cardL=ed->viewport()->grab().toImage(); rectL=QRect(0,pointAt(16,0).y()-40,620,200);
    check(cardL.save(out.filePath("card-L.png")),"capture card-L.png");
    QStringList walk; walk<<selected();
    QTest::keyClick(ed,Qt::Key_Tab); walk<<selected();
    QTest::keyClicks(ed,"side");
    for(int i=0;i<4;++i) { QTest::keyClick(ed,Qt::Key_Tab); walk<<selected(); }
    QTest::keyClick(ed,Qt::Key_Tab);
    check(walk==QStringList({"2","wall","x","0","-cos(angle*pi/180)*z","0"}),"the tab walk of card L: "+walk.join(" | "));
    check(!ed->snippetActive(),"the last Tab ends the snippet at $0");
    {   // The whole text byte for byte: only line 17 became the six snippet lines.
        QStringList lines=originalText.split(u'\n');
        lines[16]=QStringLiteral("constraint 2   /* side */\n    formula: x = 0\n    energy:\n"
                                 "    e1: 0\n    e2: -cos(angle*pi/180)*z\n    e3: 0");
        const QByteArray expected=lines.join(u'\n').toUtf8(), got=ed->text().toUtf8();
        check(got==expected,QString("the final text matches byte for byte (%1 bytes, expected %2)").arg(got.size()).arg(expected.size()));
    }

    // Full-window captures with the completion popup open, dark and light.
    restore();
    ed->setFirstVisibleLine(30);
    ed->replaceLine(44,"13   9 10 "); caretAtEnd(44); ed->setFocus();
    for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}) {
        Theme::setOverride(scheme); Theme::apply(*qApp); ws->applyTheme(scheme);
        QTest::qWait(150);
        if(popup->isVisible()) QTest::keyClick(ed,Qt::Key_Escape);
        ed->replaceLine(44,"13   9 10 "); caretAtEnd(44);
        QTest::keyClicks(ed,"co"); QTest::qWait(100);
        const QString name=scheme==Theme::Scheme::Dark?"dark":"light";
        check(popup->isVisible() && shell.grab().save(out.filePath("writing-"+name+".png")),"capture writing-"+name+".png");
        if(scheme==Theme::Scheme::Dark) {
            check(sideBySide(mockup,QRect(26,1805,474,370),around(cardA,rectA),
                             out.filePath("card-A-side-by-side.png")),"side by side card-A-side-by-side.png");
            check(sideBySide(mockup,QRect(526,1805,474,370),around(cardB,rectB),out.filePath("card-B-side-by-side.png")),
                  "side by side card-B-side-by-side.png");
            check(sideBySide(mockup,QRect(1027,1805,474,370),around(cardC,rectC),out.filePath("card-C-side-by-side.png")),
                  "side by side card-C-side-by-side.png");
            check(sideBySide(mockup,QRect(1027,2583,474,362),around(cardI,rectI),out.filePath("card-I-side-by-side.png")),
                  "side by side card-I-side-by-side.png");
            check(sideBySide(mockup,QRect(1027,2970,474,328),around(cardL,rectL),out.filePath("card-L-side-by-side.png")),
                  "side by side card-L-side-by-side.png");
        }
    }
    Theme::setOverride(std::nullopt); Theme::apply(*qApp); ws->applyTheme(Theme::current());
    restore();
    if(mode) mode->setCurrentIndex(0);
    QTest::qWait(100);
    log<<(passed?"ROUTE PASS\n":"ROUTE FAIL\n");
    return passed?0:1;
}
