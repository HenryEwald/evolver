// Editor math view Task 4: lay out and paint one expression (D-242). The
// display follows the plan's "Display rules" table; nothing is evaluated
// (IDE-2), and every source column stays reachable through caret stops.
#include "ide/mathlayout.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <limits>

namespace Ide {

namespace {

using Kind=MathNode::Kind;
using Part=MathBox::Part;

// A laid-out piece with its own baseline origin at (0,0).
struct Frag {
    qreal w=0, asc=0, desc=0;
    QVector<MathBox> boxes;
    QVector<MathCaretStop> stops;
    QVector<MathInk> inks;

    // Every stop is kept, also one that coincides with a child's: a compound
    // node always has its 0 and 1 stops. Children come first, so on a tie
    // stopAt() keeps the innermost one.
    void addStop(const MathCaretStop &s) { stops<<s; }
    void append(const Frag &f,qreal dx,qreal dy)
    {
        const QPointF d(dx,dy);
        for(MathBox b:f.boxes) { b.rect.translate(d); b.baseline+=dy; boxes<<b; }
        for(MathCaretStop s:f.stops) { s.top+=d; addStop(s); }
        for(MathInk k:f.inks) {
            k.at+=d; k.rect.translate(d); k.path.translate(d);
            inks<<k;
        }
    }
    QRectF rect() const { return QRectF(0,-asc,w,asc+desc); }
};

// Plan display rules: identifier names only, never inside a longer name.
QString greek(const QString &name)
{
    static const QStringList names{"alpha","beta","gamma","delta","epsilon","zeta","eta","theta","iota","kappa",
        "lambda","mu","nu","xi","omicron","pi","rho","sigma","tau","upsilon","phi","chi","psi","omega"};
    const int k=int(names.indexOf(name));
    if(k<0) return {};
    // U+03C2 (final sigma) sits between rho and sigma.
    return QString(QChar(char16_t(0x03B1+k+(k>=17?1:0))));
}

QString relationGlyph(const QString &op)
{
    if(op==u"<=") return QString(QChar(0x2264));
    if(op==u">=") return QString(QChar(0x2265));
    if(op==u"!=") return QString(QChar(0x2260));
    if(op==u"==") return QStringLiteral("=");
    return op;
}

QString operatorGlyph(const QString &op)
{
    if(op==u"-") return QString(QChar(0x2212));
    if(op==u"*") return QString(QChar(0x00B7));
    return op;
}

class Builder {
public:
    Builder(const MathTree &t,const QFont &base): tree(t), base(base) {}

    Frag lay(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        Frag f;
        switch(n.kind) {
        case Kind::Number: f=number(i,level); break;
        case Kind::Name: f=name(i,level); break;
        case Kind::Unary: f=unary(i,level); break;
        case Kind::Binary:
            if(n.children.size()==2 && n.text==u"/") f=fraction(i,level);
            else if(n.children.size()==2 && (n.text==u"^" || n.text==u"**")) f=power(i,level);
            else f=infix(i,level,operatorGlyph(n.text),false);
            break;
        case Kind::Relation: f=infix(i,level,relationGlyph(n.text),true); break;
        case Kind::Conditional: f=n.children.size()==3 ? piecewise(i,level) : infix(i,level,"?",true); break;
        case Kind::Group: f=group(i,level); break;
        case Kind::Call:
            if(n.children.size()==1 && n.text==u"sqrt") f=radical(i,level);
            else if(n.children.size()==1 && n.text==u"abs") f=bars(i,level);
            else f=call(i,level);
            break;
        }
        if(n.kind!=Kind::Number && n.kind!=Kind::Name) {
            f.addStop({QPointF(0,-f.asc),f.asc+f.desc,i,0});
            f.addStop({QPointF(f.w,-f.asc),f.asc+f.desc,i,1});
        }
        f.boxes<<MathBox{f.rect(),i,0,Part::Node};
        return f;
    }

private:
    const MathTree &tree;
    QFont base;

    // Scripts are 0.7 of the base, and 0.7 again below that (D-242 card).
    QFont font(int level,bool italic) const
    {
        QFont f=base;
        const qreal s=level<=0 ? 1.0 : level==1 ? 0.7 : 0.49;
        if(s!=1.0) {
            if(f.pointSizeF()>0) f.setPointSizeF(f.pointSizeF()*s);
            else if(f.pixelSize()>0) f.setPixelSize(std::max(1,int(std::lround(f.pixelSize()*s))));
        }
        f.setItalic(italic);
        return f;
    }
    static qreal unit(const QFont &f) { return QFontMetricsF(f).height(); }
    static qreal axis(const QFont &f) { return -QFontMetricsF(f).xHeight()/2; }   // math axis, y of the rule
    static qreal pen(const QFont &f) { return std::max<qreal>(1.0,unit(f)*0.06); }

