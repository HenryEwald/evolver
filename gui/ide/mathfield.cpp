// Editor math view Task 7: see mathfield.h. Keys follow the plan's
// "Equation tools" section (Desmos): arrows move through the structure, `/`
// and `^` make structure, Backspace deletes structurally, Tab or right arrow
// at the end leaves the field, Esc returns to raw text for the line.
#include "ide/mathfield.h"
#include "ide/feeditor.h"
#include "ide/festylerpalette.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>

#include <algorithm>
#include <cmath>

namespace Ide {

MathField::MathField(FeEditor *e) : QWidget(e->viewport()), editor(e)
{
    setObjectName("ideMathField");
    setCursor(Qt::IBeamCursor);
    setFocusPolicy(Qt::NoFocus);           // keys reach it through the editor
    hide();
}

void MathField::open(int line,int b,int e,const MathTree &t,const MathCaret &c)
{
    at=line; begin=b; end=e; tree=t; caret=c;
    rebuild();
    syncEditor();
    editor->viewport()->update();
}

void MathField::close()
{
    if(at<0) return;
    at=-1; tree=MathTree(); shown=MathTree(); layout=MathLayout();
    hide();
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
        case Qt::Key_Escape: {
            const int line=at, column=begin+std::clamp(columnFromCaret(tree,caret),0,end-begin);
            close();
            editor->fieldSuppressLine=line;
            editor->setCaretColumn(line,column);
            return true;
        }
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
    // a `//` comment) is the editor's: the field gives way and the key types raw.
    const int column=columnFromCaret(tree,caret);
    const MathNode &root=tree.nodes[tree.root];
    const bool edge=column<=root.begin || column>=root.end;
    if(text.trimmed().isEmpty()) {
        if(!edge) return true;            // inside the expression a space changes nothing
        giveWay(); return false;
    }
    const MathEditResult r=mathInsert(tree,caret,text);
    if(!r.ok && edge) { giveWay(); return false; }
    apply(r);
    return true;                           // a rejected key inside changes nothing
}

// Writes a pending draft as typed (the user's own keys) and closes, so the
// editor inserts the next key at the same place.
void MathField::giveWay()
{
    const int line=at;
    const QString draft=tree.print(), old=editor->lineText(at).mid(begin,end-begin);
    const int column=begin+columnFromCaret(tree,caret);
    if(draft!=old) {
        const qsizetype start=editor->lineOffset(at);
        editor->fieldBusy=true;
        editor->applyTextEdits({TextEdit{start+begin,start+end,draft}});
        editor->fieldBusy=false;
    }
    close();
    editor->setCaretColumn(line,column);
}

}
