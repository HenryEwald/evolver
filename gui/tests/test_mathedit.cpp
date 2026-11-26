// Editor math view Task 7: structured editing (D-242).
#include "unit.h"
#include "ide/mathedit.h"
#include "ide/mathlayout.h"

#include <QStringList>

using namespace Ide;

namespace {
// Types keys into a field: "\x1b>" is right, "\x1b<" left, "\b" Backspace.
struct Field {
    MathTree tree; MathCaret caret; bool failed=false;
    explicit Field(const QString &text,const QVector<int> &holes={})
    {
        tree=mathDraft(text,holes);
        caret=caretFromColumn(tree,int(text.size()));
    }
    void key(const QString &k)
    {
        if(k==u"\x1b>" || k==u"\x1b<") { caret=mathMove(tree,caret,k==u"\x1b>" ? 1 : -1,0); return; }
        const MathEditResult r=k==u"\b" ? mathBackspace(tree,caret) : mathInsert(tree,caret,k);
        if(!r.ok) { failed=true; return; }
        tree=r.tree; caret=r.caret;
        failed=failed || r.text!=tree.print();
    }
    void keys(const QStringList &list) { for(const QString &k:list) key(k); }
    QString text() const { return tree.print(); }
};
}

UNIT_SUITE(mathedit)
{
    u.suite="mathedit";
    {
        Field f(QString(),{0});
        u.check(f.tree.ok() && f.text().isEmpty() && mathHoles(f.tree)==QVector<int>{0}, "an empty field is one empty slot");
        f.keys({"x","^","2","\x1b>","+","1"});
        u.check(!f.failed && f.text()==u"x^2+1", "x ^ 2 right + 1 gives x^2+1: "+f.text());
        u.check(mathHoles(f.tree).isEmpty(), "x^2+1 has no empty slot");
    }
    {
        Field f(QString(),{0});
        f.keys({"x","^"});
        u.check(!f.failed && f.text()==u"x^" && mathHoles(f.tree)==QVector<int>{2} &&
                isMathHole(f.tree,mathNodeAt(f.tree,f.caret.path)), "^ opens an empty exponent with the caret in it");
        f.keys({"2","+","1"});
        u.check(!f.failed && f.text()==u"x^(2+1)", "typing + inside the exponent keeps it in the exponent: "+f.text());
    }
    {
        Field f(QString(),{0});
        f.keys({"1","/","2"});
        u.check(!f.failed && f.text()==u"1/2", "1 / 2 gives 1/2: "+f.text());
        const int frac=mathNodeAt(f.tree,{});
        u.check(frac>=0 && f.tree.nodes[frac].text==u"/", "1/2 is a fraction");
        f.key("\x1b>");
        f.key("\b");
        u.check(!f.failed && f.text()==u"1", "Backspace into a fraction removes it and keeps its numerator: "+f.text());
    }
    {
        Field f(QStringLiteral("a+b"));
        f.keys({"/","\b"});
        u.check(!f.failed && f.text()==u"a+b", "Backspace in an empty denominator removes the fraction: "+f.text());
        f.keys({"/","c"});
        u.check(!f.failed && f.text()==u"a+b/c", "/ takes the previous operand as numerator: "+f.text());
    }
    {
        Field f(QStringLiteral("sqrt"));
        f.keys({"(","x",")","+","1"});
        u.check(!f.failed && f.text()==u"sqrt(x)+1", "sqrt then ( makes a radical, ) leaves it: "+f.text());
        const int root=mathNodeAt(f.tree,{0});
        u.check(root>=0 && f.tree.nodes[root].kind==MathNode::Kind::Call, "sqrt(x) is a call node");
    }
    {
        Field f(QStringLiteral("x^2"));
        f.key("\x1b>");
        f.key("3");
        u.check(f.failed && f.text()==u"x^2", "a digit after x^2 does not merge into the exponent");
    }
    {
        Field f(QStringLiteral("a-"),{2});
        f.key("-");
        f.key("c");
        u.check(!f.failed && f.text()==u"a- -c" && MathTree::parse(f.text()).ok(), "a sign after a sign never forms --: "+f.text());
    }

    for(const QString &s:QStringList{"a+b","2+3"}) {
        // Backspace before the right operand never joins the operands.
        const MathTree t=MathTree::parse(s);
        const MathEditResult r=mathBackspace(t,caretFromColumn(t,2));
        u.check(r.ok && r.text==s && columnFromCaret(r.tree,r.caret)==1,
                "Backspace at the start of the right operand of "+s+" moves to the left operand: "+r.text);
        const MathEditResult e=mathBackspace(r.tree,r.caret);
        u.check(e.ok && e.text==s.mid(1), "then Backspace deletes the left operand: "+e.text);
    }

    // Caret column round trip for every layout stop.
    QFont font(QStringLiteral("Consolas")); font.setPixelSize(20);
    const QStringList samples{"x^2+1","1/2","sqrt(x^2+y^2)","abs(-x)","(a^b)^c","z > 0 ? 1/z : 0","atan2(y, x)",
        "x1 <= alpha2","-(a+b)*c","pi*r^2/4"};
    for(const QString &s:samples) {
        const MathTree t=MathTree::parse(s);
        const MathLayout l=MathLayout::build(t,font);
        bool trip=t.ok() && !l.stops.isEmpty();
        for(const MathCaretStop &stop:l.stops) {
            const MathCaret c{mathPath(t,stop.node),stop.offset};
            const int column=columnFromCaret(t,c);
            trip=trip && mathNodeAt(t,c.path)==stop.node && columnFromCaret(t,caretFromColumn(t,column))==column;
        }
        u.check(trip, "caret column round trip for every stop of "+s);
        // Moving through every caret and back changes no byte.
        MathCaret c=caretFromColumn(t,0);
        for(int k=0;k<200;++k) c=mathMove(t,c,1,0);
        u.check(columnFromCaret(t,c)==int(s.size()) && t.print()==s, "moving right reaches the end of "+s);
        u.check(mathDraft(s,{}).print()==s, "an untouched tree prints its source: "+s);
    }
    {
        const MathTree d=mathDraft(u"x + ",{4});
        u.check(d.ok() && d.print()==u"x + " && mathHoles(d)==QVector<int>{4}, "a draft prints its text with the slot empty");
        const MathCaret up=mathMove(MathTree::parse(u"a/b"),caretFromColumn(MathTree::parse(u"a/b"),3),0,-1);
        u.check(columnFromCaret(MathTree::parse(u"a/b"),up)==1, "up from the denominator goes to the numerator");
    }
}
