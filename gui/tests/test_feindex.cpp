// Editor workspace Task 10: the whole-file index (D-238, IDE-3b).
#include "unit.h"
#include "ide/feindex.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>

using namespace Ide;

namespace {
QString readFe(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString();
}
int count(const FeIndex &ix,SymbolKind k)
{
    int n=0; for(const auto &s:ix.symbols) if(s.kind==k) ++n; return n;
}
int errors(const FeIndex &ix)
{
    int n=0; for(const auto &d:ix.diagnostics) if(d.severity==0) ++n; return n;
}
bool hasSection(const FeIndex &ix,const QString &name)
{
    for(const auto &s:ix.symbols) if(s.kind==SymbolKind::Section && s.name==name) return true;
    return false;
}
}

UNIT_SUITE(feindex)
{
    const QString mound=readFe("mound.fe");
    u.check(!mound.isEmpty(),"fe/mound.fe read");
    const auto ix=FeIndex::build(mound,"mound.fe",false,7);
    u.check(ix.revision==7,"the index carries its revision");
    u.check(count(ix,SymbolKind::Vertex)==12 && count(ix,SymbolKind::Edge)==16 &&
            count(ix,SymbolKind::Face)==6 && count(ix,SymbolKind::Body)==1,
            QString("mound has 12 vertices, 16 edges, 6 faces, 1 body (%1 %2 %3 %4)")
                .arg(count(ix,SymbolKind::Vertex)).arg(count(ix,SymbolKind::Edge))
                .arg(count(ix,SymbolKind::Face)).arg(count(ix,SymbolKind::Body)));
    const int angle=ix.findSymbol(SymbolKind::Parameter,"angle");
    u.check(angle>=0 && ix.symbols[angle].definition.line==4 && ix.symbols[angle].detail=="90",
            "the parameter angle on line 5 with value 90");
    const int wallt=ix.findSymbol(SymbolKind::Macro,"WALLT");
    u.check(wallt>=0 && ix.findSymbol(SymbolKind::Macro,"wallt")<0,"the macro WALLT, case-sensitive");
    u.check(wallt>=0 && !ix.referencesTo(wallt).isEmpty() &&
            ix.references[ix.referencesTo(wallt)[0]].range.line==13,"WALLT is used on line 14");
    const int c1=ix.findSymbol(SymbolKind::Constraint,"1");
    u.check(c1>=0 && ix.symbols[c1].definition.line==10 && ix.symbols[c1].definition.endLine==15,
            QString("constraint 1 spans lines 11-16 (%1-%2)").arg(c1>=0?ix.symbols[c1].definition.line+1:0)
                .arg(c1>=0?ix.symbols[c1].definition.endLine+1:0));
    u.check(c1>=0 && ix.symbols[c1].detail=="the table top","constraint 1 carries its comment");
    int constraintUses=0; if(c1>=0) for(int r:ix.referencesTo(c1)) if(ix.references[r].role=="use") ++constraintUses;
    u.check(constraintUses==8,QString("constraint 1 is used by 4 vertices and 4 edges (%1)").arg(constraintUses));
    QStringList procs; for(const auto &s:ix.symbols) if(s.kind==SymbolKind::Procedure) procs<<s.name;
    u.check(procs==QStringList({"re","gogo","gogo2","gogo3","gogo4","gogo5"}),"6 procedures in read: "+procs.join(','));
    const int gogo=ix.findSymbol(SymbolKind::Procedure,"gogo");
    u.check(gogo>=0 && ix.symbols[gogo].detail=="Typical evolution","gogo carries the comment above it");
    const int re=ix.findSymbol(SymbolKind::Procedure,"re");
    u.check(re>=0 && ix.referencesTo(re).size()==5,"re is used by 5 procedures");
    const int v6=ix.findElement(SymbolKind::Vertex,6);
    int edgeRefs=0;
    if(v6>=0) for(int r:ix.referencesTo(ix.rows[v6].symbol))
        if(ix.references[r].role=="tail" || ix.references[r].role=="head") ++edgeRefs;
    u.check(edgeRefs==3,QString("vertex 6 has 3 edge references (%1)").arg(edgeRefs));
    const int f2=ix.findElement(SymbolKind::Face,2);
    u.check(f2>=0 && ix.rows[f2].refs==QVector<int>({2,11,-6,-10}) && ix.rows[f2].line==51,"face 2 is 2 11 -6 -10 on line 52");
    int negatives=0;
    if(f2>=0) for(const auto &r:ix.references) if(r.range.line==51 && r.role=="edge" && r.negative) ++negatives;
    u.check(negatives==2,"face 2 flags its two negative references");
    const int f7=ix.findElement(SymbolKind::Face,7);
    u.check(f7>=0 && ix.rows[f7].refs==QVector<int>({13,14,15,16}) && ix.rows[f7].attributes.contains("fixed"),
            "face 7 keeps its references and attributes");
    const int b1=ix.findElement(SymbolKind::Body,1);
    u.check(b1>=0 && ix.rows[b1].refs==QVector<int>({1,2,3,4,5}),"body 1 lists faces 1-5");
    u.check(ix.shape.representation=="soapfilm" && ix.shape.order=="linear" && ix.shape.spaceDimension==3,
            "mound is soapfilm, linear, 3");
    u.check(errors(ix)==0,"mound imports without errors");
    const int at=ix.symbolAt(51,10);       // on "-6"
    u.check(at>=0 && ix.symbols[at].kind==SymbolKind::Edge && ix.symbols[at].name=="6","symbolAt on -6 gives edge 6");
    u.check(ix.symbolAt(4,12)==angle,"symbolAt on the definition of angle");
    int sections=0; for(const auto &s:ix.symbols) if(s.kind==SymbolKind::Section) ++sections;
    u.check(sections==5,"5 sections (vertices, edges, faces, bodies, read)");

    for(const QString &name:{QStringLiteral("cube.fe"),QStringLiteral("slidestr.fe"),QStringLiteral("twointor.fe")}) {
        const auto other=FeIndex::build(readFe(name),name,false,1);
        int warnings=0; for(const auto &d:other.diagnostics) if(d.severity!=0) ++warnings;
        u.check(errors(other)==0 && !other.rows.isEmpty(),
                QString("%1 indexes without import errors (%2 rows, %3 warnings, %4)").arg(name)
                    .arg(other.rows.size()).arg(warnings).arg(other.shape.representation));
    }
    {   const auto str=FeIndex::build(readFe("slidestr.fe"),"slidestr.fe",false,1);
        u.check(str.shape.representation=="string","slidestr.fe is a string model"); }

    {   QString broken=mound; broken.replace("gravity_constant 0","gravity_constant 0 ((( ]] \"unclosed");
        const auto b=FeIndex::build(broken,"mound.fe",false,2);
        u.check(hasSection(b,"vertices") && hasSection(b,"edges") && hasSection(b,"faces") && hasSection(b,"bodies") &&
                count(b,SymbolKind::Face)==6,"a broken line still gives the 4 sections and their rows"); }

    {   const auto cmd=FeIndex::build("// script\nlooper := { g 5; }\nsize := 3\nprocedure p(real x)\n{\n  print x;\n}\n",
                                      "s.cmd",true,1);
        const int p=cmd.findSymbol(SymbolKind::Procedure,"p");
        u.check(cmd.findSymbol(SymbolKind::Procedure,"looper")>=0 && cmd.findSymbol(SymbolKind::Variable,"size")>=0 &&
                p>=0 && cmd.symbols[p].definition.endLine==6,"a .cmd script gives procedures and variables"); }

    // Build time of the largest datafile in fe/.
    QFileInfo largest;
    for(const auto &fi:QDir(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe")).entryInfoList({"*.fe"},QDir::Files))
        if(fi.size()>largest.size()) largest=fi;
    QElapsedTimer timer; timer.start();
    const auto big=FeIndex::build(readFe(largest.fileName()),largest.fileName(),false,1);
    u.check(!big.rows.isEmpty(),QString("MEASURED %1 (%2 bytes, %3 rows) indexed in %4 ms")
                .arg(largest.fileName()).arg(largest.size()).arg(big.rows.size()).arg(timer.elapsed()));
}
