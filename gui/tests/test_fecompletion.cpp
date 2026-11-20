// Editor workspace Task 13: context completion (D-238, plan 5.4).
#include "unit.h"
#include "ide/fecompletion.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonObject>

using namespace Ide;

namespace {
QString readFe(const QString &name)
{
    QFile f(QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/")+name);
    return f.open(QIODevice::ReadOnly)?QString::fromUtf8(f.readAll()):QString();
}
// The text with `line` (0-based) replaced, and the caret at its end.
QString withLine(const QString &text,int line,const QString &content)
{
    QStringList lines=text.split(u'\n');
    const bool cr=lines[line].endsWith(u'\r');
    lines[line]=content+(cr?QStringLiteral("\r"):QString());
    return lines.join(u'\n');
}
QStringList labels(const QVector<CompletionItem> &items,int n=8)
{
    QStringList out; for(int i=0;i<items.size() && i<n;++i) out<<items[i].label; return out;
}
const CompletionItem *find(const QVector<CompletionItem> &items,const QString &label)
{
    for(const auto &i:items) if(i.label==label) return &i;
    return nullptr;
}
}

UNIT_SUITE(fecompletion)
{
    const QString mound=readFe("mound.fe");
    // Card A: edge 13 (line 45) after `9 10 co`.
    {   const QString t=withLine(mound,44,"13   9 10 co");
        const auto ix=FeIndex::build(t,"mound.fe",false,1);
        const auto c=detectContext(t,ix,44,12);
        const auto items=complete(c,ix,{},{});
        u.check(c.expecting=="attribute:edge" && c.prefix=="co" && c.replaceBegin==10 && c.replaceEnd==12,
                "edge 13 after 9 10 co is an edge attribute slot: "+c.expecting);
        u.check(!items.isEmpty() && items[0].label=="constraint" && items[0].kindTag=="attr",
                "constraint comes first: "+labels(items).join(", "));
        u.check(find(items,"color") && !find(items,"density"),"color is offered, density is not");
    }
    {   const QString t=withLine(mound,44,"13   9 10 constraint ");
        const auto ix=FeIndex::build(t,"mound.fe",false,1);
        const auto c=detectContext(t,ix,44,int(QString("13   9 10 constraint ").size()));
        const auto items=complete(c,ix,{},{});
        u.check(c.expecting=="number:constraint" && items.size()==1 && items[0].label=="1" &&
                items[0].detail=="the table top (x3 = 0)",
                "after constraint: 1 with its comment and formula: "+(items.isEmpty()?QString():items[0].detail));
    }
    // Card B: quantity ... method fac.
    {   QString t=mound; t.replace("gravity_constant 0","quantity wet energy method fac");
        const auto ix=FeIndex::build(t,"mound.fe",false,1);
        const auto c=detectContext(t,ix,6,int(QString("quantity wet energy method fac").size()));
        const auto items=complete(c,ix,{},{});
        // Each item carries the element type from the catalog (facet_knot_energy
        // is a vertex method).
        const bool methods=!items.isEmpty() && std::all_of(items.begin(),items.end(),[](const CompletionItem &i) {
            return i.kindTag=="method" && i.label.startsWith("fac"); });
        const auto *knot=find(items,"facet_knot_energy");
        u.check(c.expecting=="method" && methods && knot && knot->detail.startsWith("VERTEX"),
                QString("method fac lists the fac* methods with their element tags (%1)").arg(items.size()));
        const auto *area=find(items,"facet_area"), *two=find(items,"facet_2form_integral"), *sq=find(items,"facet_2form_sq_integral");
        const QChar nabla(0x2207);
        u.check(area && area->detail==QString("FACET %1H").arg(nabla),"facet_area has gradient and Hessian marks");
        // src/quantity.c gives facet_2form_integral a Hessian; the method
        // without one is facet_2form_sq_integral (the mockup's card B differs).
        u.check(two && two->detail.endsWith(u'H') && sq && !sq->detail.endsWith(u'H'),
                "the H mark follows the engine table: "+(sq?sq->detail:QString()));
    }
    // A face row's reference slot: edges and their negatives.
    {   const QString t=withLine(mound,51,"2   2 11 ");
        const auto ix=FeIndex::build(t,"mound.fe",false,1);
        const auto c=detectContext(t,ix,51,9);
        const auto items=complete(c,ix,{},{});
        const auto *six=find(items,"6"), *minus=find(items,"-6");
        const QChar arrow(0x2192);
        u.check(c.expecting=="ref:edge" && items.size()==32,QString("a face row offers 16 edges and their negatives (%1)").arg(items.size()));
        u.check(six && six->detail==QString("6")+arrow+"7" && minus && minus->detail==QString("7")+arrow+"6",
                "edge 6 is 6->7 and -6 is 7->6");
    }
    {   const QString t=withLine(mound,33,"1   ");
        const auto ix=FeIndex::build(t,"mound.fe",false,1);
        const auto c=detectContext(t,ix,33,4);
        u.check(c.expecting=="ref:vertex" && complete(c,ix,{},{}).size()==12,"an edge row offers the 12 vertices");
    }
    // Read and script slots.
    {   const QString t=withLine(mound,61,"ref");
        const auto ix=FeIndex::build(t,"mound.fe",false,1);
        const auto c=detectContext(t,ix,61,3);
        const auto items=complete(c,ix,{},{});
        u.check(c.expecting=="command" && !items.isEmpty() && items[0].label=="refine","read after ref gives refine first: "+labels(items).join(", "));
    }
    {   const QString t=withLine(mound,61,"gog");
        const auto ix=FeIndex::build(t,"mound.fe",false,1);
        QJsonArray engine{QJsonObject{{"name","gogo_session"},{"kind","procedure"}}};
        const auto items=complete(detectContext(t,ix,61,3),ix,engine,{});
        u.check(labels(items,6)==QStringList({"gogo","gogo2","gogo3","gogo4","gogo5","gogo_session"}) &&
                items[0].kindTag=="proc" && items[5].rank==2,"file procedures, then published engine symbols: "+labels(items).join(", "));
    }
    {   const QString t=withLine(mound,61,"read \"mou");
        const auto ix=FeIndex::build(t,"mound.fe",false,1);
        const auto c=detectContext(t,ix,61,10);
        const auto items=complete(c,ix,{},{"cube.fe","mound.fe","mound_sweep.cmd"});
        u.check(c.expecting=="file" && c.prefix=="mou" && c.replaceBegin==6 && labels(items)==QStringList({"mound.fe","mound_sweep.cmd"}),
                "read \"mou lists mound_sweep.cmd: "+labels(items).join(", "));
    }
    {   const QString t=withLine(mound,61,"// ref");
        const auto ix=FeIndex::build(t,"mound.fe",false,1);
        u.check(detectContext(t,ix,61,6).expecting.isEmpty(),"nothing is offered in a comment");
    }
    {   const QString script="// sweep\nsweep := { g 5; }\nswe";
        const auto ix=FeIndex::build(script,"s.cmd",true,1);
        const auto items=complete(detectContext(script,ix,2,3),ix,{},{});
        u.check(!items.isEmpty() && items[0].label=="sweep","a .cmd script completes its procedures");
    }
    {   QString t=mound; t.replace("e3: 0 ","");
        const auto ix=FeIndex::build(t,"mound.fe",false,1);
        const auto c=detectContext(t,ix,13,0);
        const auto items=complete(c,ix,{},{});
        u.check(c.contextName=="constraint_block" && find(items,"e3") && find(items,"formula"),
                "a constraint block offers its parts and e1..e3");
    }
    // Budget: detection and candidates on mound and the largest fe/ file.
    for(const QString &name:{QStringLiteral("mound.fe"),QStringLiteral("channel-stadium-sector.fe")}) {
        const QString t=readFe(name);
        const auto ix=FeIndex::build(t,name,false,1);
        const int last=int(t.count(u'\n'));
        QElapsedTimer timer; timer.start();
        int n=0;
        for(int i=0;i<20;++i) n+=int(complete(detectContext(t,ix,last-1,0),ix,{},{}).size());
        u.check(n>0,QString("MEASURED %1: detect and complete %2 ms each").arg(name).arg(timer.elapsed()/20.0,0,'f',1));
    }
}