    static Frag text(const QString &s,const QFont &f,bool faint=false)
    {
        const QFontMetricsF m(f);
        Frag r;
        r.w=m.horizontalAdvance(s); r.asc=m.ascent(); r.desc=m.descent();
        MathInk k; k.kind=MathInk::Kind::Text; k.text=s; k.font=f; k.faint=faint;
        r.inks<<k;
        return r;
    }
    static void addOperatorBox(Frag &f,const Frag &op,qreal x,int node)
    {
        f.boxes<<MathBox{QRectF(x,-op.asc,op.w,op.asc+op.desc),node,0,Part::Operator};
    }

    Frag number(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        const QFont fn=font(level,false);
        Frag f=text(n.text,fn);
        const QFontMetricsF m(fn);
        for(int k=0;k<=n.text.size();++k)
            f.addStop({QPointF(m.horizontalAdvance(n.text.left(k)),-f.asc),f.asc+f.desc,i,k});
        return f;
    }

    // Identifiers are italic; a trailing digit run becomes a subscript (x1 -> x with 1 below).
    Frag name(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        int split=n.text.size();
        while(split>0 && n.text[split-1].isDigit()) --split;
        QString head=n.text.left(split), digits=n.text.mid(split);
        QString shown=greek(head);
        const bool isGreek=!shown.isEmpty();
        if(digits.isEmpty() || split==0 || (head.size()>1 && !isGreek)) { head=n.text; digits.clear(); shown=greek(head); }
        const bool headGreek=!shown.isEmpty();
        if(!headGreek) shown=head;

        const QFont fn=font(level,true);
        const QFontMetricsF m(fn);
        Frag f=text(shown,fn);
        QVector<MathCaretStop> stops;
        const qreal h0=f.asc;
        if(headGreek) {
            stops<<MathCaretStop{QPointF(0,0),0,i,0}<<MathCaretStop{QPointF(f.w,0),0,i,int(head.size())};
        } else {
            for(int k=0;k<=head.size();++k) stops<<MathCaretStop{QPointF(m.horizontalAdvance(head.left(k)),0),0,i,k};
        }
        if(!digits.isEmpty()) {
            const QFont fs=font(level+1,false);
            const QFontMetricsF ms(fs);
            const qreal x=f.w+unit(fn)*0.04, drop=unit(fn)*0.2;
            Frag s=text(digits,fs);
            f.append(s,x,drop);
            f.w=x+s.w;
            f.desc=std::max(f.desc,drop+s.desc);
            for(int k=1;k<=digits.size();++k)
                stops<<MathCaretStop{QPointF(x+ms.horizontalAdvance(digits.left(k)),0),0,i,int(head.size())+k};
        }
        for(MathCaretStop s:stops) { s.top.setY(-h0); s.height=h0+f.desc; f.addStop(s); }
        return f;
    }

    Frag unary(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        const QFont fn=font(level,false);
        // A word operator (not) keeps a gap before its operand.
        const QString glyph=n.text==u"!" ? QStringLiteral("!") : n.text.at(0).isLetter() ? n.text+QStringLiteral(" ")
                                                                                          : operatorGlyph(n.text);
        const Frag op=text(glyph,fn);
        Frag f;
        f.append(op,0,0); addOperatorBox(f,op,0,i);
        f.w=op.w; f.asc=op.asc; f.desc=op.desc;
        for(int c:n.children) {
            const Frag a=lay(c,level);
            f.append(a,f.w,0);
            f.w+=a.w; f.asc=std::max(f.asc,a.asc); f.desc=std::max(f.desc,a.desc);
        }
        return f;
    }

