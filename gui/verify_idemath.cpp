// Editor math view Task 9 (D-242): the math view in the real window, through
// the production ribbon drop-down, commands, keys and editor. The fixture
// gui/tests/data/math-view.fe is fe/mound.fe plus a fraction, a conditional,
// a boundary, an integrand and one unsupported expression (x[1]). Captures
// preview-*.png and edit-*.png (dark and light) are written beside checks.txt.
// The math keys go to an INI file under DIR (setMathSettingsFile), never the
// user's store: a verification route neither reads nor writes it.
#include "verify_workspacecommon.h"
#include "engine.h"
#include "shell.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/fegoto.h"
#include "ide/gotobox.h"
#include "ide/mathfield.h"
#include "ide/mathspans.h"
#include "ide/mathtree.h"
#include "ide/structurehelp.h"
#include "theme.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QToolButton>
#include <QtTest/QTest>
#include <algorithm>
#include <memory>

using namespace Ide;
namespace {
using SB=QsciScintillaBase;
QByteArray readAll(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray(); }

struct Span { int line=0, begin=0, end=0; QString text; };

// The spans the math view renders: mathSpans kept by MathTree (structure only).
QVector<Span> renderedSpans(FeEditor *ed)
{
    ed->SendScintilla(SB::SCI_COLOURISE,0UL,-1L);
    QVector<Span> out;
    for(int line=0;line<ed->lines();++line) {
        const QString text=ed->lineText(line);
        for(const MathSpan &s:mathSpans(text,ed->styler()->lexedLine(line),ed->styler()->stateBefore(line),line))
            if(MathTree::parse(QStringView(text).mid(s.begin,s.end-s.begin)).ok())
                out.append({line,s.begin,s.end,text.mid(s.begin,s.end-s.begin)});
    }
    return out;
}

// Columns [begin, end) of a line in editor widget coordinates (ASCII fixture:
// columns are bytes), where Scintilla places the raw text now.
QRect columnsRect(FeEditor *ed,int line,int begin,int end)
{
    const long a=ed->positionFromLineIndex(line,begin), b=ed->positionFromLineIndex(line,end);
    const int x0=int(ed->SendScintilla(SB::SCI_POINTXFROMPOSITION,0UL,a));
    const int x1=int(ed->SendScintilla(SB::SCI_POINTXFROMPOSITION,0UL,b));
    const int y=int(ed->SendScintilla(SB::SCI_POINTYFROMPOSITION,0UL,a));
    const int h=int(ed->SendScintilla(SB::SCI_TEXTHEIGHT,(unsigned long)line));
    return QRect(ed->viewport()->mapTo(ed,QPoint(x0,y)),QSize(std::max(1,x1-x0),h));
}

QImage part(const QImage &img,const QRect &r)
{
    const qreal d=img.devicePixelRatio();
    return img.copy(QRect(qRound(r.x()*d),qRound(r.y()*d),qRound(r.width()*d),qRound(r.height()*d)));
}

int lineContaining(FeEditor *ed,const QString &text)
{
    for(int line=0;line<ed->lines();++line) if(ed->lineText(line).contains(text)) return line;
    return -1;
}
}

