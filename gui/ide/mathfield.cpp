// Editor math view Task 7: see mathfield.h. Keys follow the plan's
// "Equation tools" section (Desmos): arrows move through the structure, `/`
// and `^` make structure, Backspace deletes structurally, Tab or right arrow
// at the end leaves the field, Esc returns to raw text for the line.
#include "ide/mathfield.h"
#include "ide/feeditor.h"
#include "ide/felexer.h"
#include "ide/festylerpalette.h"
#include "ide/popupstyle.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QToolButton>

#include <algorithm>
#include <cmath>

namespace Ide {

MathField::MathField(FeEditor *e) : QWidget(e->viewport()), editor(e)
{
    setObjectName("ideMathField");
    setCursor(Qt::IBeamCursor);
    setFocusPolicy(Qt::NoFocus);           // keys reach it through the editor
    hide();
    buildTools();
}

// Task 8, plan "Equation tools": fraction, power, square root, absolute value,
// parentheses, pi, a Greek picker, the function menu, comparisons, ?:, Raw
// text and Copy as LaTeX. Made once here, never while painting; the buttons
// take no focus, so the editor keeps its caret and the field its caret path.
void MathField::buildTools()
{
    using K=MathTemplate::Kind;
    tools=new QWidget(editor->viewport());
    tools->setObjectName("ideMathTools");
    tools->setAttribute(Qt::WA_StyledBackground,true);
    tools->setFocusPolicy(Qt::NoFocus);
    auto *row=new QHBoxLayout(tools);
    row->setContentsMargins(3,3,3,3); row->setSpacing(3);
    auto button=[&](const QString &label,const QString &tip,const char *name) {
        auto *b=new QToolButton(tools);
        b->setText(label); b->setToolTip(tip); b->setObjectName(QString::fromLatin1(name));
        b->setFocusPolicy(Qt::NoFocus);
        row->addWidget(b);
        return b;
    };
    auto tool=[&](const QString &label,const QString &tip,const char *name,K kind,const QString &text=QString()) {
        QObject::connect(button(label,tip,name),&QToolButton::clicked,tools,[this,kind,text] { insertTemplate({kind,text}); });
    };
    auto menuTool=[&](const QString &label,const QString &tip,const char *name,K kind,
                      const QVector<QPair<QString,QString>> &items) {
        QToolButton *b=button(label,tip,name);
        auto *menu=new QMenu(b);
        for(const auto &it:items) {
            const QString text=it.second;
            QObject::connect(menu->addAction(it.first),&QAction::triggered,tools,[this,kind,text] { insertTemplate({kind,text}); });
        }
        b->setMenu(menu); b->setPopupMode(QToolButton::InstantPopup);
    };
    tool(QStringLiteral("a/b"),QStringLiteral("Fraction"),"mathToolFraction",K::Fraction);
    tool(QStringLiteral("xⁿ"),QStringLiteral("Power"),"mathToolPower",K::Power);
    tool(QStringLiteral("√"),QStringLiteral("Square root"),"mathToolSqrt",K::Call,QStringLiteral("sqrt"));
    tool(QStringLiteral("|x|"),QStringLiteral("Absolute value"),"mathToolAbs",K::Call,QStringLiteral("abs"));
    tool(QStringLiteral("( )"),QStringLiteral("Parentheses"),"mathToolGroup",K::Group);
    tool(QStringLiteral("π"),QStringLiteral("pi"),"mathToolPi",K::Symbol,QStringLiteral("pi"));
    // The Greek names mathlayout.cpp shows as one glyph; U+03C2 (final sigma)
    // is skipped, so sigma onwards are one code point further.
    static const char *greek[]={"alpha","beta","gamma","delta","epsilon","zeta","eta","theta","iota","kappa","lambda","mu",
                                "nu","xi","omicron","pi","rho","sigma","tau","upsilon","phi","chi","psi","omega"};
    QVector<QPair<QString,QString>> letters;
    for(int i=0;i<24;++i) {
        const QChar glyph(char16_t(0x03B1+i+(i>=17 ? 1 : 0)));
        letters.append({QString(glyph)+QStringLiteral("  ")+QString::fromLatin1(greek[i]),QString::fromLatin1(greek[i])});
    }
    menuTool(QStringLiteral("α"),QStringLiteral("Greek letter"),"mathToolGreek",K::Symbol,letters);
    QVector<QPair<QString,QString>> functions;
    for(const QString &w:tableWords(KeywordTable::MathFunction)) functions.append({w,w});
    menuTool(QStringLiteral("f(x)"),QStringLiteral("Function"),"mathToolFunction",K::Call,functions);
    menuTool(QStringLiteral("<"),QStringLiteral("Comparison"),"mathToolCompare",K::Operator,
             {{QStringLiteral("<"),QStringLiteral("<")},{QStringLiteral("≤  <="),QStringLiteral("<=")},
              {QStringLiteral(">"),QStringLiteral(">")},{QStringLiteral("≥  >="),QStringLiteral(">=")},
              {QStringLiteral("=  =="),QStringLiteral("==")},{QStringLiteral("≠  !="),QStringLiteral("!=")}});
    tool(QStringLiteral("?:"),QStringLiteral("Conditional"),"mathToolConditional",K::Conditional);
    QObject::connect(button(QStringLiteral("Raw text"),QStringLiteral("Edit this expression as text (Esc)"),"mathToolRaw"),
                     &QToolButton::clicked,tools,[this] { rawText(); });
    QObject::connect(button(QStringLiteral("Copy as LaTeX"),QStringLiteral("Copy this expression as LaTeX"),"mathToolLatex"),
                     &QToolButton::clicked,tools,[this] { copyLatex(); });
    tools->hide();
}

// popupstyle.h: the .inp/.tog buttons in a popup frame; menus as .pop.
void MathField::styleTools()
{
    const int dark=editor->scheme==Theme::Scheme::Dark ? 1 : 0;
    if(dark==toolsDark) return;
    toolsDark=dark;
    const QString root=tools->objectName();
    tools->setStyleSheet(fieldStyleSheet(root,dark)+popupFrameStyleSheet(root,dark,4));
    for(QToolButton *b:tools->findChildren<QToolButton *>())
        if(b->menu()) b->menu()->setStyleSheet(menuStyleSheet(dark));
    tools->adjustSize();
}

// Above the field, or below it when the field is on the first visible line.
// Geometry changes only when it differs, so painting never loops.
void MathField::placeTools(const QRect &r)
{
    const QSize s=tools->size();
    const int x=std::clamp(r.left(),0,std::max(0,editor->viewport()->width()-s.width()));
    const int y=r.top()-s.height()>=0 ? r.top()-s.height() : r.top()+r.height();
    const QRect g(QPoint(x,y),s);
    if(tools->geometry()!=g) tools->setGeometry(g);
    if(tools->isHidden()) { tools->show(); tools->raise(); }
}

// The strip acts only on a field the user can see: paintMath hides the field
// (without closing it) when its line scrolls away, folds or is not rendered.
void MathField::insertTemplate(const MathTemplate &t)
{
    if(at>=0 && isVisible()) apply(mathInsertTemplate(tree,caret,t));
    editor->setFocus(Qt::OtherFocusReason);
}

// Raw text is Esc: the span stays text on this line until the caret leaves it.
void MathField::rawText()
{
    if(at>=0 && isVisible()) {
        const int line=at, column=begin+std::clamp(columnFromCaret(tree,caret),0,end-begin);
        close();
        editor->fieldSuppressLine=line;
        editor->setCaretColumn(line,column);
    }
    editor->setFocus(Qt::OtherFocusReason);
}

// The committed span, not a draft; nothing is evaluated (IDE-2), no byte changes.
void MathField::copyLatex()
{
    if(at>=0 && isVisible()) {
        const MathTree committed=MathTree::parse(QStringView(editor->lineText(at)).mid(begin,end-begin));
        if(committed.ok()) QGuiApplication::clipboard()->setText(committed.latex());
    }
    editor->setFocus(Qt::OtherFocusReason);
}

void MathField::open(int line,int b,int e,const MathTree &t,const MathCaret &c)
{
    at=line; begin=b; end=e; tree=t; caret=c;
    styleTools();
    rebuild();
    syncEditor();
    editor->viewport()->update();
}

void MathField::close()
{
    if(at<0) return;
    at=-1; tree=MathTree(); shown=MathTree(); layout=MathLayout();
    hide();
    tools->hide();
    editor->viewport()->update();
}

qreal MathField::fieldWidth() const { return layout.width+2*pad; }

// An empty slot lays out as a one-letter name so its dotted box has room;
// the box replaces the letter when painting.
void MathField::rebuild()
{
    shown=tree;
    for(int i=0;i<shown.nodes.size();++i) if(isMathHole(tree,i)) shown.nodes[i].text=QStringLiteral("M");
    layout=MathLayout::build(shown,editor->styler()->font(int(Style::Default)));
    update();
}

void MathField::place(QPointF o,qreal lineTop,qreal lineBottom)
{
    const qreal top=std::min(lineTop,o.y()-layout.ascent-1), bottom=std::max(lineBottom,o.y()+layout.descent+1);
    const QRect r(int(std::floor(o.x())),int(std::floor(top)),int(std::ceil(fieldWidth())),int(std::ceil(bottom-top)));
    origin=QPointF(o.x()-r.left()+pad,o.y()-r.top());
    if(geometry()!=r) setGeometry(r);
    if(isHidden()) show();
    raise();
    placeTools(r);
}

// A hidden field hides its strip; place() shows it again with the field.
void MathField::hideEvent(QHideEvent *e)
{
    if(tools) tools->hide();
    QWidget::hideEvent(e);
}

void MathField::paintEvent(QPaintEvent *)
{
    if(at<0) return;
    const auto &p=syntaxPalette(editor->scheme);
    QPainter painter(this);
    painter.fillRect(rect(),p.currentLine);
    layout.paint(painter,origin,p.mathInk,p.mathFaint);
    painter.setRenderHint(QPainter::Antialiasing,true);
    for(const MathBox &b:layout.boxes) {
        if(b.part!=MathBox::Part::Node || !isMathHole(tree,b.node)) continue;
        const QRectF r=b.rect.translated(origin).adjusted(0.5,1.5,-0.5,-0.5);
        painter.fillRect(r,p.currentLine);
        painter.setPen(QPen(p.mathFaint,1,Qt::DotLine)); painter.setBrush(Qt::NoBrush);
        painter.drawRect(r);
    }
    // The caret: the layout stop of the caret's node and offset.
    const int node=mathNodeAt(tree,caret.path);
    int best=-1;
    for(int k=0;k<layout.stops.size();++k) {
        const MathCaretStop &s=layout.stops[k];
        if(s.node!=node) continue;
        if(best<0 || std::abs(s.offset-caret.offset)<std::abs(layout.stops[best].offset-caret.offset)) best=k;
    }
    if(best<0) return;
    const MathCaretStop &s=layout.stops[best];
    const QPointF top=s.top+origin+QPointF(isMathHole(tree,node)?2:0,0);
    painter.setPen(QPen(p.mathInk,1.5));
    painter.drawLine(top,top+QPointF(0,s.height));
}

void MathField::mousePressEvent(QMouseEvent *e)
{
    if(at<0 || e->button()!=Qt::LeftButton) { e->ignore(); return; }
    const int k=layout.stopAt(e->position()-origin);
    if(k>=0) {
        const MathCaretStop &s=layout.stops[k];
        caret=MathCaret{mathPath(tree,s.node),isMathHole(tree,s.node)?0:s.offset};
        syncEditor();
    }
    editor->setFocus(Qt::MouseFocusReason);
    e->accept();
}

void MathField::caretMovedTo(int column)
{
    // Several carets share a column (inside or after an exponent): keep ours.
    const int mine=std::clamp(columnFromCaret(tree,caret),0,end-begin);
    if(mine==column) return;
    caret=caretFromColumn(tree,column);
    update();
}

void MathField::syncEditor()
{
    editor->setCaretColumn(at,begin+std::clamp(columnFromCaret(tree,caret),0,end-begin));
    update();
}

void MathField::leave(bool right)
{
    const int line=at, column=right?end:begin;
    close();
    editor->fieldSkipLine=line; editor->fieldSkipColumn=column;
    editor->setCaretColumn(line,column);
}

// D-242 decision 2: print, apply as one edit for the span, re-parse from the
// editor's text and restore the caret by path. A draft with an empty slot
// stays in the field only.
void MathField::apply(const MathEditResult &r)
{
    if(!r.ok) return;
    if(!mathHoles(r.tree).isEmpty()) { tree=r.tree; caret=r.caret; rebuild(); syncEditor(); editor->viewport()->update(); return; }
    const QString old=editor->lineText(at).mid(begin,end-begin);
    if(r.text!=old) {
        const qsizetype start=editor->lineOffset(at);
        editor->fieldBusy=true;
        const bool done=editor->applyTextEdits({TextEdit{start+begin,start+end,r.text}});
        editor->fieldBusy=false;
        if(!done) return;
        end=begin+int(r.text.size());
    }
    tree=MathTree::parse(QStringView(editor->lineText(at)).mid(begin,end-begin));
    if(!tree.ok()) { close(); return; }
    caret=mathNodeAt(tree,r.caret.path)>=0 ? r.caret : caretFromColumn(tree,columnFromCaret(r.tree,r.caret));
    rebuild();
    editor->refreshMath();
    syncEditor();
}

bool MathField::handleKey(QKeyEvent *e)
{
    if(at<0) return false;
    const auto mods=e->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier|Qt::AltModifier|Qt::MetaModifier);
    const int key=e->key();
    // Ctrl+Z and Ctrl+Y are the editor's undo; the field then re-parses.
    const bool undo=mods==Qt::ControlModifier && key==Qt::Key_Z;
    const bool redo=(mods==Qt::ControlModifier && key==Qt::Key_Y) || (mods==(Qt::ControlModifier|Qt::ShiftModifier) && key==Qt::Key_Z);
    if(undo || redo) {
        editor->fieldBusy=true;
        if(undo) editor->undo(); else editor->redo();
        editor->fieldBusy=false;
        close();
        editor->refreshMath();
        editor->queueMathSync();
        return true;
    }
    if(mods==Qt::NoModifier) {
        switch(key) {
        case Qt::Key_Escape: rawText(); return true;
        case Qt::Key_Tab: leave(true); return true;
        case Qt::Key_Left: case Qt::Key_Right: {
            const int dx=key==Qt::Key_Right?1:-1;
            const MathCaret c=mathMove(tree,caret,dx,0);
            if(c.path==caret.path && c.offset==caret.offset) { leave(dx>0); return true; }
            caret=c; syncEditor();
            return true;
        }
        case Qt::Key_Up: case Qt::Key_Down: {
            const MathCaret c=mathMove(tree,caret,0,key==Qt::Key_Down?1:-1);
            if(c.path==caret.path && c.offset==caret.offset) return false;   // the editor moves a line
            caret=c; syncEditor();
            return true;
        }
        case Qt::Key_Backspace: apply(mathBackspace(tree,caret)); return true;
        default: break;
        }
    }
    const bool command=(mods&Qt::MetaModifier) || ((mods&Qt::ControlModifier) && !(mods&Qt::AltModifier));
    const QString text=e->text();
    if(command || text.isEmpty() || !text.at(0).isPrint()) return false;
    // At the span's edges a key the structure cannot take (a space, `,`, `;`,
    // a `//` comment) is the editor's (mathKeyAction); inside, it changes nothing.
    switch(mathKeyAction(tree,caret,text)) {
    case MathKey::Edit: apply(mathInsert(tree,caret,text)); return true;
    case MathKey::Ignore: return true;
    case MathKey::Editor: giveWay(); return false;
    }
    return true;
}

// Closes so the editor inserts the key. A draft with an empty slot is never
// written (card rule): it is dropped as leave() drops it, and the caret goes
// to the same place in the committed text (the span's begin, the only edge a
// draft has).
void MathField::giveWay()
{
    const int line=at;
    const int column=mathHoles(tree).isEmpty() ? begin+std::clamp(columnFromCaret(tree,caret),0,end-begin) : begin;
    close();
    editor->setCaretColumn(line,column);
}

}
