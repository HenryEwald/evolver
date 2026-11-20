// Editor workspace Task 12: outline, breadcrumbs and fold summaries (D-238).
#include "unit.h"
#include "ide/outlinemodel.h"

#include <QFile>

using namespace Ide;

namespace {
QString readFe(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString();
}
QString texts(const QVector<OutlineNode> &nodes)
{
    QStringList out; for(const auto &n:nodes) out<<n.name; return out.join(',');
}
}

UNIT_SUITE(ideoutline)
{
    const QString mound=readFe("mound.fe");
    const auto ix=FeIndex::build(mound,"mound.fe",false,1);
    const auto tree=buildOutline(ix,mound);
    u.check(texts(tree)=="Declarations,vertices,edges,faces,bodies,read","mockup top level: "+texts(tree));
    if(tree.size()==6) {
        const auto &decl=tree[0];
        u.check(texts(decl.children)=="angle,gravity_constant,WALLT,constraint 1","declarations in file order: "+texts(decl.children));
        if(decl.children.size()==4) {
            u.check(decl.children[0].icon=="P" && decl.children[0].detail=="= 90","angle shows P and = 90");
            u.check(decl.children[1].detail=="0","gravity_constant shows 0");
            u.check(decl.children[2].icon=="#" && decl.children[2].detail=="macro","WALLT is a macro");
            u.check(decl.children[3].icon=="C" && decl.children[3].detail=="the table top","constraint 1 shows its comment");
        }
        u.check(tree[1].detail=="12" && tree[2].detail=="16" && tree[3].detail=="6" && tree[4].detail=="1",
                "section counts 12, 16, 6, 1");
        u.check(tree[3].children.size()==6 && tree[3].children[1].name=="face 2" && tree[3].children[1].detail=="2 11 -6 -10",
                "face 2 with its loop");
        u.check(texts(tree[5].children)=="re,gogo,gogo2,gogo3,gogo4,gogo5","read lists the procedures");
        u.check(tree[5].children.size()>1 && tree[5].children[1].detail=="Typical evolution","gogo with its comment");
        const auto path=outlinePath(tree,51);
        u.check(path==QVector<int>({3,1}),"line 52 selects faces > face 2");
        u.check(outlinePath(tree,12)==QVector<int>({0,3}),"line 13 selects constraint 1");
    }
    {   QString broken=mound; broken.replace("16 12  9 no_refine  fixed","16 12  9 no_refine  fixed )");
        const auto bx=FeIndex::build(broken,"mound.fe",false,2);
        const auto bt=buildOutline(bx,broken);
        int edgeErrors=bt.size()>2?bt[2].errors:-1;
        u.check(bt.size()==6,QString("a broken edge row keeps the outline (edges detail: %1, %2 errors)")
                    .arg(bt.size()>2?bt[2].detail:QString()).arg(edgeErrors)); }

    const QChar more(0x22EF), dot(0x00B7);
    auto section=[&](const QString &name) { for(int s=0;s<ix.symbols.size();++s)
        if(ix.symbols[s].kind==SymbolKind::Section && ix.symbols[s].name==name) return s; return -1; };
    u.check(foldSummary(ix,section("vertices"))==QString("%1 12 vertices %2 4 on constraint 1 %2 4 fixed").arg(more).arg(dot),
            "vertices summary of legend 7: "+foldSummary(ix,section("vertices")));
    u.check(foldSummary(ix,section("edges"))==QString("%1 16 edges %2 4 on constraint 1 %2 4 fixed").arg(more).arg(dot),
            "edges summary: "+foldSummary(ix,section("edges")));
    u.check(foldSummary(ix,section("bodies"))==QString("%1 1 body").arg(more),"bodies summary: "+foldSummary(ix,section("bodies")));
    u.check(foldSummary(ix,section("read"))==QString("%1 6 procedures").arg(more),"read summary");

    const auto crumbs=breadcrumbPath(ix,51,14);     // on "-10" of face 2
    QStringList ct; for(const auto &c:crumbs) ct<<c.text;
    u.check(ct==QStringList({"faces","face 2",QString("edge %1").arg(QChar(0x2212))+"10"}),"crumbs faces > face 2 > edge -10: "+ct.join(" > "));
    u.check(crumbs.size()==3 && crumbs[0].siblings.size()==5 && crumbs[1].siblings.size()==6 && crumbs[2].siblings.size()==4,
            "each crumb lists its siblings");
    const auto header=breadcrumbPath(ix,12,0);
    u.check(header.size()==2 && header[0].text=="declarations" && header[1].text=="constraint 1","crumbs in the header");
    u.check(shapeText(ix.shape)==QString("SOAPFILM %1 LINEAR %1 space dimension 3").arg(dot),"shape text");

    const QString script="// sweep\nsweep := { g 5; }\nn_steps := 4\n";
    const auto sx=FeIndex::build(script,"s.cmd",true,1);
    u.check(texts(buildOutline(sx,script))=="sweep,n_steps","a script lists procedures and variables");
}
