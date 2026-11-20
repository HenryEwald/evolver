// Editor workspace Task 14: snippets with tab stops (D-238, plan 5.6).
#include "unit.h"
#include "ide/snippets.h"
#include "ide/fehover.h"

#include <QFile>

using namespace Ide;

namespace {
const SnippetDef *byId(const QVector<SnippetDef> &all,const QString &id)
{
    for(const auto &s:all) if(s.id==id) return &s;
    return nullptr;
}
QString stopText(const Expansion &e,int index) { return e.text.mid(e.stops[index].begin,e.stops[index].end-e.stops[index].begin); }
}

UNIT_SUITE(snippets)
{
    QStringList problems;
    const auto all=loadSnippets({},&problems);
    u.check(problems.isEmpty() && all.size()>=21,QString("the built-in library loads (%1 snippets) %2").arg(all.size()).arg(problems.join("; ")));
    for(const char *id:{"constraint","contact_wall","boundary","quantity_facet_scalar","quantity_facet_vector",
                        "quantity_facet_2form","quantity_edge_scalar","fixed_volume_body","periods","attribute",
                        "vertex_row","edge_row","face_row","body_row","refine_loop","procedure","function",
                        "foreach_where","printf_report"})
        if(!byId(all,id)) u.check(false,QString("built-in snippet %1").arg(id));

    // Card L: the contact-angle wall at dimension 3, with constraint 1 taken.
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/mound.fe")); f.open(QIODevice::ReadOnly);
    const auto ix=FeIndex::build(QString::fromUtf8(f.readAll()),"mound.fe",false,1);
    const auto env=snippetEnv(ix,QString());
    u.check(env.dim==3 && env.nextLabel.value("constraint")==2 && env.nextLabel.value("vertex")==13 &&
            env.nextLabel.value("face")==8,"next labels from mound: constraint 2, vertex 13, face 8");
    const auto *wall=byId(all,"contact_wall");
    if(wall) {
        const auto e=expandSnippet(*wall,env);
        const QString want="constraint 2   /* wall */\n    formula: x = 0\n    energy:\n    e1: 0\n"
                           "    e2: -cos(angle*pi/180)*z\n    e3: 0";
        u.check(e.ok && e.text==want,"the wall gives the 6 lines of card L:\n"+e.text);
        QStringList walk; for(int i:walkOrder(e)) walk<<stopText(e,i);
        u.check(walk==QStringList({"2","wall","x","0","-cos(angle*pi/180)*z","0",""}),"the tab walk of card L: "+walk.join(" | "));
    }
    // ${repeat:i} at dimension 2.
    {   SnippetDef d; d.id="r"; d.prefix="r"; d.body={"${repeat:i}${i!1:\n}x${i}: ${1:0}${end}"};
        SnippetEnv two; two.dim=2;
        const auto e=expandSnippet(d,two);
        u.check(e.ok && e.text=="x1: 0\nx2: 0" && walkOrder(e).size()==3,"repeat at dim 2 gives 2 lines with a stop each: "+e.text); }
    // Mirrors.
    {   SnippetDef d; d.id="m"; d.prefix="m"; d.body={"for ( ${1:inx} := 1 ; $1 <= 3 ; ${1} += 1 )"};
        const auto e=expandSnippet(d,{});
        int mirrors=0; for(const auto &s:e.stops) if(s.mirror) ++mirrors;
        u.check(e.ok && e.text=="for ( inx := 1 ; inx <= 3 ; inx += 1 )" && mirrors==2,"stop 1 is mirrored twice: "+e.text); }
    // Indentation of the following lines.
    {   SnippetDef d; d.id="i"; d.prefix="i"; d.body={"a {","    ${1:b}","}"};
        SnippetEnv ind; ind.indent="  ";
        const auto e=expandSnippet(d,ind);
        u.check(e.ok && e.text=="a {\n      b\n  }" && stopText(e,0)=="b","later lines take the caret's indent"); }
    // Refusals.
    auto refusal=[](const QByteArray &json) { QString why; return parseSnippet(json,&why)?QString():why; };
    const QString noEnd=refusal(R"({"id":"bad","prefix":"b","body":["${repeat:i} x"]})");
    u.check(noEnd.contains("${end}"),"a repeat without ${end} is refused: "+noEnd);
    const QString unknown=refusal(R"({"id":"bad","prefix":"b","body":["${nosuch}"]})");
    u.check(unknown.contains("unknown"),"an unknown name is refused: "+unknown);
    const QString noPrefix=refusal(R"({"id":"bad","body":["x"]})");
    u.check(noPrefix.contains("prefix"),"a snippet without a prefix is refused: "+noPrefix);
    QString why;
    u.check(parseSnippetFile("[{\"id\":\"a\",\"prefix\":\"a\",\"body\":[\"${1\"]}]",&why).isEmpty() && why.contains("unclosed"),
            "a file with a bad entry is refused: "+why);
    // The printf report keeps its escaped newline for the engine.
    if(const auto *p=byId(all,"printf_report")) {
        const auto e=expandSnippet(*p,env);
        u.check(e.text=="printf \"energy %g\\n\", total_energy;","printf keeps \\n: "+e.text);
    }
    // Structure help (card C): a boundary block while x1 is typed.
    {   const QString t="PARAMETER r = 1\n\nboundary 2 parameters 1\n    x1: cos(p1)\n    x2: \n\nvertices\n1 0 boundary 2\n";
        const auto bx=FeIndex::build(t,"b.fe",false,1);
        const auto shape=blockShape(bx,t,4);
        QStringList marks; for(const auto &p:shape.parts) marks<<(p.present?"+":"-")+p.name;
        u.check(shape.valid && shape.title=="boundary 2 parameters 1" && marks==QStringList({"+x1","+x2","-x3"}) &&
                shape.help.contains("(3 here)"),"boundary structure help: "+marks.join(" "));
        u.check(!blockShape(bx,t,7).valid,"no structure help in the vertices section"); }
    if(const auto *p=byId(all,"periods")) {
        const auto e=expandSnippet(*p,env);
        u.check(e.text=="periods\n 1 0 0\n 0 1 0\n 0 0 1","periods gives the unit cell: "+e.text);
    }
}