    // Children joined by an operator; `2*x` is juxtaposed (plan display rules).
    Frag infix(int i,int level,const QString &glyph,bool wide)
    {
        const MathNode &n=tree.nodes[i];
        const QFont fn=font(level,false);
        const qreal gap=unit(fn)*(level>0 ? 0.08 : wide ? 0.28 : 0.2);
        const bool juxtapose=n.kind==Kind::Binary && n.text==u"*" && n.children.size()==2 &&
            tree.nodes[n.children[0]].kind==Kind::Number && tree.nodes[n.children[1]].kind==Kind::Name;
        Frag f;
        for(int k=0;k<n.children.size();++k) {
            if(k>0) {
                if(juxtapose) {
                    f.w+=unit(fn)*0.05;
                } else {
                    const Frag op=text(glyph,fn);
                    f.w+=gap;
                    f.append(op,f.w,0); addOperatorBox(f,op,f.w,i);
                    f.w+=op.w+gap; f.asc=std::max(f.asc,op.asc); f.desc=std::max(f.desc,op.desc);
                }
            }
            const Frag a=lay(n.children[k],level);
            f.append(a,f.w,0);
            f.w+=a.w; f.asc=std::max(f.asc,a.asc); f.desc=std::max(f.desc,a.desc);
        }
        return f;
    }

    // Stacked fraction with a 1 px rule at the math axis.
    Frag fraction(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        const QFont fn=font(level,false);
        const Frag a=lay(n.children[0],level), b=lay(n.children[1],level);
        const qreal u=unit(fn), pad=u*0.08, gap=std::max<qreal>(1.5,u*0.1), y=axis(fn);
        Frag f;
        f.w=std::max(a.w,b.w)+2*pad;
        const qreal ya=y-0.5-gap-a.desc, yb=y+0.5+gap+b.asc;
        f.append(a,(f.w-a.w)/2,ya);
        f.append(b,(f.w-b.w)/2,yb);
        MathInk rule; rule.kind=MathInk::Kind::Rule; rule.rect=QRectF(pad/2,y-0.5,f.w-pad,1.0);
        f.inks<<rule;
        f.boxes<<MathBox{rule.rect,i,0,Part::Operator};
        f.asc=a.asc-ya; f.desc=yb+b.desc;
        return f;
    }

    Frag power(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        const QFont fn=font(level,false);
        const Frag b=lay(n.children[0],level), s=lay(n.children[1],level+1);
        const qreal u=unit(fn), shift=std::max(u*0.38,b.asc-s.asc*0.75), x=b.w+u*0.05;
        Frag f;
        f.append(b,0,0);
        f.append(s,x,-shift);
        f.w=x+s.w; f.asc=std::max(b.asc,shift+s.asc); f.desc=std::max(b.desc,s.desc-shift);
        return f;
    }

    // Parentheses sized to the content, as stroked curves.
    Frag wrap(const Frag &c,int level,int node)
    {
        const QFont fn=font(level,false);
        const QFontMetricsF m(fn);
        const qreal top=-std::max(c.asc,m.ascent()), bot=std::max(c.desc,m.descent()), h=bot-top, mid=(top+bot)/2;
        const qreal pw=unit(fn)*0.3+h*0.04, p=pen(fn);
        Frag f;
        MathInk open; open.kind=MathInk::Kind::Path; open.pen=p;
        open.path.moveTo(pw*0.85,top+p); open.path.quadTo(-pw*0.45,mid,pw*0.85,bot-p);
        f.inks<<open;
        f.boxes<<MathBox{QRectF(0,top,pw,h),node,0,Part::Open};
        f.append(c,pw,0);
        const qreal x=pw+c.w;
        MathInk close; close.kind=MathInk::Kind::Path; close.pen=p;
        close.path.moveTo(x+pw*0.15,top+p); close.path.quadTo(x+pw*1.45,mid,x+pw*0.15,bot-p);
        f.inks<<close;
        f.boxes<<MathBox{QRectF(x,top,pw,h),node,0,Part::Close};
        f.w=x+pw; f.asc=-top; f.desc=bot;
        return f;
    }

    Frag group(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        Frag c;
        if(!n.children.isEmpty()) c=lay(n.children[0],level);
        return wrap(c,level,i);
    }

    // Upright function name, then parentheses (exp stays exp(a), plan display rules).
    Frag call(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        const QFont fn=font(level,false);
        const Frag name=text(n.text,fn);
        Frag args;
        args.asc=QFontMetricsF(fn).ascent(); args.desc=QFontMetricsF(fn).descent();
        for(int k=0;k<n.children.size();++k) {
            if(k>0) {
                const Frag comma=text(QStringLiteral(", "),fn,true);
                args.append(comma,args.w,0); addOperatorBox(args,comma,args.w,i); args.w+=comma.w;
            }
            const Frag a=lay(n.children[k],level);
            args.append(a,args.w,0);
            args.w+=a.w; args.asc=std::max(args.asc,a.asc); args.desc=std::max(args.desc,a.desc);
        }
        const Frag w=wrap(args,level,i);
        Frag f;
        f.append(name,0,0); addOperatorBox(f,name,0,i);
        f.append(w,name.w,0);
        f.w=name.w+w.w; f.asc=std::max(name.asc,w.asc); f.desc=std::max(name.desc,w.desc);
        return f;
    }

