#include "unit.h"
#include "mcp/regimerun.h"
#include "mcp/tools_channel.h"
#include "mcp/schema.h"
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTimer>
using namespace Mcp;
using namespace Fluid;
namespace {
QJsonObject fakeResult(const QString &family,double theta){
    QJsonArray rows,points;const bool drop=family=="drop";const int n=drop?7:9;
    for(int k=0;k<n;++k){
        const double v=drop?.5+.5*k:2+.5*k,e=drop?1+.2*v:3-.5*v;const auto dump=QString("%1-%2-%3.dmp").arg(family).arg(theta).arg(k);
        rows.append(QJsonObject{{"dump",dump},{"signature","s"},{"run_id",dump},{"free_area",QString::number(v)},{"wetted_area",QString::number(v/2)},{"pressure","1"},{"lambda_min","0.5"},{"neutral",0},{"events",drop&&k==n-1?QJsonArray{"mirror_touch"}:QJsonArray{}}});
        points.append(QJsonObject{{"v",QString::number(v,'g',17)},{"dump",dump},{"class",drop?"Drop":"Plug"},{"energy",QString::number(e,'g',17)},{"negative",0}});
    }
    const QJsonArray boundaries{QJsonObject{{"v_ok",drop?"3.5":"6"},{"v_fail",drop?"3.51":"6.01"},{"cause","unstable"},{"terminal",true},{"from","A"},{"to",""}}};
    return {{"state","done"},{"rows",rows},{"branches",QJsonArray{QJsonObject{{"direction",1},{"points",points},{"boundaries",boundaries}}}}};
}
RegimeSettings settings(){
    RegimeSettings s;s.families={"plug","drop"};s.angles="30, 60";s.derived["split"]="split:drop";s.seedVolumes={{"plug","3"},{"drop","1"}};s.vFrom="0.5";s.vTo="6";s.vStep="0.1";s.geometryParameter="ar";s.geometryValues="1, 2";return s;
}
RegimeOutcome drive(const QVector<RegimeJob> &items,int engines,bool cancel,int *peak=nullptr){
    JobManager jobs;QEventLoop loop;RegimeOutcome out;int active=0,calls=0;QString id;
    id=jobs.start("test",{},[&](JobHandle &job){
        driveRegimeMap(jobs,job,items,engines,[&](const RegimeJob &item,RegimeProgress progress,std::function<void(QJsonObject,QString)> done)->std::function<void()>{
            ++active;++calls;if(peak)*peak=std::max(*peak,active);progress(1,0);if(cancel&&calls==2)jobs.cancel(id);
            QTimer::singleShot(1,&jobs,[&active,item,done,cancel,&job]{--active;if(cancel&&job.cancelled())done(fakeResult(item.family,item.theta),"Cancelled");else done(fakeResult(item.family,item.theta),{});});
            return {};
        },[&](RegimeOutcome o){out=o;job.finish({});loop.quit();});
    });
    QTimer::singleShot(5000,&loop,&QEventLoop::quit);loop.exec();return out;
}
}
UNIT_SUITE(regimerun){
    QString why;auto s=settings();const auto items=regimeJobs(s,&why);
    u.check(why.isEmpty()&&items.size()==8,"2 geometries x 2 families x 2 angles");
    u.check(items[0].geometry=="1"&&!items[0].split&&items[2].family=="drop"&&items[2].split,"split family marked for the mirror");
    auto bad=s;bad.angles="100";u.check(regimeJobs(bad,&why).isEmpty()&&why.contains("wetting"),"non-wetting angle refused");why.clear();
    bad=s;bad.seedVolumes.remove("drop");u.check(regimeJobs(bad,&why).isEmpty()&&why.contains("seed"),"family without seeds refused");why.clear();
    u.near(regimeEstimate(s,8,&why),8*(55+4*std::log2(10.)),1e-9,"point estimate");
    int peak=0;const auto full=drive(items,2,false,&peak);
    u.check(full.complete&&full.finished==8&&peak<=2&&peak>0,"jobs run within the engine limit");
    u.check(full.points.size()==4*(9+7)&&full.boundaries.size()==8,"accepted points and boundaries collected");

    QTemporaryDir tmp;Policy policy;policy.addRoot(tmp.path(),true);EnginePool pool(policy,[]()->HeadlessWorkspace *{return nullptr;});SessionManager sessions(pool,policy,tmp.path());JobManager jobs;ToolRegistry tools;
    auto design=FluidDesign::empty();design.id=Authoring::newAuthorId();auto single=s;single.geometryParameter.clear();single.geometryValues.clear();single.angles="30";
    const auto simple=drive(regimeJobs(single,&why),1,false);const auto folder=tmp.path()+"/existence";
    u.check(writeRegimeExistence(sessions,folder,design,single,simple,&why),"existence tables written: "+why);
    u.check(QFile::exists(folder+"/points.csv")&&QFile::exists(folder+"/boundaries.csv")&&!QFile::exists(folder+"/winners.csv"),"no winners after the existence stage");
    QFile sidecar(folder+"/points.csv.json");sidecar.open(QIODevice::ReadOnly);const auto meta=QJsonDocument::fromJson(sidecar.readAll()).object();sidecar.close();
    u.check(meta.value("complete")==QJsonValue(true)&&meta.value("design_sha256").toString()==design.sha256Hex(),"sidecar names design and completeness");
    QFile csv(folder+"/points.csv");csv.open(QIODevice::ReadOnly);const auto reread=regimePointsFromCsv(csv.readAll());csv.close();
    u.check(reread.size()==simple.points.size()&&reread[0].energy==simple.points[0].energy&&reread.last().events==simple.points.last().events,"points table round trip");

    auto other=design;other.name="other";QJsonObject summary;
    u.check(!regimeEnergyStage(sessions,folder,other,single,&summary,&why)&&why.contains("different design"),"foreign existence output refused");why.clear();
    u.check(regimeEnergyStage(sessions,folder,design,single,&summary,&why),"energy stage: "+why);
    QFile wfile(folder+"/winners.csv");wfile.open(QIODevice::ReadOnly);const auto table=QString::fromUtf8(wfile.readAll());wfile.close();
    auto row=[&](const QString &v)->QString{for(const auto &line:table.split('\n'))if(line.contains("\"30\",\""+v+"\","))return line;return {};};
    u.check(row("1").contains("\"Drop\""),"drop alone at v=1");
    u.check(row("2").contains("\"Drop\"")&&row("2").contains("\"plug\""),"drop beats plug at v=2");
    u.check(row("3").contains("\"Plug\""),"plug wins at v=3");
    u.check(summary.value("winners").toInt()>0&&summary.value("ranges").toArray().size()==3,"summary carries family ranges including the split");
    registerChannelJobTools(tools,sessions,pool,jobs); const auto *tool=tools.find("regime_map_run");
    u.check(tool!=nullptr,"regime tool registered"); if(!tool) return;
    const auto alternatives=tool->outputSchema.value("anyOf").toArray();
    u.check(tool->outputSchema.value("type")=="object"&&alternatives.size()==2,"output accepts job or synchronous summary");
    if(alternatives.size()!=2) return;
    auto energy=single; energy.stage="energy"; ToolResult energyReply; bool replied=false;
    tool->handler({{"design",design.toJson()},{"settings",energy.toJson()},{"existence",folder}},{},[&](ToolResult r){energyReply=r;replied=true;});
    u.check(replied&&!energyReply.isError&&energyReply.structured==summary,"energy handler replies synchronously with the existing summary");
    u.check(validateArgs(alternatives[1].toObject(),energyReply.structured,&why),"energy summary matches advertised alternative: "+why);
    auto incomplete=summary; incomplete.remove("winners");
    u.check(!validateArgs(alternatives[1].toObject(),incomplete,&why),"summary requires winner count");
    auto extra=summary; extra["unexpected"]=true;
    u.check(!validateArgs(alternatives[1].toObject(),extra,&why),"summary rejects undeclared fields");
    JobRecord queued; queued.id="j-schema"; queued.kind="regime_map"; queued.state="queued";
    u.check(validateArgs(alternatives[0].toObject(),jobJson(queued,true),&why),"queued job retains its strict output schema");
    u.check(!validateArgs(alternatives[0].toObject(),summary,&why),"summary cannot masquerade as a job"); why.clear();
    QFile derived(folder+"/derived-points.csv");derived.open(QIODevice::ReadOnly);const auto splitPoints=regimePointsFromCsv(derived.readAll());derived.close();
    u.check(splitPoints.size()==6&&splitPoints[0].cls=="Split sleeve"&&splitPoints.last().v==6,"split branch beside the inputs, mirror point skipped");

    int cancelPeak=0;const auto partial=drive(items,1,true,&cancelPeak);
    u.check(!partial.complete&&partial.finished<items.size()&&!partial.failures.isEmpty(),"cancel leaves partial output");
    const auto partialFolder=tmp.path()+"/partial";u.check(writeRegimeExistence(sessions,partialFolder,design,single,partial,&why),"partial tables written");
    QFile pside(partialFolder+"/points.csv.json");pside.open(QIODevice::ReadOnly);u.check(QJsonDocument::fromJson(pside.readAll()).object().value("complete")==QJsonValue(false),"partial sidecar says complete false");pside.close();
    u.check(!regimeEnergyStage(sessions,partialFolder,design,single,&summary,&why)&&why.contains("partial"),"energy stage refuses partial output");why.clear();

    ToolResult result;auto wide=single;wide.vStep="0.001";wide.vMinStep="0.0001";auto tooBig=design;tooBig.regime=wide;
    Feature plug;plug.id="plug";plug.kind=FeatureKind::FluidShape;Feature drop=plug;drop.id="drop";tooBig.features={plug,drop};
    runRegimeMap(tools,sessions,pool,jobs,{{"design",tooBig.toJson()}},{},[&](ToolResult r){result=r;});
    u.check(result.isError&&result.structured.value("needs_confirmation")==QJsonValue(true)&&result.structured.value("kind")==QJsonValue("over_budget"),"budget asks for confirmation");
    // S4: the typed first answer names its kind and matches the tool reply.
    const auto over=startRegimeMap(tools,sessions,pool,jobs,{{"design",tooBig.toJson()}},{});
    u.check(over.kind==RegimeStart::NeedsConfirmation&&over.job.isEmpty()&&over.result.structured==result.structured,"typed start: over budget needs confirmation, starts no job");
    const auto refusedStart=startRegimeMap(tools,sessions,pool,jobs,{{"design",QJsonObject{{"features","x"}}}},{});
    u.check(refusedStart.kind==RegimeStart::Refused&&refusedStart.result.isError&&refusedStart.job.isEmpty(),"typed start: invalid design is refused");
    const auto done=startRegimeMap(tools,sessions,pool,jobs,{{"design",design.toJson()},{"settings",energy.toJson()},{"existence",folder}},{});
    u.check(done.kind==RegimeStart::Completed&&!done.result.isError&&done.result.structured==summary&&done.job.isEmpty(),"typed start: energy stage completes without a job");
}
