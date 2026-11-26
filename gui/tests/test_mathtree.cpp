// Editor math view Task 2: parse and lossless print (D-242).
#include "unit.h"
#include "ide/mathtree.h"

#include <QStringList>

using namespace Ide;

namespace {
// Fully bracketed shape: (op a b), groups as [x], calls as f{a,b}.
QString shape(const MathTree &t,int i)
{
    const MathNode &n=t.nodes[i];
    switch(n.kind) {
    case MathNode::Kind::Number: case MathNode::Kind::Name: return n.text;
    case MathNode::Kind::Group: return "["+shape(t,n.children[0])+"]";
    case MathNode::Kind::Call: {
        QStringList a; for(int c:n.children) a<<shape(t,c);
        return n.text+"{"+a.join(",")+"}";
    }
    default: {
        QStringList a; for(int c:n.children) a<<shape(t,c);
        return "("+n.text+" "+a.join(" ")+")";
    }
    }
}
QString shapeOf(const QString &s)
{
    const MathTree t=MathTree::parse(s);
    return t.ok() ? shape(t,t.root) : QStringLiteral("<unsupported>");
}
int findNode(const MathTree &t,MathNode::Kind kind,const QString &text)
{
    for(int i=0;i<t.nodes.size();++i) if(t.nodes[i].kind==kind && t.nodes[i].text==text) return i;
    return -1;
}
}