int verifyIdeMath(Shell &shell,Engine &active,const QString &directory)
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

    QTemporaryDir temp; const QString copy=QDir(temp.path()).filePath("math-view.fe");
    const QByteArray fixture=readAll(QDir::current().filePath("gui/tests/data/math-view.fe"));
    { QFile f(copy); f.open(QIODevice::WriteOnly); f.write(fixture); }
    check(!fixture.isEmpty(),"gui/tests/data/math-view.fe read from the repository");

    auto mode=WorkspaceEvidence::selector(shell);
    if(mode) mode->setCurrentIndex(1);
    QTest::qWait(200);
    auto *ws=shell.editorWorkspace;
    if(!ws || !ws->isVisible()) { check(false,"Editor workspace shown"); log<<"ROUTE FAIL\n"; return 1; }
    check(ws->mathModeKey()=="off","a verification route starts with the math view Off (the stored mode is not read)");
    // Task 9: the math keys go to this route's own INI file.
    const QString ini=out.filePath("math-settings.ini");
    QFile::remove(ini);
    ws->setMathSettingsFile(ini);
    auto store=[&] { return std::make_unique<QSettings>(ini,QSettings::IniFormat); };
    ws->setMathMode(QStringLiteral("off"));       // the fixture opens with the math view never enabled
    check(store()->value("ide/math").toString()=="off" && !store()->contains("ide/math_last"),
          "Off is written to the route's store as ide/math; ide/math_last is not written for Off");
    QString why;
    check(ws->openFile(copy,&why),"opens a copy of the fixture "+why);
    FeEditor *ed=ws->currentEditor();
    if(!ed) { log<<"ROUTE FAIL\n"; return 1; }
    const QString original=ed->text();
    const auto fixtureDocument=DocumentState::fromBytes(fixture,copy);
    check(original==fixtureDocument.text() && fixtureDocument.toBytes(original)==fixture,
          "the editor opens the fixture text with its original bytes recoverable");
    const long caretPeriod=ed->SendScintilla(SB::SCI_GETCARETPERIOD);
    ed->SendScintilla(SB::SCI_SETCARETPERIOD,0UL);   // a steady caret, so grabs compare
    ed->setFocus(); ed->setFirstVisibleLine(0); ed->setCursorPosition(0,0);
    {   QElapsedTimer t; t.start(); QTest::qWait(1500);
        while(ws->previewRunning(ws->currentIndex()) && t.elapsed()<20000) QTest::qWait(50);
        QTest::qWait(500); }
    check(!ed->isUndoAvailable() && !ed->isModified(),"the opened fixture has no undo step and is unmodified");

    const QVector<Span> spans=renderedSpans(ed);
    QStringList listed; for(const Span &s:spans) listed<<QString("%1:%2").arg(s.line+1).arg(s.text);
    note("rendered spans "+listed.join(" | "));
    const int fracLine=lineContaining(ed,"PARAMETER tilt"), condLine=lineContaining(ed,"PARAMETER pick"),
              boundLine=lineContaining(ed,"x1: cos(p1)"), integLine=lineContaining(ed,"scalar_integrand:"),
              rawLine=lineContaining(ed,"formula: x[1]"), formulaLine=lineContaining(ed,"formula: x3 = 0");
    auto spanOn=[&](int line) { for(const Span &s:spans) if(s.line==line) return s; Span none; none.line=-1; return none; };
    check(spanOn(fracLine).text=="2*pi/3" && spanOn(condLine).text=="angle > 45 ? 1 : 2" &&
          spanOn(boundLine).text=="cos(p1)" && spanOn(integLine).text=="z^2 + x*y" && spanOn(formulaLine).text=="x3 = 0",
          "the fraction, conditional, boundary, integrand and formula spans are rendered");
    const int rawBegin=int(ed->lineText(rawLine).indexOf("x[1]")), rawEnd=int(ed->lineText(rawLine).size());
    check(rawLine>=0 && spanOn(rawLine).line<0,"the x[1] formula is not a rendered span (unsupported)");

    // 1. Off equals a never-enabled view.
    const QImage never=ed->grab().toImage();
    ed->setCursorPosition(boundLine,1); ed->setFirstVisibleLine(0); QTest::qWait(250);
    const QImage neverCaret=ed->grab().toImage();
    QVector<QRect> offRects; for(const Span &s:spans) offRects<<columnsRect(ed,s.line,s.begin,s.end);
    const QRect offRaw=columnsRect(ed,rawLine,rawBegin,rawEnd), offCaret=columnsRect(ed,boundLine,spanOn(boundLine).begin,spanOn(boundLine).end);
    ed->setCursorPosition(0,0); QTest::qWait(250);

    // The drop-down (ribbon_editor_math, menu ideMathMode) keeps its checks in sync.
    auto *mathButton=shell.findChild<QToolButton *>("ribbon_editor_math");
    auto action=[&](const char *key) { return shell.findChild<QAction *>(QString("ideMathMode_")+key); };
    auto synced=[&](const QString &key) {
        bool ok=ws->mathModeKey()==key && store()->value("ide/math").toString()==key;
        const FeEditor::MathMode want=key==u"edit"?FeEditor::MathMode::Edit:key==u"preview"?FeEditor::MathMode::Preview:FeEditor::MathMode::Off;
        ok=ok && ed->mathMode()==want;
        for(const char *k:{"off","preview","edit"}) ok=ok && action(k) && action(k)->isChecked()==(key==QLatin1String(k));
        if(!ok) note(QString("mode detail, want %1: key %2 setting %3 editor %4 checks %5%6%7").arg(key,ws->mathModeKey(),store()->value("ide/math").toString())
                     .arg(int(ed->mathMode())).arg(action("off")->isChecked()).arg(action("preview")->isChecked()).arg(action("edit")->isChecked()));
        return ok;
    };
    check(mathButton && mathButton->menu() && mathButton->menu()->objectName()=="ideMathMode" &&
          action("off") && action("preview") && action("edit"),"the ribbon Math button carries the ideMathMode drop-down");
    check(synced("off"),"Off: the mode, the editor, the checked item and ide/math agree");

    // 2. Preview from the drop-down.
    action("preview")->trigger(); QTest::qWait(400);
    check(synced("preview"),"the drop-down's Preview sets the mode, the editor, its check and ide/math");
    const QImage preview=ed->grab().toImage();
    int differ=0; QStringList same;
    for(int i=0;i<spans.size();++i) {
        const QRect r=columnsRect(ed,spans[i].line,spans[i].begin,spans[i].end);
        if(part(never,offRects[i])!=part(preview,r)) ++differ; else same<<spans[i].text;
    }
    check(!spans.isEmpty() && differ==spans.size(),QString("Preview: every rendered span's pixels differ from Off (%1 of %2) %3")
          .arg(differ).arg(spans.size()).arg(same.join(", ")));
    check(part(never,offRaw)==part(preview,columnsRect(ed,rawLine,rawBegin,rawEnd)),"Preview: the unsupported x[1] span's pixels equal Off");
    // 5. A fraction reserves annotation lines.
    const int reserved=int(ed->SendScintilla(SB::SCI_ANNOTATIONGETLINES,(unsigned long)fracLine));
    note(QString("fraction line %1 reserves %2 annotation line(s); the conditional line %3")
         .arg(fracLine+1).arg(reserved).arg(ed->SendScintilla(SB::SCI_ANNOTATIONGETLINES,(unsigned long)condLine)));
    check(reserved>0,"Preview: the fraction line reserves annotation lines");
    ed->setCursorPosition(boundLine,1); ed->setFirstVisibleLine(0); QTest::qWait(300);
    const QImage previewCaret=ed->grab().toImage();
    check(part(neverCaret,offCaret)==part(previewCaret,columnsRect(ed,boundLine,spanOn(boundLine).begin,spanOn(boundLine).end)),
          "Preview: the caret line (x1: cos(p1)) shows its raw text");
    check(part(neverCaret,offRects[0])!=part(previewCaret,columnsRect(ed,spans[0].line,spans[0].begin,spans[0].end)),
          "Preview: another line stays rendered while the caret is on the x1 line");
    ed->setCursorPosition(0,0); QTest::qWait(250);
    action("off")->trigger(); QTest::qWait(400);
    check(synced("off"),"the drop-down's Off sets the mode and its check");
    bool annotations=false; for(int l=0;l<ed->lines();++l) annotations=annotations || ed->SendScintilla(SB::SCI_ANNOTATIONGETLINES,(unsigned long)l)>0;
    check(!annotations,"Off removes every reserved annotation line");
    check(ed->grab().toImage()==never,"Off: the grab equals the grab with the math view never enabled");

    // 3. Off, Preview, Edit, Off: no byte, no undo step (caret in a span, so Edit opens the field).
    ed->setCursorPosition(boundLine,6); QTest::qWait(150);
    bool fieldOpened=false;
    for(const char *k:{"off","preview","edit","off"}) {
        action(k)->trigger(); QTest::qWait(300);
        if(QLatin1String(k)==u"edit") fieldOpened=ed->mathField() && ed->mathField()->isOpen() && ed->mathField()->isVisible();
    }
    check(fieldOpened,"Edit opens the field over the span at the caret");
    check(ed->text()==original && !ed->isUndoAvailable() && !ed->isModified(),
          "Off, Preview, Edit, Off: text() byte-identical, undo stack empty, unmodified");

    // The three commands (Go to anything ">") and the ide/math, ide/math_last semantics.
    auto command=[&](const QString &title,const QString &id) {
        ws->openGoTo(QStringLiteral(">")); QTest::qWait(50);
        GoToBox *go=ws->goToBox();
        QTest::keyClicks(go->input(),title); QTest::qWait(50);
        const bool first=!go->rows().isEmpty() && go->rows().first().command==id;
        if(!first) note("palette rows for "+title+": "+(go->rows().isEmpty()?QString("none"):go->rows().first().command));
        QTest::keyClick(go->input(),Qt::Key_Return); QTest::qWait(250);
        ed->setFocus();
        return first;
    };
    auto last=[&] { return store()->value("ide/math_last").toString(); };
    check(command("Math view: rendered editing","editor.math_edit") && synced("edit") && last()=="edit",
          "command editor.math_edit sets Edit, the drop-down check, ide/math and ide/math_last");
    check(command("Toggle math view","editor.math_toggle") && synced("off") && last()=="edit",
          "command editor.math_toggle from Edit turns it off; ide/math_last stays edit");
    check(command("Toggle math view","editor.math_toggle") && synced("edit"),"editor.math_toggle again returns to Edit (ide/math_last)");
    check(command("Math view: rendered, raw at caret","editor.math_preview") && synced("preview") && last()=="preview",
          "command editor.math_preview sets Preview and ide/math_last");
    QTest::keyClick(ed,Qt::Key_M,Qt::ControlModifier|Qt::AltModifier); QTest::qWait(250);
    check(synced("off") && last()=="preview","Ctrl+Alt+M from Preview turns it off; ide/math_last stays preview");
    QTest::keyClick(ed,Qt::Key_M,Qt::ControlModifier|Qt::AltModifier); QTest::qWait(250);
    check(synced("preview"),"Ctrl+Alt+M again returns to Preview");
    {   // As Windows sends it: Ctrl+Alt+M with a control character, and AltGr+M with its letter.
        QKeyEvent press(QEvent::KeyPress,Qt::Key_M,Qt::ControlModifier|Qt::AltModifier,QString(QChar(13)));
        QApplication::sendEvent(ed,&press); QTest::qWait(250);
        check(synced("off"),"Ctrl+Alt+M carrying a control character toggles (to Off)");
        const QString before=ed->text();
        QKeyEvent altGr(QEvent::KeyPress,Qt::Key_M,Qt::ControlModifier|Qt::AltModifier,QString(QChar(0x00B5)));
        QApplication::sendEvent(ed,&altGr); QTest::qWait(250);
        const bool typed=ed->text()!=before;
        note(QString("AltGr+M (Ctrl+Alt, text µ) %1").arg(typed?"typed µ":"typed nothing"));
        check(synced("off"),"AltGr+M (Ctrl+Alt with the printable text µ) does not toggle the math view");
        while(ed->isUndoAvailable()) ed->undo();
        check(ed->text()==original && !ed->isModified(),"undo restores the bytes after AltGr+M");
    }
    store()->remove("ide/math_last");
    QTest::keyClick(ed,Qt::Key_M,Qt::ControlModifier|Qt::AltModifier); QTest::qWait(250);
    check(synced("edit") && last()=="edit","without ide/math_last, Ctrl+Alt+M turns the view on in Edit (the default)");

    // The split view carries the primary's mode; Ctrl+Alt+M works from it.
    ws->setSplit(true); QTest::qWait(300);
    FeEditor *split=ws->splitEditor();
    check(split && ws->splitShown() && split->mathMode()==FeEditor::MathMode::Edit,"the split view opens in the primary's mode (Edit)");
    action("preview")->trigger(); QTest::qWait(250);
    check(split && split->mathMode()==FeEditor::MathMode::Preview && synced("preview"),"the split view follows the drop-down (Preview)");
    if(split) {
        split->setFocus(); QTest::keyClick(split,Qt::Key_M,Qt::ControlModifier|Qt::AltModifier); QTest::qWait(250);
        check(synced("off") && split->mathMode()==FeEditor::MathMode::Off,"Ctrl+Alt+M with focus in the split view toggles both views (Off)");
        QTest::keyClick(split,Qt::Key_M,Qt::ControlModifier|Qt::AltModifier); QTest::qWait(250);
        check(synced("preview") && split->mathMode()==FeEditor::MathMode::Preview,"and again from the split view (Preview)");
    }
    ws->setSplit(false); QTest::qWait(200);
    check(ed->text()==original && !ed->isUndoAvailable(),"commands, keys and the split view changed no byte");

    // 4. Edit: +1 in formula through MathField, one undo step.
    action("edit")->trigger(); QTest::qWait(200);
    const MathField *field=ed->mathField();
    auto fieldShown=[&] { return field && field->isOpen() && field->isVisible(); };
    ed->setFocus(); ed->setCursorPosition(formulaLine,11); QTest::qWait(300);   // after x3
    check(fieldShown() && field->line()==formulaLine,"Edit: the caret after x3 opens the field over the formula");
    QTest::keyClicks(ed,"+"); QTest::qWait(100);
    check(ed->text()==original && !ed->isModified() && fieldShown() && field->draftText()=="x3+ = 0",
          "Edit: + makes a draft with an empty slot that is not written ("+(field?field->draftText():QString())+")");
    QTest::keyClicks(ed,"1"); QTest::qWait(150);
    const QString typedLine=ed->lineText(formulaLine);
    note("formula line after +1: "+typedLine);
    check(typedLine=="formula: x3+1 = 0" && ed->isModified(),"Edit: typing +1 gives formula: x3+1 = 0");
    ed->undo(); const bool oneStep=ed->text()==original; ed->redo();
    check(oneStep && ed->lineText(formulaLine)=="formula: x3+1 = 0","the +1 edit is one undo step (undo restores, redo reapplies)");
    QTest::keyClick(ed,Qt::Key_Z,Qt::ControlModifier); QTest::qWait(200);
    check(ed->text()==original && !ed->isModified() && !ed->isUndoAvailable(),"Ctrl+Z restores the text exactly, unmodified, undo stack empty");

    // Esc, Tab and a draft: bytes and the modified flag.
    // The structure help card takes the first Esc (editorworkspace.cpp keyFilter); the field the next.
    auto escape=[&](const QString &where) {
        StructureHelp *help=ws->structureHelp(ws->currentIndex());
        if(help && help->isVisible()) {
            QTest::keyClick(ed,Qt::Key_Escape); QTest::qWait(150);
            check(help->isHidden() && field->isOpen() && ed->text()==original,"the first Esc on "+where+" closes the structure help card and keeps the field");
        }
        QTest::keyClick(ed,Qt::Key_Escape); QTest::qWait(200);
    };
    ed->setCursorPosition(boundLine+1,7); QTest::qWait(300);           // x2: sin(p1), inside
    check(fieldShown(),"the field opens on x2: sin(p1)");
    escape(QStringLiteral("x2: sin(p1)"));
    check(!field->isOpen() && ed->text()==original && !ed->isModified() && ed->caretLine()==boundLine+1,
          QString("Esc closes the field to raw text on its line, no byte changes (open %1, same %2, modified %3, line %4)")
          .arg(field->isOpen()).arg(ed->text()==original).arg(ed->isModified()).arg(ed->caretLine()+1));
    ed->setCursorPosition(boundLine,6); QTest::qWait(300);
    check(fieldShown(),"the field opens on x1: cos(p1)");
    QTest::keyClick(ed,Qt::Key_Tab); QTest::qWait(200);
    int tl=0,tc=0; ed->getCursorPosition(&tl,&tc);
    check(!field->isOpen() && ed->text()==original && !ed->isModified() && tl==boundLine && tc==spanOn(boundLine).end,
          QString("Tab leaves the field at the span end (%1:%2), no tab inserted").arg(tl+1).arg(tc));
    ed->setCursorPosition(integLine,int(ed->lineText(integLine).size())); QTest::qWait(300);
    QTest::keyClicks(ed,"+"); QTest::qWait(100);
    check(fieldShown() && ed->text()==original && !ed->isModified(),"a draft (z^2 + x*y+) is not written");
    escape(QStringLiteral("the draft"));
    check(!field->isOpen() && ed->text()==original && !ed->isModified() && !ed->isUndoAvailable(),QString("Esc drops the draft: no byte, no undo step (open %1, same %2, modified %3, undo %4)")
          .arg(field->isOpen()).arg(ed->text()==original).arg(ed->isModified()).arg(ed->isUndoAvailable()));
    {   // A key right after the caret enters a span, before any paint: Scintilla
        // reports the caret move (SCN_UPDATEUI) when it paints, so the field is
        // not open or not shown yet and the key is the editor's.
        ed->setCursorPosition(condLine+1,0); QTest::qWait(200);
        const QString oldLine=ed->lineText(condLine);
        ed->setCursorPosition(condLine,int(oldLine.size()));
        note(QString("before the first paint the field is %1").arg(field->isOpen()?(field->isVisible()?"open and shown":"open, not shown"):"closed"));
        QTest::keyClicks(ed,"+"); QTest::qWait(200);
        const QString now=ed->text();
        const bool raw=ed->lineText(condLine)==oldLine+"+" && now.size()==original.size()+1;
        note(QString("the key went %1").arg(now==original?"nowhere (no byte)":raw?"raw: one + at the caret":"elsewhere: "+ed->lineText(condLine)));
        check((now==original && !ed->isModified()) || (raw && ed->isModified()),
              "a key before the field's first paint adds at most its own byte, and the modified flag matches");
        while(ed->isUndoAvailable()) ed->undo();
        check(ed->text()==original && !ed->isModified(),"undo restores the bytes and clears the modified flag");
    }

    // The strip with its field's line scrolled away does nothing.
    ed->setFirstVisibleLine(0); ed->setCursorPosition(fracLine,int(ed->lineText(fracLine).size())); QTest::qWait(400);
    const QWidget *strip=field->toolStrip();
    check(fieldShown() && strip && strip->isVisible(),"the equation tools are shown with the field on the fraction line");
    const QString draft=field->draftText();
    ed->setFirstVisibleLine(fracLine+40); QTest::qWait(400);
    check(field->isOpen() && !field->isVisible() && !strip->isVisible(),"scrolling the line away hides the field and its tools");
    for(const char *name:{"mathToolFraction","mathToolPi","mathToolConditional","mathToolRaw"})
        if(auto *b=strip->findChild<QToolButton *>(name)) b->click();
    QTest::qWait(200);
    check(ed->text()==original && !ed->isModified() && !ed->isUndoAvailable() && field->isOpen() && field->draftText()==draft,
          "a tool button clicked while its line is scrolled away changes no byte and leaves the field");
    ed->setFirstVisibleLine(0); QTest::qWait(300);
    check(fieldShown() && strip->isVisible(),"scrolling back shows the field and its tools again");

    // 6. Captures, dark and light.
    ed->setFocus();
    for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}) {
        Theme::setOverride(scheme); Theme::apply(*qApp); ws->applyTheme(scheme);
        const QString name=scheme==Theme::Scheme::Dark?"dark":"light";
        action("preview")->trigger(); ed->setFirstVisibleLine(0); ed->setCursorPosition(0,0); QTest::qWait(400);
        check(shell.grab().save(out.filePath("preview-"+name+".png")),"capture preview-"+name+".png");
        action("edit")->trigger(); ed->setCursorPosition(fracLine,int(ed->lineText(fracLine).size())); QTest::qWait(500);
        check(fieldShown() && shell.grab().save(out.filePath("edit-"+name+".png")),"capture edit-"+name+".png (field open)");
        ed->setCursorPosition(0,0); QTest::qWait(100);
    }
    Theme::setOverride(std::nullopt); Theme::apply(*qApp); ws->applyTheme(Theme::current());
    action("off")->trigger(); QTest::qWait(200);
    check(ed->text()==original && !ed->isModified() && !ed->isUndoAvailable(),"the captures changed no byte");

    // At 1280x800, Math is reachable on the ribbon or in its folded View group.
    {   const QSize was=shell.size();
        shell.resize(1280,800); QTest::qWait(400);
        note(QString("window %1x%2, ribbon %3 px, minimum %4").arg(shell.width()).arg(shell.height())
             .arg(ws->ribbon()->width()).arg(ws->ribbon()->minimumSizeHint().width()));
        QStringList squeezed; int previous=-1;
        auto buttons=ws->ribbon()->findChildren<QToolButton *>();
        buttons.erase(std::remove_if(buttons.begin(),buttons.end(),[](QToolButton *b) { return !b->isVisible(); }),buttons.end());
        std::sort(buttons.begin(),buttons.end(),[&](QToolButton *a,QToolButton *b) {
            return a->mapTo(ws->ribbon(),QPoint()).x()<b->mapTo(ws->ribbon(),QPoint()).x(); });
        for(auto *b:buttons) {
            const int left=b->mapTo(ws->ribbon(),QPoint()).x(),text=b->fontMetrics().horizontalAdvance(b->text());
            if(b->width()<text+4 || left<previous)
                squeezed<<QString("%1 (width %2, text %3, left %4, previous right %5)").arg(b->text()).arg(b->width()).arg(text).arg(left).arg(previous);
            previous=left+b->width();
        }
        const bool direct=mathButton && mathButton->isVisible() &&
            mathButton->mapTo(ws->ribbon(),QPoint()).x()+mathButton->width()<=ws->ribbon()->width();
        auto *view=ws->ribbon()->findChild<QToolButton *>("ribbonCollapsed_Editor_View");
        bool folded=false;
        if(view && view->isVisible() && view->menu() && mathButton && mathButton->menu())
            for(auto *item:view->menu()->actions())
                folded|=item->text()=="Math" && item->isEnabled() && item->menu()==mathButton->menu();
        check(shell.width()<=1280 && (direct || folded) && squeezed.isEmpty() && previous<=ws->ribbon()->width(),
              "at 1280x800 every visible Editor ribbon label fits and Math remains accessible "+squeezed.join(", "));
        shell.resize(was); QTest::qWait(200);
    }

    ed->SendScintilla(SB::SCI_SETCARETPERIOD,(unsigned long)caretPeriod);
    ws->closeDocument(ws->currentIndex()); QTest::qWait(50);
    if(mode) mode->setCurrentIndex(0);
    QTest::qWait(100);
    {   const auto s=store(); note(QString("route store at the end: ide/math=%1 ide/math_last=%2 (file removed)")
             .arg(s->value("ide/math").toString(),s->value("ide/math_last").toString())); }
    QFile::remove(ini);
    log<<(passed?"ROUTE PASS\n":"ROUTE FAIL\n");
    return passed?0:1;
}
