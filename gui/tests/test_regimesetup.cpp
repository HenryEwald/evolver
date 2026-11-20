#include "unit.h"
#include "fluid/regimesetup.h"
#include "mcp/regimerun.h"
#include <QEventLoop>
#include <QJsonArray>
#include <QTimer>
#include <cmath>
#include <tuple>
using namespace Fluid;
namespace {
FluidDesign design(){
    auto d=FluidDesign::empty();d.id=Authoring::newAuthorId();
    for(const auto &[id,shape,volume]:QVector<std::tuple<QString,QString,QString>>{{"drop1","drop","1.5"},{"plug1","plug","V0"}}){Feature f;f.id=id;f.name=shape;f.kind=FeatureKind::FluidShape;f.dims={{"shape",shape},{"volume",volume}};d.features.append(f);}
    Feature wall;wall.id="wall";wall.kind=FeatureKind::Extrude;d.features.append(wall);
    d.parameters.append({"p1","AR","1.5",false});d.parameters.append({"p2","theta","30",true});return d;
}
QJsonObject fakeResult(double v){
    const QJsonArray points{QJsonObject{{"v",QString::number(v)},{"dump","a.dmp"},{"class","Drop"},{"energy","1"},{"negative",0}},QJsonObject{{"v",QString::number(v+.5)},{"dump","b.dmp"},{"class","Drop"},{"energy","2"},{"negative",0}}};
    const QJsonArray boundaries{QJsonObject{{"v_ok","2"},{"v_fail","2.01"},{"cause","unstable"},{"terminal",true}}};
    return {{"state","done"},{"rows",QJsonArray{}},{"branches",QJsonArray{QJsonObject{{"direction",1},{"points",points},{"boundaries",boundaries}}}}};
}
}
UNIT_SUITE(regimesetup){
    const auto d=design();QString why;RegimeSettings s;
    u.check(regimeFamilyShapes(d).size()==2&&regimeGeometryCandidates(d)==QStringList{"AR"},"shapes and non-runtime parameters offered");
    u.check(setRegimeField(s,d,"family:plug1","1",&why)&&setRegimeField(s,d,"family:drop1","1",&why),"families checked: "+why);
    u.check(s.families==QStringList({"drop1","plug1"}),"families keep document order");
    u.check(s.seedVolumes.value("drop1")=="1.5"&&s.seedVolumes.value("plug1")=="1","seed default from a numeric shape volume, else 1");
    u.check(setRegimeField(s,d,"derived:drop1","1",&why)&&s.derived.value("split_drop1")=="split:drop1","split sleeve from a drop");
    u.check(!setRegimeField(s,d,"derived:plug1","1",&why)&&why.contains("Drop"),"split refused for a plug");why.clear();
    u.check(setRegimeField(s,d,"family:drop1","0",&why)&&!s.families.contains("drop1")&&!s.seedVolumes.contains("drop1")&&s.derived.isEmpty(),"unchecking a family drops its seeds and split");
    auto before=s;
    u.check(!setRegimeField(s,d,"angles","10:10:90",&why)&&why.contains("wetting")&&s.angles==before.angles,"non-wetting angle refused, settings unchanged");why.clear();
    u.check(setRegimeField(s,d,"angles","20, 40",&why)&&s.angles=="20, 40","angle list");
    u.check(!setRegimeField(s,d,"v_min_step","0.5",&why)&&s.vMinStep=="0.01","min step above step refused");why.clear();
    u.check(!setRegimeField(s,d,"v_to","0.1",&why),"empty volume range refused");why.clear();
    u.check(!setRegimeField(s,d,"geometry_parameter","theta",&why)&&why.contains("non-runtime"),"runtime parameter refused as geometry");why.clear();
    u.check(setRegimeField(s,d,"geometry_parameter","AR",&why)&&setRegimeField(s,d,"geometry_values","1:0.5:2",&why)&&s.geometryValues=="1:0.5:2","geometry parameter and values");
    u.check(!setRegimeField(s,d,"seeds:plug1","2, -1",&why),"negative seed refused");why.clear();
    u.check(setRegimeField(s,d,"event:mirror_touch","0",&why)&&s.events.value("mirror_touch",true)==false,"event off");
    u.check(setRegimeField(s,d,"event:mirror_touch","1",&why)&&s.events.isEmpty(),"event back on leaves no key (absent = on)");
    u.check(!setRegimeField(s,d,"event:range_end","0",&why),"range_end is not a switch");why.clear();
    u.check(!setRegimeField(s,d,"stage","winners",&why)&&setRegimeField(s,d,"stage","energy",&why)&&s.stage=="energy","stage values");
    RegimeSettings round;u.check(setRegimeField(round,d,"family:plug1","1",&why)&&setRegimeField(round,d,"family:plug1","0",&why)&&round.isDefault(),"check then uncheck returns the default (no JSON)");

    // Estimate: 3 geometry values x 1 family x 2 angles; (7-0.2)/0.1 + 4 log2(10) points each.
    s.stage="existence";auto e=regimeRunEstimate(s,200);
    u.check(e.why.isEmpty()&&e.jobs==6,"estimate jobs: "+e.why);u.near(e.points,6*(68+4*std::log2(10.)),1e-6,"estimate points");u.check(e.overBudget,"over the 200-point budget");
    u.check(!regimeRunEstimate(s,100000).overBudget,"within a larger budget");
    u.check(!regimeRunEstimate(RegimeSettings{},200).why.isEmpty(),"no family: no estimate");
    auto withRegime=d;withRegime.regime=s;u.check(regimeRunDesign(withRegime).sha256Hex()==regimeRunDesign(d).sha256Hex(),"run design hash ignores the regime block");

    // Progress rows from the driver's messages.
    QVector<RegimeProgressRow> rows;
    u.check(regimeProgressUpdate(rows," plug1 theta 30 V* 1.25 points 3")&&rows.size()==1&&rows[0].geometry.isEmpty()&&rows[0].haveV&&rows[0].v==1.25&&rows[0].points==3&&!rows[0].done,"running row without geometry");
    u.check(regimeProgressUpdate(rows,"1.5 plug1 theta 60 V* 2 points 0")&&rows.size()==2,"second job adds a row");
    u.check(regimeProgressUpdate(rows," plug1 theta 30 done points 7 boundaries 2")&&rows.size()==2&&rows[0].done&&rows[0].points==7&&rows[0].boundaries==2,"finished row");
    u.check(regimeProgressUpdate(rows," plug1 theta 30 V* 9 points 1")&&rows[0].v==1.25,"late running message does not reopen a finished row");
    u.check(!regimeProgressUpdate(rows,"Regime map queued")&&rows.size()==2,"other messages ignored");
    RegimePoint p;p.family="plug1";p.theta=30;p.v=2;auto q=p;q.v=3;RegimeBoundary b;b.family="plug1";b.theta=30;RegimeBoundary c=b;c.theta=60;
    const auto tables=regimeProgressFromTables({p,q},{b,c});
    u.check(tables.size()==2&&tables[0].points==2&&tables[0].v==3&&tables[0].boundaries==1&&tables[1].points==0&&tables[1].boundaries==1&&tables[1].done,"rows from finished tables");

    // A fake run through the job stack: the panel's parser sees each job's rows.
    Mcp::JobManager jobs;QEventLoop loop;QVector<RegimeProgressRow> live;QString id;
    QVector<Mcp::RegimeJob> items{{"","plug1",30,{1},false},{"","plug1",60,{1},false}};
    id=jobs.start("test",{},[&](Mcp::JobHandle &job){
        Mcp::driveRegimeMap(jobs,job,items,1,[&](const Mcp::RegimeJob &,Mcp::RegimeProgress progress,std::function<void(QJsonObject,QString)> done)->std::function<void()>{
            progress(1.5,1);regimeProgressUpdate(live,jobs.status(id)->message);
            QTimer::singleShot(1,&jobs,[&,done]{done(fakeResult(1),{});regimeProgressUpdate(live,jobs.status(id)->message);});
            return {};
        },[&](Mcp::RegimeOutcome){job.finish({});loop.quit();});
    });
    QTimer::singleShot(5000,&loop,&QEventLoop::quit);loop.exec();
    u.check(live.size()==2&&live[0].done&&live[1].done&&live[0].points==2&&live[0].boundaries==1&&live[1].theta==60&&live[0].haveV&&live[0].v==1.5,"fake run: one finished row per job with accepted points and boundaries");
}
UNIT_SUITE(regimesetupRetry){
    // A job refused by the interactive host's generation limit is requeued, not failed.
    Mcp::JobManager jobs;QEventLoop loop;Mcp::RegimeOutcome out;int calls=0;
    QVector<Mcp::RegimeJob> items{{"","plug1",30,{1},false},{"","plug1",60,{1},false}};
    jobs.start("test",{},[&](Mcp::JobHandle &job){
        Mcp::driveRegimeMap(jobs,job,items,2,[&](const Mcp::RegimeJob &item,Mcp::RegimeProgress,std::function<void(QJsonObject,QString)> done)->std::function<void()>{
            const bool busy=item.theta==30&&++calls<3;
            QTimer::singleShot(1,&jobs,[done,busy]{if(busy)done({{"state","failed"},{"rows",QJsonArray{}}},"Design generation busy; retry after the current requests");else done(fakeResult(1),{});});
            return {};
        },[&](Mcp::RegimeOutcome o){out=o;job.finish({});loop.quit();});
    });
    QTimer::singleShot(20000,&loop,&QEventLoop::quit);loop.exec();
    u.check(out.complete&&out.failures.isEmpty()&&out.finished==2&&out.points.size()==4&&calls==3,"busy job retried until it runs; outcome complete");
}