    Frag radical(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        const QFont fn=font(level,false);
        const Frag c=lay(n.children[0],level);
        const qreal u=unit(fn), p=pen(fn), pad=u*0.06, sw=u*0.5;
        const qreal top=-(c.asc+u*0.1), bot=c.desc, h=bot-top;
        Frag f;
        MathInk sign; sign.kind=MathInk::Kind::Path; sign.pen=p;
        sign.path.moveTo(0,bot-h*0.42);
        sign.path.lineTo(sw*0.22,bot-h*0.5);
        sign.path.lineTo(sw*0.55,bot);
        sign.path.lineTo(sw,top);
        sign.path.lineTo(sw+pad+c.w+pad,top);
        f.inks<<sign;
        f.boxes<<MathBox{QRectF(0,top,sw,h),i,0,Part::Operator};
        f.append(c,sw+pad,0);
        f.w=sw+pad+c.w+pad; f.asc=-top+p; f.desc=bot;
        return f;
    }

    Frag bars(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        const QFont fn=font(level,false);
        const QFontMetricsF m(fn);
        const Frag c=lay(n.children[0],level);
        const qreal u=unit(fn), p=pen(fn), pad=u*0.12;
        const qreal top=-std::max(c.asc,m.ascent()), bot=std::max(c.desc,m.descent());
        Frag f;
        MathInk left; left.kind=MathInk::Kind::Path; left.pen=p;
        left.path.moveTo(pad,top); left.path.lineTo(pad,bot);
        f.inks<<left;
        f.boxes<<MathBox{QRectF(0,top,2*pad,bot-top),i,0,Part::Open};
        f.append(c,2*pad,0);
        const qreal x=2*pad+c.w;
        MathInk right; right.kind=MathInk::Kind::Path; right.pen=p;
        right.path.moveTo(x+pad,top); right.path.lineTo(x+pad,bot);
        f.inks<<right;
        f.boxes<<MathBox{QRectF(x,top,2*pad,bot-top),i,0,Part::Close};
        f.w=x+2*pad; f.asc=-top; f.desc=bot;
        return f;
    }

