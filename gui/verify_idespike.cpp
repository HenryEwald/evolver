// Editor workspace Task 3 (D-238): measure the vendored QScintilla 2.14.1
// capabilities the plan relies on, in a real window. A throwaway route: it is
// not in regression-routes.txt and Task 33 deletes it.
#include "engine.h"
#include "shell.h"

#include <Qsci/qscilexercustom.h>
#include <Qsci/qsciscintilla.h>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QTextStream>
#include <QtTest/QTest>

namespace {
// Item 4: inlay hints painted over the viewport after Scintilla has drawn.
class HintEditor : public QsciScintilla {
public:
    int hintLine=-1; QString hint;
protected:
    void paintEvent(QPaintEvent *event) override {
        QsciScintilla::paintEvent(event);
        if(hintLine<0) return;
        const long end=SendScintilla(SCI_GETLINEENDPOSITION,hintLine);
        const int x=int(SendScintilla(SCI_POINTXFROMPOSITION,0UL,end))+12;
        const int y=int(SendScintilla(SCI_POINTYFROMPOSITION,0UL,end));
        QPainter p(viewport()); p.fillRect(QRect(x,y+2,90,12),QColor(255,0,255));
        p.setPen(Qt::white); p.drawText(QRect(x,y,90,16),Qt::AlignCenter,hint);
    }
};
// Item 9: a container lexer that styles each requested range.
class CountingLexer : public QsciLexerCustom {
public:
    using QsciLexerCustom::QsciLexerCustom;
    long styled=0; int calls=0;
    const char *language() const override { return "spike"; }
    QString description(int style) const override { return style==0?QStringLiteral("Default"):QString(); }
    void styleText(int start,int end) override {
        ++calls; styled+=end-start; startStyling(start); setStyling(end-start,0);
    }
};
}

