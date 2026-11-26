// Editor math view Task 4: layout boxes, caret stops and painting (D-242).
#include "unit.h"
#include "ide/mathlayout.h"

#include <QImage>
#include <QPainter>

#include <cmath>

using namespace Ide;

namespace {
QFont mathFont()
{
    QFont f(QStringLiteral("Consolas"));
    f.setPixelSize(20);
    return f;
}
int findNode(const MathTree &t,MathNode::Kind kind,const QString &text)
{
    for(int i=0;i<t.nodes.size();++i) if(t.nodes[i].kind==kind && t.nodes[i].text==text) return i;
    return -1;
}
const MathBox *nodeBox(const MathLayout &l,int node,MathBox::Part part=MathBox::Part::Node)
{
    for(const MathBox &b:l.boxes) if(b.node==node && b.part==part) return &b;
    return nullptr;
}
}

UNIT_SUITE(mathlayout)
{
    u.suite="mathlayout";
    const QFont font=mathFont();

    {
        const MathTree t=MathTree::parse(u"a/b");
        const MathLayout l=MathLayout::build(t,font);
        const MathBox *num=nodeBox(l,findNode(t,MathNode::Kind::Name,"a"));
        u.check(t.ok() && num && l.ascent+l.descent>num->rect.height()+1, "a fraction is taller than its numerator");
        bool rule=false;
        for(const MathInk &k:l.inks) if(k.kind==MathInk::Kind::Rule && qFuzzyCompare(k.rect.height(),1.0)) rule=true;
        u.check(rule, "a fraction has a 1 px rule");
        u.check(num && num->rect.bottom()<0, "the numerator sits above the baseline");
    }
    {
        const MathLayout a=MathLayout::build(MathTree::parse(u"x^2"),font);
        const MathLayout b=MathLayout::build(MathTree::parse(u"x^(2+y)"),font);
        u.check(a.width>0 && a.width<b.width, "x^2 is narrower than x^(2+y)");
        const MathLayout x=MathLayout::build(MathTree::parse(u"x"),font);
        u.check(a.ascent>x.ascent, "a superscript raises the ascent");
    }
    {
        const MathTree t=MathTree::parse(u"(a^b)^c");
        const MathLayout l=MathLayout::build(t,font);
        int group=-1;
        for(int i=0;i<t.nodes.size();++i) if(t.nodes[i].kind==MathNode::Kind::Group) group=i;
        u.check(group>=0 && nodeBox(l,group,MathBox::Part::Open) && nodeBox(l,group,MathBox::Part::Close),
                "(a^b)^c has paren boxes");
    }
    {
        const MathTree t=MathTree::parse(u"x1");
        const MathLayout l=MathLayout::build(t,font);
        const MathLayout x=MathLayout::build(MathTree::parse(u"x"),font);
        u.check(l.descent>x.descent && l.stops.size()==3, "x1 has a subscript digit and three caret stops");
    }

    const QStringList samples{"x^2+y","(a^b)^c","a/b","sqrt(x^2+y^2)","abs(-x)","exp(2*x)","pi*r^2",
        "x1 <= alpha2","z > 0 ? 1/z : 0","atan2(y,x)","-(a+b)*c"};
    for(const QString &s:samples) {
        const MathTree t=MathTree::parse(s);
        if(!t.ok()) { u.check(false, "parses "+s); continue; }
        const MathLayout l=MathLayout::build(t,font);
        bool leaves=true;
        for(int i=0;i<t.nodes.size();++i) {
            const MathNode::Kind k=t.nodes[i].kind;
            if(k!=MathNode::Kind::Number && k!=MathNode::Kind::Name) continue;
            bool any=false;
            for(const MathCaretStop &c:l.stops) if(c.node==i) any=true;
            leaves=leaves && any;
        }
        u.check(leaves, "every leaf node of "+s+" has a caret stop");
        // Coinciding stops are all kept, so compare the point reached, not the index.
        bool own=true;
        for(int k=0;k<l.stops.size();++k) {
            const int j=l.stopAt(l.stops[k].top);
            own=own && j>=0 && std::fabs(l.stops[j].top.x()-l.stops[k].top.x())<1e-6 &&
                std::fabs(l.stops[j].top.y()-l.stops[k].top.y())<1e-6;
        }
        u.check(own && !l.stops.isEmpty(), "stopAt of each stop's own point reaches that point in "+s);
        bool edges=true;
        for(int i=0;i<t.nodes.size();++i) {
            const MathNode::Kind k=t.nodes[i].kind;
            if(k==MathNode::Kind::Number || k==MathNode::Kind::Name) continue;
            bool zero=false, one=false;
            for(const MathCaretStop &c:l.stops) if(c.node==i) { zero=zero || c.offset==0; one=one || c.offset==1; }
            edges=edges && zero && one;
        }
        u.check(edges, "every non-leaf node of "+s+" keeps stops 0 and 1");

        QImage image(int(l.width)+8,int(l.ascent+l.descent)+8,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        {
            QPainter p(&image);
            l.paint(p,QPointF(4,4+l.ascent),Qt::black,Qt::gray);
        }
        bool inked=false;
        for(int y=0;y<image.height() && !inked;++y)
            for(int x=0;x<image.width() && !inked;++x) inked=image.pixel(x,y)!=qRgb(255,255,255);
        u.check(inked, "painting "+s+" puts ink on a QImage");
    }

    {
        const MathTree t=MathTree::parse(u"x^2+y");
        const MathLayout l=MathLayout::build(t,font);
        const int y=findNode(t,MathNode::Kind::Name,"y");
        const MathBox *b=nodeBox(l,y);
        u.check(b && l.sourceColumnAt(QPointF(b->rect.left()+1,b->rect.center().y()),t)==4,
                "sourceColumnAt maps the y in x^2+y to column 4");
        u.check(b && l.sourceColumnAt(QPointF(b->rect.right()-1,b->rect.center().y()),t)==5,
                "sourceColumnAt maps the right half of y to column 5");
    }
    {
        // Piecewise: a click past the right edge is after b (column 18), even
        // when the condition row is the widest.
        const MathTree t=MathTree::parse(u"zzzzzzzzzz ? a : b");
        const MathLayout l=MathLayout::build(t,font);
        const int c=l.sourceColumnAt(QPointF(l.width+2,-l.ascent/2),t);
        u.check(c==18, QString("the piecewise right edge maps after b (%1)").arg(c));
        int ops=0;
        for(const MathBox &b:l.boxes) if(b.node==t.root && b.part==MathBox::Part::Operator) ++ops;
        u.check(ops==2, "piecewise \"if\" and \"otherwise\" both have operator boxes");
    }
    {
        const MathTree t=MathTree::parse(u"atan2(y,x)");
        const MathLayout l=MathLayout::build(t,font);
        int ops=0;
        for(const MathBox &b:l.boxes) if(b.node==t.root && b.part==MathBox::Part::Operator) ++ops;
        u.check(ops==2, "a call has operator boxes for its name and its comma");
        const MathLayout a=MathLayout::build(MathTree::parse(u"not x"),font), b=MathLayout::build(MathTree::parse(u"!x"),font);
        u.check(a.width>b.width+1, "not x keeps a gap after not");
    }
    u.check(MathLayout::build(MathTree::parse(u"x["),font).stops.isEmpty(), "an unsupported tree lays out empty");
}