    // c ? a : b as a brace with two rows: "a if c" and "b otherwise".
    Frag piecewise(int i,int level)
    {
        const MathNode &n=tree.nodes[i];
        const QFont fn=font(level,false);
        const qreal u=unit(fn), p=pen(fn), quad=u*0.8, bw=u*0.45, x0=bw+u*0.15;
        const Frag cond=lay(n.children[0],level), a=lay(n.children[1],level), b=lay(n.children[2],level);
        const Frag ifWord=text(QStringLiteral("if "),fn,true), otherwise=text(QStringLiteral("otherwise"),fn,true);
        const qreal r1a=std::max({a.asc,ifWord.asc,cond.asc}), r1d=std::max({a.desc,ifWord.desc,cond.desc});
        const qreal r2a=std::max(b.asc,otherwise.asc), r2d=std::max(b.desc,otherwise.desc);
        const qreal rowGap=u*0.25, h=r1a+r1d+rowGap+r2a+r2d;
        const qreal top=axis(fn)-h/2, bot=top+h, mid=(top+bot)/2;
        const qreal y1=top+r1a, y2=y1+r1d+rowGap+r2a, label=x0+std::max(a.w,b.w)+quad;
        Frag f;
        MathInk brace; brace.kind=MathInk::Kind::Path; brace.pen=p;
        QPainterPath &q=brace.path;
        q.moveTo(bw*0.9,top);
        q.quadTo(bw*0.5,top,bw*0.5,top+h*0.15);
        q.lineTo(bw*0.5,mid-h*0.1);
        q.quadTo(bw*0.5,mid,bw*0.1,mid);
        q.quadTo(bw*0.5,mid,bw*0.5,mid+h*0.1);
        q.lineTo(bw*0.5,bot-h*0.15);
        q.quadTo(bw*0.5,bot,bw*0.9,bot);
        f.inks<<brace;
        f.boxes<<MathBox{QRectF(0,top,bw,h),i,0,Part::Open};
        f.append(a,x0,y1);
        f.append(ifWord,label,y1); addOperatorBox(f,ifWord,label,i);
        f.boxes.last().rect.translate(0,y1);
        f.append(cond,label+ifWord.w,y1);
        f.append(b,x0,y2);
        f.append(otherwise,label,y2); addOperatorBox(f,otherwise,label,i);
        f.boxes.last().rect.translate(0,y2);
        f.w=std::max(label+ifWord.w+cond.w,label+otherwise.w);
        f.asc=-top; f.desc=bot;
        return f;
    }
};

bool isLeaf(Kind k) { return k==Kind::Number || k==Kind::Name; }

}

MathLayout MathLayout::build(const MathTree &tree,const QFont &base)
{
    MathLayout out;
    if(!tree.ok()) return out;
    Builder b(tree,base);
    const Frag f=b.lay(tree.root,0);
    out.boxes=f.boxes; out.stops=f.stops; out.inks=f.inks;
    out.width=f.w; out.ascent=f.asc; out.descent=f.desc;
    return out;
}

void MathLayout::paint(QPainter &painter,QPointF origin,const QColor &ink,const QColor &faint) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing,true);
    painter.setRenderHint(QPainter::TextAntialiasing,true);
    for(const MathInk &k:inks) {
        const QColor c=k.faint ? faint : ink;
        switch(k.kind) {
        case MathInk::Kind::Text:
            painter.setFont(k.font); painter.setPen(c);
            painter.drawText(origin+k.at,k.text);
            break;
        case MathInk::Kind::Path:
            painter.setPen(QPen(c,k.pen,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(k.path.translated(origin));
            break;
        case MathInk::Kind::Rule:
            painter.fillRect(k.rect.translated(origin),c);
            break;
        }
    }
    painter.restore();
}

int MathLayout::stopAt(QPointF point) const
{
    int best=-1;
    qreal bestDistance=std::numeric_limits<qreal>::max(), bestHeight=0;
    for(int k=0;k<stops.size();++k) {
        const MathCaretStop &s=stops[k];
        const qreal dx=point.x()-s.top.x();
        const qreal dy=point.y()<s.top.y() ? s.top.y()-point.y() : point.y()>s.top.y()+s.height ? point.y()-s.top.y()-s.height : 0;
        const qreal d=std::hypot(dx,dy);
        // Ties go to the tighter stop, so a leaf wins over the node around it.
        if(d<bestDistance-1e-9 || (std::fabs(d-bestDistance)<=1e-9 && s.height<bestHeight)) {
            best=k; bestDistance=d; bestHeight=s.height;
        }
    }
    return best;
}

int MathLayout::sourceColumnAt(QPointF point,const MathTree &tree) const
{
    // A click inside a leaf's box picks the nearest column of that leaf.
    for(const MathBox &b:boxes) {
        if(b.part!=Part::Node || b.node<0 || b.node>=tree.nodes.size() || !isLeaf(tree.nodes[b.node].kind) ||
           !b.rect.contains(point))
            continue;
        int best=-1; qreal bestDx=std::numeric_limits<qreal>::max();
        for(int k=0;k<stops.size();++k) {
            if(stops[k].node!=b.node) continue;
            const qreal dx=std::fabs(stops[k].top.x()-point.x());
            if(dx<bestDx) { bestDx=dx; best=k; }
        }
        if(best>=0) {
            const MathNode &n=tree.nodes[b.node];
            return std::min(n.begin+stops[best].offset,n.end);
        }
    }
    int k=stopAt(point);
    if(k<0 || stops[k].node<0 || stops[k].node>=tree.nodes.size()) return -1;
    // At a compound node's edge its own stop wins over a child stop at the
    // same x (the piecewise right edge is after b, not after the condition);
    // the outermost such node is the last one added.
    for(int j=0;j<stops.size();++j) {
        const MathCaretStop &s=stops[j];
        if(s.node<0 || s.node>=tree.nodes.size() || isLeaf(tree.nodes[s.node].kind)) continue;
        if(std::fabs(s.top.x()-stops[k].top.x())>=0.5) continue;
        if(point.y()<s.top.y() || point.y()>s.top.y()+s.height) continue;
        if(isLeaf(tree.nodes[stops[k].node].kind) || j>k) k=j;
    }
    const MathNode &n=tree.nodes[stops[k].node];
    if(isLeaf(n.kind)) return std::min(n.begin+stops[k].offset,n.end);
    return stops[k].offset==0 ? n.begin : n.end;
}

}
