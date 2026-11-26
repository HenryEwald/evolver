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
    void tool(MathTemplate::Kind kind,const QString &text={})
    {
        const MathEditResult r=mathInsertTemplate(tree,caret,MathTemplate{kind,text});
        if(!r.ok) { failed=true; return; }
        tree=r.tree; caret=r.caret;
        failed=failed || r.text!=tree.print();
    }
    bool inSlot() const { return isMathHole(tree,mathNodeAt(tree,caret.path)); }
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

    {
        // A draft with an empty slot never gives way at its end, so it is never
        // written: x ^ space, 1 / comma stay in the field.
        Field a(QString(),{0}); a.keys({"x","^"});
        u.check(mathKeyAction(a.tree,a.caret,u" ")==MathKey::Ignore, "x ^ then space stays in the field (no x^ written)");
        Field b(QString(),{0}); b.keys({"1","/"});
        u.check(mathKeyAction(b.tree,b.caret,u",")==MathKey::Ignore, "1 / then comma stays in the field (no 1/, written)");
        const MathCaret start=caretFromColumn(a.tree,0);
        u.check(mathKeyAction(a.tree,start,u",")==MathKey::Editor,
                "a comma at column 0 of the draft x^ goes to the editor (the field drops the draft)");
        bool never=true;
        for(const QString &d:QStringList{"x^","1/","sqrt()","a+","x^(2+)"}) {
            const MathTree t=mathDraft(d,{d.endsWith(u')') ? int(d.size())-1 : int(d.size())});
            never=never && t.ok();
            // Every caret of the draft but those at column 0 (inside "sqrt" there is none).
            MathCaret c=caretFromColumn(t,0);
            for(int step=0;step<40 && t.ok();++step) {
                c=mathMove(t,c,1,0);
                if(columnFromCaret(t,c)==0) continue;
                for(const QString &k:QStringList{" ",",",";","/"})
                    never=never && mathKeyAction(t,c,k)!=MathKey::Editor;
            }
        }
        u.check(never, "inside a draft with an empty slot no key gives way past column 0");
        // A slot at column 0 (Backspace at column 1 of x, x*1, x/2) is inside the field too.
        for(const QString &s:QStringList{"x","x*1","x/2"}) {
            const MathTree t=MathTree::parse(s);
            const MathEditResult r=mathBackspace(t,caretFromColumn(t,1));
            const bool inSlot=r.ok && mathHoles(r.tree)==QVector<int>{0} && isMathHole(r.tree,mathNodeAt(r.tree,r.caret.path));
            u.check(inSlot && r.text==s.mid(1), "Backspace at column 1 of "+s+" leaves a slot at column 0 with the caret in it: "+r.text);
            u.check(inSlot && mathKeyAction(r.tree,r.caret,u" ")==MathKey::Ignore &&
                    mathKeyAction(r.tree,r.caret,u",")==MathKey::Ignore,
                    "space and comma in the column-0 slot of "+s+" stay in the field");
        }
        const MathTree done=MathTree::parse(u"x^2");
        const MathCaret end=caretFromColumn(done,3);
        u.check(mathKeyAction(done,end,u" ")==MathKey::Editor && mathKeyAction(done,end,u",")==MathKey::Editor &&
                mathKeyAction(done,end,u"+")==MathKey::Edit, "after a finished x^2 space and comma type raw, + edits");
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
    // Task 8: equation tools are template insertions at the caret.
    {
        using K=MathTemplate::Kind;
        Field f(QString(),{0});
        f.tool(K::Fraction);
        u.check(!f.failed && f.text()==u"/" && mathHoles(f.tree)==(QVector<int>{0,1}) && f.inSlot() &&
                columnFromCaret(f.tree,f.caret)==0, "the fraction tool in an empty field opens two slots, caret in the numerator");
        f.keys({"1","\x1b>","2"});
        u.check(!f.failed && f.text()==u"1/2" && mathHoles(f.tree).isEmpty(), "fraction tool then 1 right 2 gives 1/2: "+f.text());
        Field g(QStringLiteral("a+b"));
        g.tool(K::Fraction); g.key("c");
        u.check(!g.failed && g.text()==u"a+b/c", "after an operand the fraction tool takes it as numerator: "+g.text());
        Field p(QStringLiteral("x"));
        p.tool(K::Power);
        u.check(!p.failed && p.text()==u"x^" && p.inSlot(), "the power tool after x opens an exponent: "+p.text());
        p.key("2");
        u.check(!p.failed && p.text()==u"x^2", "power tool then 2 gives x^2: "+p.text());

        Field s(QString(),{0});
        s.tool(K::Call,QStringLiteral("sqrt"));
        u.check(!s.failed && s.text()==u"sqrt()" && s.inSlot(), "the sqrt tool in an empty field opens its argument: "+s.text());
        s.keys({"x","^","2"});
        const int call=mathNodeAt(s.tree,{});
        u.check(!s.failed && s.text()==u"sqrt(x^2)" && call>=0 && s.tree.nodes[call].kind==MathNode::Kind::Call,
                "sqrt tool then x^2 gives the call sqrt(x^2): "+s.text());
        Field m(QStringLiteral("x"));
        m.tool(K::Call,QStringLiteral("abs")); m.key("y");
        u.check(!m.failed && m.text()==u"x*abs(y)", "a call tool after an operand is a product, not xabs: "+m.text());
        Field e(QStringLiteral("x^"),{2});
        e.tool(K::Call,QStringLiteral("abs")); e.key("y");
        u.check(!e.failed && e.text()==u"x^abs(y)", "a call tool in an empty exponent fills it: "+e.text());

        Field pi(QStringLiteral("2"));
        pi.tool(K::Symbol,QStringLiteral("pi"));
        u.check(!pi.failed && pi.text()==u"2*pi", "pi after 2 is 2*pi: "+pi.text());
        Field alpha(QString(),{0});
        alpha.tool(K::Symbol,QStringLiteral("alpha"));
        u.check(!alpha.failed && alpha.text()==u"alpha" && mathHoles(alpha.tree).isEmpty(), "a Greek letter fills an empty slot: "+alpha.text());
        Field mid(QStringLiteral("ab"));
        mid.caret=caretFromColumn(mid.tree,1);
        mid.tool(K::Symbol,QStringLiteral("pi"));
        u.check(mid.failed && mid.text()==u"ab", "a symbol never splits or joins a name (ab with the caret inside)");

        Field gr(QString(),{0});
        gr.tool(K::Group); gr.keys({"a","+","b"});
        u.check(!gr.failed && gr.text()==u"(a+b)", "the parentheses tool pairs with a slot inside: "+gr.text());
        Field rel(QStringLiteral("x"));
        rel.tool(K::Operator,QStringLiteral("<=")); rel.key("1");
        u.check(!rel.failed && rel.text()==u"x<=1", "a comparison tool is the operator typed: "+rel.text());

        Field c(QStringLiteral("x>0"));
        c.tool(K::Conditional);
        u.check(!c.failed && c.inSlot() && mathHoles(c.tree).size()==2, "the conditional tool takes x>0 as its condition: "+c.text());
        c.keys({"1","\x1b>","2"});
        const int cond=mathNodeAt(c.tree,{});
        u.check(!c.failed && c.text()==u"x>0 ? 1 : 2" && cond>=0 && c.tree.nodes[cond].kind==MathNode::Kind::Conditional,
                "conditional tool then 1 right 2 gives x>0 ? 1 : 2: "+c.text());
        Field chain(QStringLiteral("x+1"));
        chain.caret=caretFromColumn(chain.tree,1);
        chain.tool(K::Conditional);
        u.check(!chain.failed && chain.text()==u"x+1 ?  : " && chain.inSlot() && columnFromCaret(chain.tree,chain.caret)==6,
                "mid-chain the conditional takes the whole slot as condition: "+chain.text());
        chain.keys({"a","\x1b>","b"});
        u.check(!chain.failed && chain.text()==u"x+1 ? a : b", "then a right b gives x+1 ? a : b: "+chain.text());
        // Task 9: a slot that is a conditional gets no second conditional at its end.
        Field nest(QStringLiteral("x ? 1 : 2"));
        nest.caret=caretFromColumn(nest.tree,1);
        nest.tool(K::Conditional);
        u.check(nest.failed && nest.text()==u"x ? 1 : 2", "the conditional tool after x in x ? 1 : 2 is refused, never nested at the end: "+nest.text());
        Field ce(QString(),{0});
        ce.tool(K::Conditional);
        u.check(!ce.failed && mathHoles(ce.tree).size()==3 && columnFromCaret(ce.tree,ce.caret)==0 && ce.inSlot(),
                "the conditional tool in an empty field opens three slots, caret in the condition");

        // A draft from a tool keeps an empty slot, so the field never writes it.
        bool drafts=true;
        for(const MathTemplate &t:QVector<MathTemplate>{{K::Fraction,{}},{K::Call,QStringLiteral("sin")},{K::Group,{}},{K::Conditional,{}}}) {
            const MathTree x=MathTree::parse(u"x");
            const MathEditResult r=mathInsertTemplate(x,caretFromColumn(x,1),t);
            drafts=drafts && r.ok && !mathHoles(r.tree).isEmpty();
        }
        u.check(drafts, "every slot-opening tool leaves a draft with an empty slot");
        const MathTree none=MathTree::parse(u"x");
        u.check(!mathInsertTemplate(none,caretFromColumn(none,1),MathTemplate{K::Call,{}}).ok &&
                !mathInsertTemplate(none,caretFromColumn(none,1),MathTemplate{K::Operator,{}}).ok, "a tool without its name does nothing");
    }
    {
        const MathTree d=mathDraft(u"x + ",{4});
        u.check(d.ok() && d.print()==u"x + " && mathHoles(d)==QVector<int>{4}, "a draft prints its text with the slot empty");
        const MathCaret up=mathMove(MathTree::parse(u"a/b"),caretFromColumn(MathTree::parse(u"a/b"),3),0,-1);
        u.check(columnFromCaret(MathTree::parse(u"a/b"),up)==1, "up from the denominator goes to the numerator");
    }
}