UNIT_SUITE(mathtree)
{
    u.suite="mathtree";

    // Task 1 measurements (planning/ide/validation/math-task-1/checks.txt).
    const QList<QPair<QString,QString>> measured{
        {"2^3^2","(^ (^ 2 3) 2)"},
        {"-2^2","(- (^ 2 2))"},
        {"2**3","(** 2 3)"},
        {"2*3^2","(* 2 (^ 3 2))"},
        {"8/2/2","(/ (/ 8 2) 2)"},
        {"1 ? 2 : 3","(? 1 2 3)"},
        {"2 < 3","(< 2 3)"},
        {"abs(-2)","abs{(- 2)}"},
        {"sqrt(4)","sqrt{4}"}};
    for(const auto &m:measured) u.check(shapeOf(m.first)==m.second, "measured shape of "+m.first+" is "+m.second+" (got "+shapeOf(m.first)+")");

    u.check(shapeOf("a^b^c")=="(^ (^ a b) c)", "a^b^c is (a^b)^c");
    u.check(shapeOf("-x^2")=="(- (^ x 2))", "-x^2 is -(x^2)");
    u.check(shapeOf("-a*b")=="(* (- a) b)", "unary minus binds tighter than *");
    u.check(shapeOf("a-b-c")=="(- (- a b) c)", "- is left associative");
    u.check(shapeOf("a%b*c")=="(% a (* b c))", "% binds weaker than * (command.yac 210-211)");
    u.check(shapeOf("a<b<c")=="(< a (< b c))", "comparisons are %right");
    u.check(shapeOf("a ? b : c ? d : e")=="(? a b (? c d e))", "conditional is right associative");
    u.check(shapeOf("not a < b and c")=="(and (not (< a b)) c)", "not binds weaker than < and tighter than and");
    u.check(shapeOf("x^2 + y^2 = 1")=="(= (+ (^ x 2) (^ y 2)) 1)", "datafile = is the lowest operator");
    u.check(shapeOf("(a+b)*c")=="(* [(+ a b)] c)", "an explicit group stays in the tree");
    u.check(shapeOf("atan2(y,x)")=="atan2{y,x}", "mathfunc2 call takes two arguments");
    u.check(shapeOf("myfunc(a,b,c)")=="myfunc{a,b,c}", "an identifier before ( is a call");
    u.check(shapeOf("a idiv b imod c")=="(imod (idiv a b) c)", "idiv binds tighter than imod");
    {
        const MathTree t=MathTree::parse(QStringLiteral("2^3^2"));
        u.check(t.nodes[t.root].kind==MathNode::Kind::Binary && t.nodes[t.root].begin==0 && t.nodes[t.root].end==5,
                "root span covers the whole expression");
        const MathTree r=MathTree::parse(QStringLiteral("x3 = 0"));
        u.check(r.ok() && r.nodes[r.root].kind==MathNode::Kind::Relation, "= gives a Relation node");
    }

    // 30 expressions copied from fe/*.fe headers; print() is byte for byte.
    const QStringList samples{
        "STEEP*x + x*y = SHARP",                                                   // slidestr formula
        "log(x)*SHARP - STEEP*x    // note this is indefinite integral of y",      // slidestr c1
        "sqrt(x^2 + y^2 + z^2) = rad",                                             // sphere formula
        "WALLT*wstuff*y - gstuff*y + G*RHO/8*y*z^2 - gapstuff*y",                  // sphere e1
        "-WALLT*wstuff*x + gstuff*x - G*RHO/8*x*z^2 + gapstuff*x",                 // sphere e2
        "-rad*wstuff*y/3",                                                         // sphere c1
        "x3 = 0",                                                                  // mound formula
        "-(WALLT*y)",                                                              // mound e1
        "x^2 + z^2 = TR^2",                                                        // tankex function
        "-wstuff*z  + RHO*GY*y^2*z/4 + RHO*GZ*y*z^2/3 - RHO*gstuff*z",             // tankex e1
        "vstuff*z - z*y/6 + vstuff*z/2",                                           // tankex c1
        "-vstuff*x + x*y/6 - vstuff*x/2",                                          // tankex c3
        "-RHO*GY*y^2/2 - RHO*GZ*y*z",                                              // tankex q2
        "-BO*(AX*x+AY*y+AZ*z)^2/2*AX",                                             // vanetank q1
        "x^2/2",                                                                   // vanetank q1
        "RMAX * cos(p1)",                                                          // cat x1
        "((z > HC) ? (1-(x^2+y^2)/RD^2-(z-HC)^2/BB^2) : ((z < -HC) ? (1-(x^2+y^2)/RD^2-(z+HC)^2/BB^2) : (1-(x^2+y^2)/RD^2))) = 0", // vanetank-zero-thickness
        "(x-VW)*(RD-x) = 0",                                                       // vanetank-zero-thickness
        "(-VW-x)*(RD+x) = 0",                                                      // vanetank-zero-thickness
        "((HC+UVH)-z)*(z+HC) = 0",                                                 // vanetank-zero-thickness
        "-x = 0",                                                                  // vanetank-zero-thickness
        "cos(2*p1)*(maj_r + min_r*cos(3*p1))",                                     // knotty x1
        "min_r*sin(3*p1)",                                                         // knotty x3
        "x1^2 + x2^2 + x3 = 0",                                                    // quadm
        "RAD*sin(P1) + SHIFT",                                                     // column X2
        "GR*ZH^2/2*x",                                                             // column e2
        "re-sqrt((x-maximum(minimum(x,lf),-lf))^2+y^2+eps2) = 0",                  // channel-stadium
        "-cos(th*pi/180)*z*((y/sqrt((x-maximum(minimum(x,lf),-lf))^2+y^2+eps2)))", // channel-stadium e1
        "b_e*(1-sqrt((x/a_e)^2+(y/b_e)^2+eps2)) = 0",                              // channel-ellipse
        "(((atan2(y,x)<atan2(re,lf))?atan2(y,x)+2*pi:atan2(y,x))<pi-atan2(re,lf)?(re-y):(((atan2(y,x)<atan2(re,lf))?atan2(y,x)+2*pi:atan2(y,x))<pi+atan2(re,lf)?(re-sqrt((x+lf)^2+y^2+eps2)):(((atan2(y,x)<atan2(re,lf))?atan2(y,x)+2*pi:atan2(y,x))<2*pi-atan2(re,lf)?(re+y):(re-sqrt((x-lf)^2+y^2+eps2))))) = 0"}; // channel-stadium-sector
    u.check(samples.size()==30, "30 sample expressions");
    int lossless=0;
    for(const QString &s:samples) {
        const MathTree t=MathTree::parse(s);
        const bool same=t.ok() && t.print()==s;
        if(same) ++lossless; else u.check(false, "print() round trip of "+s);
    }
    u.check(lossless==30, QString("print() returns the input for %1/30 fe samples").arg(lossless));
    {
        const MathTree t=MathTree::parse(QStringLiteral("  a +\\\n b /* c */ "));
        u.check(t.ok() && t.print()==QStringLiteral("  a +\\\n b /* c */ "), "spaces, splices and comments survive print()");
    }

    // Edits print canonically; a source group keeps its parentheses.
    {
        MathTree t=MathTree::parse(QStringLiteral("(a+b)*c"));
        const int plus=findNode(t,MathNode::Kind::Binary,"+");
        t.nodes[plus].text="-"; t.nodes[plus].edited=true;
        u.check(t.print()==QStringLiteral("(a - b)*c"), "edited a+b inside (a+b)*c keeps the parentheses: "+t.print());
    }
    {
        MathTree t=MathTree::parse(QStringLiteral("a*b^c"));
        const int pow=findNode(t,MathNode::Kind::Binary,"^");
        t.nodes[pow].text="+"; t.nodes[pow].edited=true;
        u.check(t.print()==QStringLiteral("a*(b + c)"), "an edit that lowers precedence adds parentheses: "+t.print());
    }
    {
        MathTree t=MathTree::parse(QStringLiteral("a + b*c"));
        t.nodes[t.root].text="^"; t.nodes[t.root].edited=true;
        u.check(t.print()==QStringLiteral("a^(b*c)"), "canonical print parenthesises a weaker child: "+t.print());
        MathTree s=MathTree::parse(QStringLiteral("a - (b - c)"));
        s.nodes[s.root].edited=true;
        u.check(s.print()==QStringLiteral("a - (b - c)"), "canonical print keeps a source group: "+s.print());
    }
    {
        // a-b with b edited to -c: the splice must not form "--".
        MathTree t=MathTree::parse(QStringLiteral("a-b"));
        const int b=findNode(t,MathNode::Kind::Name,"b");
        MathNode c; c.kind=MathNode::Kind::Name; c.text="c"; c.edited=true;
        t.nodes.append(c);
        t.nodes[b].kind=MathNode::Kind::Unary; t.nodes[b].text="-"; t.nodes[b].children={int(t.nodes.size())-1};
        t.nodes[b].edited=true;
        u.check(t.print()==QStringLiteral("a-(-c)"), "an edited -c after a source minus is wrapped: "+t.print());
        u.check(MathTree::parse(t.print()).ok(), "the wrapped print parses again");
    }
    for(const QString &s:QStringList{"a+-b","x^2+-y","-+b","a - -b"}) {
        const MathTree t=MathTree::parse(s);
        u.check(t.ok() && t.print()==s, "an untouched sign after a sign prints its source: "+s+" -> "+t.print());
    }
    u.check(precedence("^")>precedence("u-") && precedence("u-")>precedence("*") &&
            precedence("*")>precedence("%") && precedence("%")>precedence("+") &&
            precedence("+")>precedence("<") && precedence("<")>precedence("and") &&
            precedence("and")>precedence("or") && precedence("or")>precedence("?") &&
            precedence("?")>precedence("=") && precedence("nonsense")==0,
            "precedence() follows src/command.yac 198-213");

    // Unsupported input gives root -1.
    const QStringList unsupported{"a[1]","v.x","\"text\"","a := 3","a += 1","sum(facets, area)",
        "max(edges, length)","a b","(a+b","","sqrt(1,2)","atan2(y)","a ? b","x++","a; b","{a}","/* open"};
    for(const QString &s:unsupported) {
        const MathTree t=MathTree::parse(s);
        u.check(!t.ok() && t.root==-1, "unsupported input gives root -1: "+s);
    }

    {
        const MathTree t=MathTree::parse(QStringLiteral("sqrt(x^2+1)/2"));
        u.check(t.latex()==QStringLiteral("\\frac{\\sqrt{x^{2}+1}}{2}"), "latex of sqrt(x^2+1)/2: "+t.latex());
    }
}
