#include "unit.h"
#include "fluid/regimeplot.h"
#include <cmath>
using namespace Fluid;
UNIT_SUITE(regimeplot){
    // 3 angles x 4 volumes; one tie at (30, 2).
    QVector<RegimeWinner> winners;
    for(double theta:{20.0,30.0,50.0})for(double v:{1.0,2.0,3.0,5.0}){RegimeWinner w;w.geometry="1.5";w.theta=theta;w.v=v;w.cls=v<3?"Drop":"Plug";w.tie=theta==30&&v==2;w.runnerUp=w.tie?"Plug":"";winners.append(w);}
    RegimeWinner other=winners[0];other.geometry="2";winners.append(other);
    auto m=regimePlotModel({},{},winners,"1.5");
    u.check(m.cells.size()==12,"3 x 4 cells for one geometry value");
    const auto at=[&](double theta,double v)->const RegimeCell *{for(const auto &c:m.cells)if(c.theta==theta&&c.v==v)return &c;return nullptr;};
    const auto *c=at(30,2);u.check(c&&c->tie,"tie cell flagged");
    u.near(c->rect.left(),1.5,1e-12,"cell spans to the midpoint of its left neighbour");u.near(c->rect.right(),2.5,1e-12,"and of its right neighbour");
    u.near(c->rect.top(),25,1e-12,"row starts midway to the lower angle");u.near(c->rect.bottom(),40,1e-12,"row ends midway to the upper angle");
    const auto *end=at(50,5);u.near(end->rect.right(),6,1e-12,"last column extends half its spacing");u.near(end->rect.bottom(),60,1e-12,"top row extends half its spacing");
    const auto *first=at(20,1);u.near(first->rect.left(),0.5,1e-12,"first column extends half its spacing");
    u.near(m.range.left(),0.5,1e-12,"x range");u.near(m.range.right(),6,1e-12,"x range end");u.near(m.range.top(),15,1e-12,"y range");u.near(m.range.bottom(),60,1e-12,"y range end");
    u.check(m.legend==QStringList({"Plug","Drop","Tie"}),"legend in fixed class order, then Tie");
    u.check(!at(30,2)->rect.intersects(at(30,3)->rect.adjusted(1e-9,0,0,0)),"neighbour cells do not overlap");

    // Boundaries: grouped by family and cause, sorted by theta, x the bracket midpoint.
    QVector<RegimeBoundary> bounds;
    for(double theta:{50.0,20.0,30.0}){RegimeBoundary b;b.geometry="1.5";b.family="plug";b.cause="unstable";b.theta=theta;b.vOk=4;b.vFail=4.2;bounds.append(b);}
    RegimeBoundary wall=bounds[0];wall.cause="wall_touch";wall.vOk=1;wall.vFail=1.1;bounds.append(wall);
    RegimeBoundary seedless=bounds[0];seedless.cause="no_seed";seedless.vOk=0;seedless.vFail=0;bounds.append(seedless);
    RegimeBoundary soft=bounds[0];soft.terminal=false;soft.cause="class_change";bounds.append(soft);
    m=regimePlotModel({},bounds,winners,"1.5");
    u.check(m.boundaries.size()==2,"one line per family and cause; no_seed and non-terminal skipped");
    const auto &line=m.boundaries[0];u.check(line.cause=="unstable"&&line.points.size()==3&&line.points[0].y()==20&&line.points[1].y()==30&&line.points[2].y()==50,"boundary sorted by theta");
    u.near(line.points[0].x(),4.1,1e-12,"x = (vOk + vFail)/2");

    // Hit testing in pixels.
    m.area=QRectF(0,0,550,450);   // x 0.5..6 -> 0..550 (100 px per V*), theta 15..60 -> 450..0 (10 px per degree)
    const auto px=[&](double v,double theta){return m.toScreen({v,theta});};
    u.near(px(0.5,15).x(),0,1e-9,"range corner maps to the area corner");u.near(px(0.5,15).y(),450,1e-9,"theta grows upward");
    auto h=m.hit(px(2,30));u.check(h.cell>=0&&m.cells[h.cell].theta==30&&m.cells[h.cell].v==2&&h.boundary<0,"click inside a cell selects it");
    h=m.hit(px(4.1,30)+QPointF(5,0));u.check(h.boundary==0,"boundary within 6 px wins over the cell");
    h=m.hit(px(4.1,30)+QPointF(8,0));u.check(h.boundary<0&&h.cell>=0,"boundary beyond 6 px: the cell");
    h=m.hit(QPointF(700,700));u.check(h.cell<0&&h.boundary<0&&h.band<0,"outside: nothing");
    const auto back=m.toData(px(3.3,42));u.near(back.x(),3.3,1e-12,"toData inverts toScreen");u.near(back.y(),42,1e-12,"toData inverts toScreen in theta");

    // Existence stage: no winners, bands per family.
    QVector<RegimePoint> points;for(double v:{1.0,1.5,2.5}){RegimePoint p;p.geometry="1.5";p.family="drop";p.theta=30;p.v=v;points.append(p);}
    RegimePoint plug=points[0];plug.family="plug";plug.v=3;points.append(plug);
    m=regimePlotModel(points,{},{},"1.5");
    u.check(m.cells.isEmpty()&&m.bands.size()==2&&m.legend==QStringList({"drop","plug"}),"existence bands per family");
    u.check(m.bands[0].vLow==1&&m.bands[0].vHigh==2.5&&m.bands[0].rect.bottom()<=m.bands[1].rect.top()+1e-12,"band range; families stacked within the row");
    u.check(regimeClassColor("Plug",false)!=regimeClassColor("Drop",false)&&regimeClassColor("Unclassified",true).isValid()&&regimeClassMark("Split sleeve")=="SS","class colours and marks");
}
UNIT_SUITE(regimeplotDirections){
    // A lower and an upper limit with one cause are two lines, not one zigzag.
    QVector<RegimeBoundary> b;const auto add=[&](double theta,double ok,double fail){RegimeBoundary x;x.geometry="";x.family="plug";x.cause="unstable";x.theta=theta;x.vOk=ok;x.vFail=fail;b.append(x);};
    add(30,2.3,2.25);add(30,3.4,3.45);add(60,5.4,5.5);
    const auto m=regimePlotModel({},b,{},"");
    u.check(m.boundaries.size()==2&&m.boundaries[0].cause=="unstable"&&m.boundaries[1].cause=="unstable","lower and upper limits split");
    int upper=-1;for(int i=0;i<m.boundaries.size();++i)if(m.boundaries[i].points.size()==2)upper=i;
    u.check(upper>=0&&m.boundaries[upper].points[0].x()>3&&m.boundaries[upper].points[1].y()==60,"upper line joins the two upper limits");
}
