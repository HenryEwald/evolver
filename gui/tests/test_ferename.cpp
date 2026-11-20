// Editor workspace Task 21: rename where bound, renumber with signs (D-238, IDE-7).
#include "unit.h"
#include "ide/ferename.h"

#include <QFile>

using namespace Ide;

namespace {
QString readFe(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()).remove(u'\r'):QString();
}
int lineOf(const QString &text,qsizetype offset) { return int(text.left(offset).count(u'\n'))+1; }
QList<int> editLines(const QString &text,const RenamePlan &p)
{
    QList<int> out; for(const auto &e:p.edits) out<<lineOf(text,e.begin); return out;
}
QString joined(const QList<int> &l) { QStringList s; for(int i:l) s<<QString::number(i); return s.join(','); }
}

UNIT_SUITE(ferename)
{
    const QString mound=readFe("mound.fe");
    const auto ix=FeIndex::build(mound,"mound.fe",false,1);
    const QHash<QString,QString> texts{{"mound.fe",mound}};
    const QHash<QString,FeIndex> indexes{{"mound.fe",ix}};
    const int angle=ix.findSymbol(SymbolKind::Parameter,"angle");
    {   // angle -> theta: the declaration and the five bound uses, no comment.
        const auto p=renameSymbol(texts,indexes,"mound.fe",angle,"theta");
        u.check(p.refusal.isEmpty() && editLines(mound,p)==QList<int>({5,9,69,72,75,78}),
                "6 edits on lines 5, 9, 69, 72, 75 and 78: "+joined(editLines(mound,p))+" "+p.refusal);
        bool ok=false; const QString out=applyEdits(mound,p.edits,&ok);
        const QStringList lines=out.split(u'\n');
        u.check(ok && lines.value(2).contains("Contact angle") && lines.value(4).contains("interior angle") &&
                lines.value(67).contains("contact angle"),"the comments on lines 3, 5 and 68 keep angle");
        u.check(lines.value(4).startsWith("PARAMETER theta = 90") && lines.value(8).contains("cos(theta*pi/180)"),
                "the declaration and the macro body use theta");
        bool files=true; for(const auto &f:p.files) files&=f=="mound.fe";
        u.check(files && p.files.size()==p.edits.size(),"every edit names its file");
    }
    {   // Refusals.
        u.check(!renameSymbol(texts,indexes,"mound.fe",angle,"edges").refusal.isEmpty(),"edges is refused: "+
                renameSymbol(texts,indexes,"mound.fe",angle,"edges").refusal);
        u.check(!renameSymbol(texts,indexes,"mound.fe",angle,"k").refusal.isEmpty(),"k is refused (a single letter)");
        u.check(!renameSymbol(texts,indexes,"mound.fe",angle,"hessian").refusal.isEmpty(),"hessian is refused (a command)");
        u.check(!renameSymbol(texts,indexes,"mound.fe",angle,"2angle").refusal.isEmpty(),"2angle is not an identifier");
        u.check(!renameSymbol(texts,indexes,"mound.fe",angle,"GOGO").refusal.isEmpty(),"GOGO clashes with gogo, ignoring case");
        u.check(!renameSymbol(texts,indexes,"mound.fe",angle,"angle").refusal.isEmpty(),"the same name is refused");
        const auto refused=renameSymbol(texts,indexes,"mound.fe",angle,"edges");
        u.check(refused.edits.isEmpty(),"a refusal has no edits");
    }
    {   // A procedure and a macro.
        const auto p=renameSymbol(texts,indexes,"mound.fe",ix.findSymbol(SymbolKind::Procedure,"re"),"refine_top");
        u.check(p.refusal.isEmpty() && p.edits.size()==1+5,"re: its definition and its five uses in gogo..gogo5: "+QString::number(p.edits.size()));
        const auto m=renameSymbol(texts,indexes,"mound.fe",ix.findSymbol(SymbolKind::Macro,"WALLT"),"WALL_TENSION");
        u.check(m.refusal.isEmpty() && m.edits.size()==2,"WALLT: the #define and its use in e1: "+QString::number(m.edits.size()));
    }
    {   // A .cmd script that uses the name renames with it; one that declares it does not.
        const QString uses="print angle\nangle := 30 // angle\n";
        const QString declares="angle := 5\nprint angle\n";
        QHash<QString,QString> t=texts; t.insert("use.cmd",uses); t.insert("own.fe",declares);
        QHash<QString,FeIndex> x=indexes;
        x.insert("use.cmd",FeIndex::build(uses,"use.cmd",true,1)); x.insert("own.fe",FeIndex::build(declares,"own.fe",false,1));
        const auto p=renameSymbol(t,x,"mound.fe",angle,"theta");
        int inScript=0; for(const auto &f:p.files) if(f=="use.cmd") ++inScript;
        u.check(inScript==2 && !p.files.contains("own.fe"),"use.cmd changes twice (not its comment), own.fe not at all: "+QString::number(inScript));
    }
    {   // Renumber edge 10 to 20: line 42 and the signed uses in faces 1 and 2.
        const auto p=renumberElement(mound,ix,SymbolKind::Edge,10,20);
        u.check(p.refusal.isEmpty() && editLines(mound,p)==QList<int>({42,51,52}),"edits on lines 42, 51 and 52: "+joined(editLines(mound,p)));
        const QStringList lines=applyEdits(mound,p.edits).split(u'\n');
        u.check(lines.value(41).simplified()=="20 2 6","line 42 is edge 20: "+lines.value(41));
        u.check(lines.value(50).simplified().startsWith("1 1 20 -5") && lines.value(51).simplified().startsWith("2 2 11 -6 -20"),
                "faces 1 and 2 use 20 and -20: "+lines.value(50).simplified()+" / "+lines.value(51).simplified());
        u.check(!renumberElement(mound,ix,SymbolKind::Edge,10,11).refusal.isEmpty(),"an existing target label is refused");
        u.check(!renumberElement(mound,ix,SymbolKind::Edge,99,100).refusal.isEmpty(),"a missing label is refused");
    }
    {   // Labels skip: faces 1-5 and 7 become 1-6.
        const auto p=renumberSection(mound,ix,SymbolKind::Face);
        u.check(p.refusal.isEmpty() && !p.edits.isEmpty(),"faces renumber: "+p.refusal);
        const QString out=applyEdits(mound,p.edits);
        const auto after=FeIndex::build(out,"mound.fe",false,2);
        u.check(after.findElement(SymbolKind::Face,6)>=0 && after.findElement(SymbolKind::Face,7)<0,"face 7 is now face 6");
        u.check(after.rows[after.findElement(SymbolKind::Face,6)].line==55,"on the same line 56");
        bool body=false;
        for(const auto &r:after.rows) if(r.type==SymbolKind::Body) body=r.refs==QVector<int>({1,2,3,4,5});
        u.check(body,"the body still lists faces 1 to 5 (face 7 is a display face)");
        u.check(!renumberSection(mound,ix,SymbolKind::Vertex).refusal.isEmpty(),"vertices already run 1 to 12");
    }
}
