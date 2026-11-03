#include "unit.h"
#include "fluid/regimeview.h"
using namespace Fluid;
UNIT_SUITE(regimeview){
    QVector<RegimePoint> points;
    for(double v:{1.0,1.5,2.0,3.0}){RegimePoint p;p.geometry="1.5";p.family="plug";p.theta=30;p.v=v;p.dump=QString("v%1.dmp").arg(v);points.append(p);}
    RegimePoint other=points[0];other.geometry="2";other.v=9;points.append(other);
    RegimePoint drop=points[0];drop.family="drop";drop.theta=60;drop.v=0.5;points.append(drop);
    QVector<RegimeBoundary> bounds;
    const auto bound=[&](QString family,double theta,double ok,double fail,QString cause,bool terminal=true){RegimeBoundary b;b.geometry="1.5";b.family=family;b.theta=theta;b.vOk=ok;b.vFail=fail;b.cause=cause;b.terminal=terminal;bounds.append(b);};
    bound("plug",30,1,0.99,"self_proximity");bound("plug",30,3,3.01,"unstable");bound("plug",30,2,2.01,"class_change",false);bound("plug",30,0.2,0.1,"wall_touch");
    bound("sleeve",30,0,0,"no_seed");
    const auto rows=regimeExistenceRows(points,bounds,"1.5");
    u.check(rows.size()==3,"one row per family and theta of the geometry value");
    const auto *plug=&rows[1];u.check(rows[0].family=="drop"&&plug->family=="plug"&&rows[2].family=="sleeve","rows sorted by family, then theta");
    u.check(plug->exists&&plug->vLow==1&&plug->vHigh==3&&plug->points==4,"plug range from accepted points");
    u.check(plug->lowCause=="self_proximity"&&plug->highCause=="unstable","causes from the nearest downward and upward terminal boundaries");
    u.check(rows[0].lowCause=="range_end"&&rows[0].highCause=="range_end","no boundary: range_end");
    u.check(!rows[2].exists&&rows[2].lowCause=="no_seed","family that never started");
    u.check(regimeGeometryValues(points,bounds,{})==QStringList({"1.5","2"}),"geometry values sorted numerically");

    // Trace mapping: header names choose the columns, curves split polylines.
    auto t=regimeTraceFromCsv("\"theta [deg]\",\"V* [1]\",\"curve\"\n30,2,a\n40,2.5,a\n30,4,b\n50,4.5,b\n");
    u.check(t.why.isEmpty()&&t.lines.size()==2,"two curves");
    u.check(t.lines[0].size()==2&&t.lines[0][0]==QPointF(2,30)&&t.lines[1][1]==QPointF(4.5,50),"x = V*, y = theta even when theta is the first column");
    t=regimeTraceFromCsv("\"x [1]\",\"y [1]\"\n1,10\n2,20\n,\n3,30\n");
    u.check(t.lines.size()==2&&t.lines[0][1]==QPointF(2,20)&&t.lines[1][0]==QPointF(3,30),"unnamed columns: first two; a blank row breaks the line");
    u.check(!regimeTraceFromCsv("\"V\",\"theta\"\n").why.isEmpty(),"empty trace refused");

    // Winners round trip and nearest point.
    RegimeWinner w;w.geometry="1.5";w.theta=30;w.v=2;w.cls="Plug";w.family="plug";w.runnerUp="Drop";w.margin=0.125;w.tie=true;w.candidates=2;
    const auto back=regimeWinnersFromCsv(regimeWinnersCsv({w}));
    u.check(back.size()==1&&back[0].cls=="Plug"&&back[0].tie&&back[0].margin==0.125&&back[0].candidates==2&&back[0].theta==30,"winners table round trip");
    u.check(regimeNearestPoint(points,"1.5","plug",30,1.6)==1,"nearest accepted point on the branch");
    u.check(regimeNearestPoint(points,"1.5","",59,0)==5,"any family: nearest theta first");
    u.check(regimeNearestPoint(points,"3","plug",30,1)==-1,"no point for another geometry");
}