int verifyIdeSpike(Shell &,Engine &,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) { log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok; };
    auto note=[&](const QString &text) { log<<"MEASURED "<<text<<'\n'; log.flush(); };

    QFile mound(QDir::current().filePath("fe/mound.fe"));
    check(mound.open(QIODevice::ReadOnly),"fe/mound.fe opens from the working directory");
    const QString moundText=QString::fromUtf8(mound.readAll());

    HintEditor editor; editor.setUtf8(true);
    editor.resize(900,700); editor.move(-4000,-4000); editor.show();
    QTest::qWaitForWindowExposed(&editor);
    editor.setText("vertices\n1 0 0 0\n");
    check(editor.lines()==3 && editor.text()=="vertices\n1 0 0 0\n","smoke: QsciScintilla holds and returns text (Task 2)");

    // 1. Typing into several carets.
    editor.setText(moundText);
    editor.SendScintilla(QsciScintillaBase::SCI_SETMULTIPLESELECTION,1);
    editor.SendScintilla(QsciScintillaBase::SCI_SETADDITIONALSELECTIONTYPING,1);
    const long before=editor.length();
    for(int i=0;i<4;++i) {
        const long pos=editor.SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE,22+i);
        if(i==0) editor.SendScintilla(QsciScintillaBase::SCI_SETSELECTION,pos,pos);
        else editor.SendScintilla(QsciScintillaBase::SCI_ADDSELECTION,pos,pos);
    }
    editor.setFocus(); QTest::qWait(50);
    QTest::keyClick(editor.viewport(),Qt::Key_X);
    check(editor.length()-before==4 && editor.text(22).startsWith('x') && editor.text(25).startsWith('x'),
          "1. typing with 4 carets inserts 4 characters");

    // 2. Alt+drag makes a rectangular selection.
    editor.setText(moundText);
    auto pointOf=[&](int line,int column) {
        const long pos=editor.positionFromLineIndex(line,column);
        return QPoint(int(editor.SendScintilla(QsciScintillaBase::SCI_POINTXFROMPOSITION,0UL,pos))+1,
                      int(editor.SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION,0UL,pos))+4);
    };
    QTest::mousePress(editor.viewport(),Qt::LeftButton,Qt::AltModifier,pointOf(18,4));
    QTest::mouseMove(editor.viewport(),pointOf(21,8)); QTest::qWait(30);
    QTest::mouseRelease(editor.viewport(),Qt::LeftButton,Qt::AltModifier,pointOf(21,8));
    const bool rect=editor.SendScintilla(QsciScintillaBase::SCI_SELECTIONISRECTANGLE)!=0;
    note(QString("2. Alt+drag rectangular=%1 selections=%2").arg(rect)
         .arg(editor.SendScintilla(QsciScintillaBase::SCI_GETSELECTIONS)));
    check(rect,"2. Alt+drag gives a rectangular selection");

    // 3. Add the next occurrence (Ctrl+D in the plan).
    editor.SendScintilla(QsciScintillaBase::SCI_CLEARSELECTIONS);
    const int first=moundText.indexOf("constraint 1",moundText.indexOf("vertices"));
    const long b=editor.SendScintilla(QsciScintillaBase::SCI_POSITIONRELATIVE,0UL,long(first));
    editor.SendScintilla(QsciScintillaBase::SCI_SETSELECTION,b+10,b);
    editor.SendScintilla(QsciScintillaBase::SCI_TARGETWHOLEDOCUMENT);
    editor.SendScintilla(QsciScintillaBase::SCI_SETSEARCHFLAGS,QsciScintillaBase::SCFIND_MATCHCASE);
    editor.SendScintilla(QsciScintillaBase::SCI_MULTIPLESELECTADDNEXT);
    const long selections=editor.SendScintilla(QsciScintillaBase::SCI_GETSELECTIONS);
    check(selections==2,QString("3. SCI_MULTIPLESELECTADDNEXT adds the next match (%1 selections)").arg(selections));

    // 4. End-of-line annotations do not exist in Scintilla 3.x; the overlay does.
    note("4. SCI_EOLANNOTATIONSETTEXT absent from Qsci/qsciscintillabase.h (Scintilla 3.x): inlay hints use the overlay painter");
    editor.setText(moundText); editor.hintLine=51; editor.hint="2-3-7-6";
    editor.setFirstVisibleLine(40); editor.viewport()->update(); QTest::qWait(100);
    const QImage image=editor.viewport()->grab().toImage();
    const long end=editor.SendScintilla(QsciScintillaBase::SCI_GETLINEENDPOSITION,51);
    const int hx=int(editor.SendScintilla(QsciScintillaBase::SCI_POINTXFROMPOSITION,0UL,end))+14;
    const int hy=int(editor.SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION,0UL,end))+4;
    const QColor sample=image.pixelColor(QPoint(hx,hy)*image.devicePixelRatio());
    check(sample.red()>200 && sample.green()<60 && sample.blue()>200,
          QString("4. an overlay hint painted after the base paint is visible at the line end (%1)").arg(sample.name()));
    editor.hintLine=-1;

    // 5. Fold levels set by code fold their children.
    editor.setFolding(QsciScintilla::BoxedTreeFoldStyle);
    for(int line=0;line<editor.lines();++line) {
        const int level=line==17?(QsciScintillaBase::SC_FOLDLEVELBASE|QsciScintillaBase::SC_FOLDLEVELHEADERFLAG):
                        (line>17 && line<30)?QsciScintillaBase::SC_FOLDLEVELBASE+1:QsciScintillaBase::SC_FOLDLEVELBASE;
        editor.SendScintilla(QsciScintillaBase::SCI_SETFOLDLEVEL,line,level);
    }
    editor.SendScintilla(QsciScintillaBase::SCI_FOLDLINE,17,0L);
    check(!editor.SendScintilla(QsciScintillaBase::SCI_GETLINEVISIBLE,18) &&
          !editor.SendScintilla(QsciScintillaBase::SCI_GETLINEVISIBLE,29) &&
          editor.SendScintilla(QsciScintillaBase::SCI_GETLINEVISIBLE,30),
          "5. folding a code-set header hides lines 19-30 of mound.fe");
    editor.SendScintilla(QsciScintillaBase::SCI_FOLDALL,1L);

    // 6. Indicators on ranges.
    const int styles[]={QsciScintillaBase::INDIC_SQUIGGLE,QsciScintillaBase::INDIC_DOTS,QsciScintillaBase::INDIC_ROUNDBOX};
    bool indicators=true;
    for(int i=0;i<3;++i) {
        editor.SendScintilla(QsciScintillaBase::SCI_INDICSETSTYLE,8+i,styles[i]);
        editor.SendScintilla(QsciScintillaBase::SCI_SETINDICATORCURRENT,8+i);
        editor.SendScintilla(QsciScintillaBase::SCI_INDICATORFILLRANGE,100+20*i,8);
        indicators=indicators && editor.SendScintilla(QsciScintillaBase::SCI_INDICATORVALUEAT,8+i,103+20*i)!=0 &&
                   editor.SendScintilla(QsciScintillaBase::SCI_INDICATORVALUEAT,8+i,99+20*i)==0;
    }
    check(indicators,"6. squiggle, dots and round-box indicators mark exact ranges");

    // 7. Dwell start and end at 450 ms.
    int dwellStart=0,dwellEnd=0;
    QObject::connect(&editor,&QsciScintillaBase::SCN_DWELLSTART,[&](int,int,int) { ++dwellStart; });
    QObject::connect(&editor,&QsciScintillaBase::SCN_DWELLEND,[&](int,int,int) { ++dwellEnd; });
    editor.SendScintilla(QsciScintillaBase::SCI_SETMOUSEDWELLTIME,450);
    editor.setFirstVisibleLine(0); QTest::qWait(50);
    QTest::mouseMove(editor.viewport(),pointOf(4,12)); QTest::qWait(900);
    QTest::mouseMove(editor.viewport(),pointOf(8,3)); QTest::qWait(100);
    note(QString("7. dwell start %1, end %2 after a synthetic hover").arg(dwellStart).arg(dwellEnd));
    // Scintilla's dwell timer needs real pointer ticks, which a window off the
    // desktop does not get: FeEditor times hovers itself (mouseMoveEvent plus
    // a 450 ms QTimer), which the Task 17 route drives.
    log<<(dwellStart>=1?"DECISION hover: SCN_DWELLSTART\n":"DECISION hover: FeEditor's own 450 ms timer (no dwell off the desktop)\n");

    // 8. Margins: a 3 px colour change bar and a symbol margin with custom markers.
    editor.setMarginType(0,QsciScintilla::SymbolMargin); editor.setMarginWidth(0,16);
    editor.SendScintilla(QsciScintillaBase::SCI_SETMARGINTYPEN,1,6L /* SC_MARGIN_COLOUR */);
    editor.SendScintilla(QsciScintillaBase::SCI_SETMARGINWIDTHN,1,3L);
    int markers=0;
    for(int m=0;m<5;++m) {
        QPixmap pm(12,12); pm.fill(QColor::fromHsv(60*m,200,220));
        if(editor.markerDefine(pm,m)==m && editor.markerAdd(10+m,m)>=0) ++markers;
    }
    check(editor.SendScintilla(QsciScintillaBase::SCI_GETMARGINTYPEN,1)==6 && markers==5 &&
          (editor.markersAtLine(12)&(1<<2)),"8. colour margin and five custom markers");

    // 9. Restyle cost for one typed character in a 3000-line text.
    CountingLexer lexer(&editor); editor.setLexer(&lexer);
    QString big; for(int i=0;i<3000;++i) big+=QString("%1 %2 0.0 1.0 constraint 1\n").arg(i+1).arg(i*0.5);
    editor.setText(big); QTest::qWait(100);
    lexer.styled=0; lexer.calls=0;
    editor.setCursorPosition(1500,0); editor.setFocus();
    QElapsedTimer typed; typed.start();
    QTest::keyClick(editor.viewport(),Qt::Key_Y); QCoreApplication::processEvents();
    editor.viewport()->repaint();
    const qint64 ms=typed.elapsed();
    note(QString("9. one keystroke: %1 ms, styleText calls %2, characters restyled %3 of %4")
         .arg(ms).arg(lexer.calls).arg(lexer.styled).arg(editor.length()));
    // QScintilla asks for the tail of the document; FeStyler stops early once
    // a line's end state is unchanged. The budget (plan 5.9) is the gate.
    check(lexer.calls>=1 && ms<8,"9. one keystroke in 3000 lines restyles within the 8 ms budget");
    editor.setLexer(nullptr);

    // 10. UTF-8 and CRLF round trip.
    const QString unicode=QString::fromUtf8("// caf\xc3\xa9 \xe2\x9c\x93\r\nvertices\r\n1 0 0 0\r\n");
    editor.setText(unicode);
    check(editor.text()==unicode,"10. non-ASCII and CRLF text round-trips through setText/text");

    log<<"DECISION inlay hints: overlay painter in FeEditor::paintEvent (no EOL annotations in Scintilla 3.x)\n";
    log<<(selections==2?"DECISION Ctrl+D: native SCI_MULTIPLESELECTADDNEXT\n":
                        "DECISION Ctrl+D: built from SCI_ADDSELECTION and a target search\n");
    log<<(passed?"ROUTE PASS\n":"ROUTE FAIL\n");
    editor.hide();
    return passed?0:1;
}
