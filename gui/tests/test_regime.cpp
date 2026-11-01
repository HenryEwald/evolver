#include "unit.h"
#include "fluid/regime.h"
#include <cmath>
using namespace Fluid;
namespace {
RegimePoint point(const QString &family,const QString &cls,double v,double energy){RegimePoint p;p.geometry="g";p.family=family;p.cls=cls;p.theta=30;p.v=v;p.energy=energy;p.freeArea=v;p.wettedArea=v/2;return p;}
const RegimeWinner *at(const QVector<RegimeWinner> &all,double v){for(const auto &w:all)if(std::fabs(w.v-v)<1e-9)return &w;return nullptr;}
}
UNIT_SUITE(regime){
    RegimeSettings defaults;u.check(defaults.isDefault()&&defaults.toJson().isEmpty(),"default settings are empty");
    auto design=FluidDesign::empty();u.check(!design.toJson().contains("regime"),"default regime omitted");
    auto s=defaults;s.families={"a","b"};s.stage="energy";s.derived["Split"]="split:a";s.seedVolumes["a"]="1, 2";s.events["wall_touch"]=false;s.tie="1e-5";s.geometryParameter="ar";s.geometryValues="1, 2";
    design.regime=s;QString why;const auto loaded=FluidDesign::fromJson(design.toJson(),&why);
    u.check(loaded&&loaded->regime.toJson()==s.toJson()&&loaded->regime.stage=="energy"&&loaded->regime.derived.value("Split")=="split:a","regime JSON round trip");
    for(const auto &bad:QVector<QJsonObject>{{{"stage","later"}},{{"derived",QJsonObject{{"x","other"}}}},{{"families","a"}},{{"events",QJsonObject{{"wall_touch","no"}}}}})
        u.check(!RegimeSettings::fromJson(bad,&why),"malformed regime refused");
    u.check(parseNumberList("10:10:80",&why).value_or(QVector<double>{}).size()==8,"range list");
    u.check(parseNumberList("1, 1.5, 3",&why).value_or(QVector<double>{}).size()==3,"comma list");
    u.check(!parseNumberList("1:0:2",&why),"zero step refused");u.check(!parseNumberList("1, x",&why),"bad number refused");
    u.check(parseNumberList("0.5:0.1:6",&why).value_or(QVector<double>{}).size()==56,"inclusive end within 1e-9");

    QVector<RegimePoint> drop;for(int k=1;k<=20;++k){const double v=0.1*k;drop.append(point("drop","Drop",v,std::pow(v,0.8)));}
    drop[19].events={"mirror_touch"};
    const auto split=splitBranch(drop,"drop","split");u.check(split.size()==19,"mirror point skipped");
    bool shape=true,area=true;for(const auto &p:split){shape&=std::fabs(p.energy-2*std::pow(p.v/2,0.8))<1e-12&&p.cls=="Split sleeve"&&p.family=="split";area&=std::fabs(p.freeArea-p.v)<1e-12;}
    u.check(shape,"split energy 2(v/2)^0.8");u.check(area,"split areas doubled");
    auto both=drop;both+=split;bool loses=true;for(const auto &w:regimeWinners(both,*parseNumberList("0.2:0.1:2",&why),1e-6))loses&=w.family=="drop";
    u.check(loses,"concave split never beats the single drop");
    QVector<RegimeBoundary> edges;RegimeBoundary up;up.geometry="g";up.family="drop";up.theta=30;up.vOk=1.9;up.vFail=2.1;up.cause="unstable";edges.append(up);
    auto down=up;down.vOk=.1;down.vFail=.05;edges.append(down);
    const auto mirrored=splitBoundaries(drop,edges,"drop","split");
    u.check(mirrored.size()==1&&mirrored[0].cause=="mirror_touch"&&std::fabs(mirrored[0].vFail-4)<1e-12&&std::fabs(mirrored[0].vOk-3.8)<1e-12,"first mirror point bounds the split");
    auto clean=drop;clean[19].events.clear();const auto upper=splitBoundaries(clean,edges,"drop","split");
    u.check(upper.size()==1&&upper[0].cause=="unstable"&&std::fabs(upper[0].vOk-3.8)<1e-12&&std::fabs(upper[0].vFail-4.2)<1e-12,"upper boundary doubled, down boundary ignored");

    QVector<RegimePoint> pts;for(int k=0;k<=8;++k){const double v=2+.5*k;pts.append(point("plug","Plug",v,3-.5*v));}
    for(int k=0;k<=7;++k){const double v=.5+.5*k;pts.append(point("drop","Drop",v,1+.2*v));}
    const auto winners=regimeWinners(pts,*parseNumberList("0.5:0.1:6",&why),1e-6);
    const auto *one=at(winners,1),*two=at(winners,2),*three=at(winners,3),*five=at(winners,5),*a=at(winners,2.8),*b=at(winners,2.9);
    u.check(one&&one->family=="drop"&&one->candidates==1,"v=1 only the drop");
    u.check(two&&two->family=="drop"&&two->candidates==2&&two->runnerUp=="plug"&&std::fabs(two->margin-.6)<1e-12,"v=2 drop wins");
    u.check(three&&three->family=="plug"&&three->cls=="Plug","v=3 plug wins");
    u.check(a&&b&&a->family=="drop"&&b->family=="plug","winner changes between 2.8 and 2.9");
    u.check(five&&five->family=="plug"&&five->candidates==1,"v=5 only the plug");
    QVector<RegimePoint> equal{point("x","A",1,2),point("y","B",1,2+1e-6)};const auto tied=regimeWinners(equal,{1.},1e-6);
    u.check(tied.size()==1&&tied[0].tie,"equal within tolerance is a tie");
    QVector<RegimePoint> distinct{point("x","A",1,2),point("y","B",1,2.1)};u.check(!regimeWinners(distinct,{1.},1e-6)[0].tie,"clear margin is no tie");

    const auto csvPoints=regimePointsCsv(pts).split('\n'),csvEdges=regimeBoundariesCsv(edges).split('\n'),csvWinners=regimeWinnersCsv(winners).split('\n');
    u.check(csvPoints[0].contains("theta [deg]")&&csvPoints.size()==pts.size()+2,"points csv");
    u.check(csvEdges[0].contains("v_ok [volume]")&&csvEdges.size()==edges.size()+2,"boundaries csv");
    u.check(csvWinners[0].contains("margin [energy]")&&csvWinners.size()==winners.size()+2,"winners csv");
    const auto sidecar=regimeSidecar("points",design,s);
    u.check(sidecar.value("design_sha256").toString()==design.sha256Hex()&&sidecar.value("settings").toObject()==s.toJson()&&sidecar.contains("units"),"sidecar provenance");
}
