// Editor workspace Task 18: location stack, bookmark re-anchoring and the
// card K reference groups (D-238, plan 5.2).
#include "unit.h"
#include "ide/idenavigation.h"

#include <QFile>

using namespace Ide;

namespace {
QString readFe(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()).remove(u'\r'):QString();
}
QStringList lines(const QVector<ReferenceItem> &items)
{
    QStringList out;
    for(const auto &i:items) out<<QString("%1 %2").arg(i.line+1).arg(i.label);
    return out;
}
}

UNIT_SUITE(idenavigation)
{
    {   // A short move is not a jump; a long one or another file is.
        LocationStack s;
        u.check(!s.record({"a.fe",10},{"a.fe",20}),"a move of 10 lines does not push");
        u.check(s.record({"a.fe",10},{"a.fe",21}),"a move of 11 lines pushes");
        { LocationStack t; u.check(t.record({"a.fe",51},{"a.fe",41},true) && t.canBack(),"a navigation command pushes a short move");
          u.check(!t.record({"a.fe",41},{"a.fe",41},true),"staying put pushes nothing"); }
        u.check(s.record({"a.fe",21},{"b.fe",21}),"another file pushes");
        const Location b=s.back({"b.fe",21});
        u.check(b.path=="a.fe" && b.line==21 && s.canForward(),"Back returns the last place and allows Forward");
        const Location f=s.forward({"a.fe",21});
        u.check(f.path=="b.fe" && f.line==21,"Forward returns where Back left");
        s.back({"b.fe",21});
        s.record({"a.fe",21},{"a.fe",80});
        u.check(!s.canForward(),"a new jump clears Forward");
        LocationStack big;
        for(int i=0;i<70;++i) big.record({"a.fe",i*100},{"a.fe",i*100+50});
        u.check(big.backCount()==LocationStack::capacity,"the stack keeps 50 entries");
        Location last; for(int i=0;i<LocationStack::capacity;++i) last=big.back({"a.fe",0});
        u.check(last.line==2000 && !big.canBack(),"the oldest kept entry is the 21st jump");
    }
    {   // Bookmarks find their text again within 20 lines.
        QStringList text; for(int i=0;i<60;++i) text<<QString("line %1").arg(i);
        const Bookmark mark{30,"line 30"};
        u.check(reanchorBookmark(mark,text)==30,"an unchanged file keeps the line");
        QStringList above=text; for(int i=0;i<5;++i) above.insert(0,"added");
        u.check(reanchorBookmark(mark,above)==35,"five lines added above move the bookmark down five");
        QStringList removed=text; removed.erase(removed.begin(),removed.begin()+12);
        u.check(reanchorBookmark(mark,removed)==18,"twelve lines removed above move it up twelve");
        QStringList far=text; for(int i=0;i<25;++i) far.insert(0,"added");
        u.check(reanchorBookmark(mark,far)==-1,"text moved by more than 20 lines is lost");
        QStringList spaced=text; spaced[30]="    line 30  ";
        u.check(reanchorBookmark(mark,spaced)==30,"indentation changes do not lose the bookmark");
    }
    const QString mound=readFe("mound.fe");
    const auto ix=FeIndex::build(mound,"mound.fe",false,1);
    {   // Card K: vertex 6 (line 24) in mound.fe.
        const int v=ix.rows[ix.findElement(SymbolKind::Vertex,6)].symbol;
        const auto r=referencesFor(ix,v);
        u.check(r.valid && r.subject=="vertex 6" && r.definitionLine==23,"references to vertex 6, defined on line 24: "+r.subject);
        u.check(r.groups.size()==3 && r.groups[0].title=="as an edge end" && r.groups[1].title=="on face loops (through edges)" &&
                r.groups[2].title=="in read commands","the three groups of card K");
        if(r.groups.size()==3) {
            u.check(lines(r.groups[0].items)==QStringList({"37 edge 5","38 edge 6","42 edge 10"}),
                    "edge ends: "+lines(r.groups[0].items).join(", "));
            u.check(r.groups[0].items.size()==3 && r.groups[0].items[0].detail=="5 → 6" && r.groups[0].items[2].detail=="2 → 6",
                    "edge details run tail to head");
            u.check(lines(r.groups[1].items)==QStringList({"51 face 1","52 face 2","55 face 5"}),
                    "face loops: "+lines(r.groups[1].items).join(", "));
            bool chains=true; for(const auto &i:r.groups[1].items) chains&=i.detail.contains(u'6');
            u.check(chains,"each face chain passes vertex 6");
            u.check(r.groups[2].items.isEmpty(),"no read command names vertex 6");
        }
    }
    {   // Edge 10: faces 1 (+10) and 2 (-10).
        const auto r=referencesFor(ix,ix.rows[ix.findElement(SymbolKind::Edge,10)].symbol);
        u.check(r.groups.size()==2 && lines(r.groups[0].items)==QStringList({"51 face 1","52 face 2"}),
                "edge 10 is on faces 1 and 2");
        if(r.groups.size()==2 && r.groups[0].items.size()==2)
            u.check(r.groups[0].items[0].detail.startsWith("+10") && r.groups[0].items[1].detail.startsWith(QString::fromUtf8("−10")),
                    "with their signs: "+r.groups[0].items[1].detail);
    }
    {   // A parameter: uses outside read, then in read.
        const auto r=referencesFor(ix,ix.findSymbol(SymbolKind::Parameter,"angle"));
        u.check(r.valid && r.groups.size()==2 && r.groups[0].items.size()==1 && r.groups[0].items[0].line==8,
                "angle is used once in the header (line 9)");
        u.check(r.groups.size()==2 && r.groups[1].items.size()==4,"and four times in read");
    }
    u.check(includeAt(R"(read "extra.cmd" // more)",3)=="extra.cmd","read \"file\" names the file");
    u.check(includeAt(R"(  #include "walls.inc")",0)=="walls.inc","#include names the file");
    u.check(includeAt("gogo := { g 5 }",3).isEmpty(),"other lines name no file");
}
