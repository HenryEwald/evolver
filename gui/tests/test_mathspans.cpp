// Editor math view Task 3: expression spans of header lines (D-242).
#include "unit.h"
#include "ide/mathspans.h"
#include "ide/mathtree.h"

#include <QFile>
#include <QStringList>

using namespace Ide;

namespace {
// Spans of every line of a text, lexed in order from the initial state.
QVector<MathSpan> spansOf(const QString &text,bool script=false)
{
    FeLexer lexer(script); LineState s=lexer.initialState();
    QVector<MathSpan> out;
    const QStringList lines=QString(text).replace("\r\n","\n").split('\n');
    for(int i=0;i<lines.size();++i) {
        const LexedLine lexed=lexer.lexLine(lines[i],s);
        out+=mathSpans(lines[i],lexed,s,i);
        s=lexed.end;
    }
    return out;
}
QString spanText(const QString &text,const MathSpan &m)
{
    const QStringList lines=QString(text).replace("\r\n","\n").split('\n');
    return lines.value(m.line).mid(m.begin,m.end-m.begin);
}
// The one span of a header line, as "context|text", or "<none>".
QString one(const QString &line)
{
    const auto s=spansOf(line);
    if(s.size()!=1) return s.isEmpty() ? QStringLiteral("<none>") : QStringLiteral("<many>");
    return s[0].context+"|"+spanText(line,s[0]);
}
QString readFe(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    if(!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}
}

UNIT_SUITE(mathspans)
{
    // One case per context keyword (plan "Expression spans (v1)").
    u.check(one("formula: x^2 + y^2 = 1")=="formula|x^2 + y^2 = 1","formula: span includes the relation");
    u.check(one("function: z - x*y")=="function|z - x*y","function: span");
    u.check(one("x1:  RMAX * cos(p1)")=="x1|RMAX * cos(p1)","x1: boundary component");
    u.check(one("X3: ZH*sin(P1)")=="x3|ZH*sin(P1)","X3: upper case keyword");
    u.check(one("e1: -(WALLT*y)")=="e1|-(WALLT*y)","e1: energy component");
    u.check(one("c2: ZH*x")=="c2|ZH*x","c2: content component");
    u.check(one("q1: x*y/2")=="q1|x*y/2","q1: vector_integrand component");
    u.check(one("scalar_integrand: x^2+y^2")=="scalar_integrand|x^2+y^2","scalar_integrand: span");
    u.check(one("form_integrand: x*z")=="form_integrand|x*z","form_integrand: span");
    u.check(one("parameter tilt = 2*pi/3")=="parameter|2*pi/3","parameter = expression");
    u.check(one("PARAMETER angle = 90    // degrees")=="<none>","parameter bare number gives none");
    u.check(one("parameter neg = -1.5")=="<none>","parameter negative number gives none");
    u.check(one("e2: 0")=="<none>","component bare number gives none");
    u.check(one("constraint 1 formula: z = 0")=="formula|z = 0","formula after a constraint declaration");
    {   const QString l="formula: x3 = 0";
        const auto s=spansOf(l);
        u.check(s.size()==1 && s[0].line==0 && s[0].begin==9 && s[0].end==15,"columns are UTF-16, end exclusive");
    }

    // Comments, trailing spaces and continued lines.
    u.check(one("x1: RAD*cos(p1)   // ring")=="x1|RAD*cos(p1)","trailing // comment excluded");
    u.check(one("x2: RAD*sin(p1) /* ring */  ")=="x2|RAD*sin(p1)","trailing block comment excluded");
    u.check(one("x2: a /* note */ + b")=="<none>","code after a block comment gives none");
    u.check(one("x1: a + b    ")=="x1|a + b","trailing spaces trimmed");
    u.check(one("x1: RAD*cos(p1) + \\")=="<none>","backslash-continued line gives none");
    u.check(spansOf("x1: RAD*cos(p1) + \\\n  SHIFT").isEmpty(),"line after a splice gives none");
    u.check(one("x1: RAD*(cos(p1) +")=="<none>","open bracket at line end gives none");
    u.check(one("// formula: x = 0")=="<none>","commented-out keyword gives none");
    u.check(one("parameter p := 3")=="<none>","assignment := is not a span");
    u.check(one("x1: x[1]")=="<none>","unsupported expression stays raw");

    // D-312: every field of a datafile.
    auto many=[&](const QString &text) {
        QStringList l; for(const auto &m:spansOf(text)) l<<m.context+"|"+spanText(text,m);
        return l.join(" ; ");
    };
    auto is=[&](const QString &text,const QString &expected) {
        const QString got=many(text);
        u.check(got==expected,QString("%1 gives \"%2\", got \"%3\"").arg(text,expected,got));
    };
    is("#define WALLT  (-cos(angle*pi/180))  // virtual tension","define|(-cos(angle*pi/180))");
    is("#define HT 2.5","");
    is("#define AREA x[1]+2*y","");
    is("#define RIM constraint 1 fixed","");
    is("gravity_constant 980*rho","field|980*rho");
    is("quantity q energy modulus 2*pi global_method m scalar_integrand: x^2","field|2*pi ; scalar_integrand|x^2");
    is("x1: cos(p1) x2: sin(p1)","x1|cos(p1) ; x2|sin(p1)");
    is("x1: p1 > 0 ? x1 : 2*p1","x1|p1 > 0 ? x1 : 2*p1");
    is("constraint 1 nonnegative","");
    is("vertices\n1 RAD*cos(pi/3) -2*a 1 -2 fixed","element|RAD*cos(pi/3) ; element|-2*a");
    is("vertices\n1  a+1  3 - b, 2/3  constraint 1","element|a+1 ; element|3 - b ; element|2/3");
    is("edges\n1 10 -5 -9 color red","");
    is("vertices\n1 x[1]+2*y 0 0","");
    is("vertices\n1 a /* n */ + b*2 0","");
    is("vertices\n1 a+1 /* n */ b*2 0","element|a+1 ; element|b*2");
    is("bodies\n1 1 2 3 volume 4*pi/3 density RHO/2","element|4*pi/3 ; element|RHO/2");
    is("read\nhh := 2*pi/3; kk := hh; go := { g 5; ww := hh^2 }","assignment|2*pi/3 ; assignment|hh^2");

    // .cmd text gives none.
    u.check(spansOf("read\nparameter p = 2*x").isEmpty(),"read section gives none");
    u.check(spansOf("formula: x+y\nparameter p = 2*x",true).isEmpty(),".cmd text gives none");

    // Every span in the samples round trips through MathTree::print (IDE-8).
    const struct { const char *name; int least; } files[]={
        {"mound.fe",2},{"cube.fe",0},{"cat.fe",6},{"catbody.fe",6},{"column.fe",5}};
    for(const auto &f:files) {
        const QString text=readFe(f.name);
        u.check(!text.isEmpty(),QString("%1 read").arg(f.name));
        const auto spans=spansOf(text);
        bool round=true;
        for(const auto &m:spans) {
            const QString s=spanText(text,m);
            const MathTree t=MathTree::parse(s);
            if(!t.ok() || t.print()!=s) round=false;
        }
        u.check(round,QString("%1: %2 spans round trip").arg(f.name).arg(spans.size()));
        u.check(spans.size()>=f.least,QString("%1: at least %2 spans").arg(f.name).arg(f.least));
    }
}
