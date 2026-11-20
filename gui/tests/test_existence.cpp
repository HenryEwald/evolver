#include "unit.h"
#include "mcp/existence.h"
#include "mcp/runstore.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <QTemporaryDir>
#include <QFile>
#include <cmath>
using namespace Mcp;
using namespace Fluid;
namespace {
StepOutcome model(double v,int index){
    StepOutcome o;o.dump=QString("v%1.dmp").arg(index);o.cls=v<2.2?"A":"B";o.energy=v;o.converged=true;o.negative=v<0.5||v>3.7?1:0;return o;
}
struct Result { QJsonObject output;QString why;QVector<ExistenceAttempt> attempts;QString state; };
Result run(ExistencePlan plan,std::function<void(const ExistenceAttempt &,JobManager &,const QString &)> hook={},std::function<std::optional<StepOutcome>(const ExistenceAttempt &)> override={}){
    JobManager jobs;QEventLoop loop;Result result;
    QString id;id=jobs.start("test",{},[&](JobHandle &job){
        driveExistence(jobs,job,plan,[&](const ExistenceAttempt &a,ExistenceReply done){
            result.attempts.append(a);if(hook)hook(a,jobs,id);
            QTimer::singleShot(0,&jobs,[=]{auto o=model(a.v,a.index);if(override)if(const auto x=override(a))o=*x;done(o,{{"class",o.cls},{"energy",o.energy}},{});});
        },[&](QJsonObject out,QString why){result.output=out;result.why=why;if(why.isEmpty())job.finish(out);else job.fail(why,out);loop.quit();});
    });
    QTimer::singleShot(5000,&loop,&QEventLoop::quit);loop.exec();
    const auto status=jobs.status(id);if(status)result.state=status->state;return result;
}
}
UNIT_SUITE(existence){
    ExistencePlan plan;plan.settings.vMin=0;plan.settings.vMax=10;plan.settings.step=0.25;plan.settings.minStep=0.01;plan.directions={1,-1};plan.seeds={1};
    auto both=run(plan);
    const auto branches=both.output.value("branches").toArray();
    u.check(both.output.value("state")==QJsonValue("done")&&branches.size()==2,"two branches finish");
    u.check(both.output.value("seed_v").toString()=="1","seed recorded");
    QStringList causes;for(const auto &b:branches)for(const auto &x:b.toObject().value("boundaries").toArray())causes<<x.toObject().value("cause").toString();
    u.check(causes.count("unstable")==2&&causes.count("class_change")==1,"both limits and the class change found");
    bool restored=true;int firstDown=-1;for(int i=0;i<both.attempts.size();++i)if(both.attempts[i].direction<0&&firstDown<0)firstDown=i;
    u.check(firstDown>0&&both.attempts[firstDown].restore=="v0.dmp","down branch restarts from the seed dump");
    for(int i=1;i<both.attempts.size();++i)if(!both.attempts[i].restore.isEmpty())restored&=both.attempts[i].restore.endsWith(".dmp");
    u.check(restored,"restore requests name recorded dumps");
    u.check(both.attempts.size()==both.output.value("attempts").toInt()&&both.output.value("rows").toArray().size()==both.attempts.size(),"every attempt retained");
    const auto compact=QJsonDocument(both.output).toJson(QJsonDocument::Compact);u.check(compact.size()<64*1024,"result stays compact");

    auto seeds=plan;seeds.seeds={9,1};
    auto second=run(seeds,{},[](const ExistenceAttempt &a)->std::optional<StepOutcome>{if(a.seed&&a.v==9){StepOutcome o;return o;}return {};});
    u.check(second.attempts[0].seed&&second.attempts[1].seed&&second.output.value("seed_v").toString()=="1","next seed tried after failure");
    auto none=run(seeds,{},[](const ExistenceAttempt &)->std::optional<StepOutcome>{return StepOutcome{};});
    u.check(none.output.value("state")==QJsonValue("no_seed")&&none.attempts.size()==2&&none.why.isEmpty(),"no acceptable seed ends with no_seed");
    auto seedOnly=plan; seedOnly.directions.clear(); seedOnly.maximum=1;
    const auto single=run(seedOnly);
    u.check(single.output.value("state")=="done"&&single.attempts.size()==1&&single.output.value("branches").toArray().isEmpty(),"seed-only records one accepted point without continuing");
    seedOnly.seeds={0.25};
    const auto rejected=run(seedOnly);
    u.check(rejected.output.value("state")=="no_seed"&&rejected.output.value("rows").toArray().size()==1,"seed-only retains failed stability evidence");

    auto cancelled=run(plan,[](const ExistenceAttempt &a,JobManager &jobs,const QString &id){if(a.index==3)jobs.cancel(id);});
    u.check(cancelled.output.value("state")==QJsonValue("cancelled")&&cancelled.attempts.size()==4,"cancel stops with the points so far");
    u.check(cancelled.output.value("rows").toArray().size()==4&&cancelled.output.value("branches").toArray().size()==1,"cancelled job keeps partial branch");

    auto limited=plan;limited.maximum=3;auto budget=run(limited);
    u.check(budget.output.value("state")==QJsonValue("over_budget")&&budget.attempts.size()==3,"point budget stops the search");

    ExistenceAttempt onward;onward.v=2;ExistenceAttempt back=onward;back.restore="v3.dmp";
    u.check(existenceWarmSource(onward,"v5.dmp")=="v5.dmp"&&existenceWarmSource(back,"v5.dmp")=="v3.dmp","warm source is the restore dump, else the last dump");
    u.check(existenceWarmSource(onward,{}).isEmpty(),"no warm source before any dump");
    u.check(existenceKeepCold("c2 l0:-1{wall}","c2 l0:-1{wall}")&&existenceKeepCold({},"c1"),"matching or unknown branch keeps the cold solve");
    u.check(!existenceKeepCold("c2 l0:-1{wall}","c1 l0:1{wall}"),"changed signature falls back to warm");
    // F-S2B, rows of run 20261104-200131-1 (circular side drop, theta 10).
    u.check(existenceEnergyContinuous(1.1,-0.86238596448129456,-0.89864360510899732,1.15,-0.90690761251076957,-0.89948694744554314),"step on the accepted branch keeps the cold solve");
    u.check(!existenceEnergyContinuous(1.15,-0.90690761251076957,-0.89948694744554314,1.15625,-0.89501507648981971,-0.84232676451475663),"same-signature jump to a higher state falls back to warm");
    u.check(std::fabs(existenceEnergyResidual(1.15,-0.90690761251076957,-0.89948694744554314,1.15625,-0.89501507648981971,-0.84232676451475663)-0.0173357)<1e-6,"residual is E minus the trapezoid prediction");
    u.check(existenceEnergyContinuous(NAN,NAN,NAN,1,0,1)&&existenceEnergyContinuous(1,0,1,1.1,5,NAN),"missing warm record or pressure keeps the cold solve");
    u.check(existenceFallbackReason(true,true,{}).isEmpty(),"continuous accepted cold point is kept");
    u.check(existenceFallbackReason(false,false,"unstable")=="signature"&&existenceFallbackReason(true,false,{})=="energy","branch change is named before the jump");
    u.check(existenceFallbackReason(true,true,"unstable")=="terminal:unstable"&&existenceFallbackReason(true,true,"loop_proximity")=="terminal:loop_proximity","a cold point ends the branch only after a warm rerun");
    {
        QTemporaryDir tmp;RunStore store(tmp.path());QString folder,why;const auto run=store.create("existence_point",&folder),prior=store.create("existence",&folder);
        store.writeArtifact(run,"model.fe","cold mesh");store.writeArtifact(prior,"accepted.dmp","accepted warm mesh");
        u.check(freezeExistenceWarmStart(store,run,store.artifactPath(prior,"accepted.dmp"),"cold solve commands",&why),"warm fallback freezes its actual starting state");
        store.writeArtifact(prior,"accepted.dmp","later changed mesh",true);
        auto bytes=[&](const QString &name) {QFile file(store.artifactPath(run,name));file.open(QIODevice::ReadOnly);return file.readAll();};
        u.check(bytes("model.fe")=="accepted warm mesh"&&bytes("warm-start.dmp")=="accepted warm mesh","replay start is independent of later changes to the continuation dump");
        u.check(bytes("cold-model.fe")=="cold mesh"&&bytes("cold-run.cmd")=="cold solve commands","discarded cold attempt evidence is retained");
        const auto missing=store.create("existence_point",&folder);store.writeArtifact(missing,"model.fe","cold mesh");
        u.check(!freezeExistenceWarmStart(store,missing,store.artifactPath(prior,"missing.dmp"),{},&why),"missing warm input cannot become an accepted replay source");
    }

    u.check(existenceSchema().value("required").toArray().size()==7,"required arguments");
    QString why;auto d=FluidDesign::empty();u.check(!existenceDesign(d,{{"family","x"}},&why)&&why.contains("FluidShape"),"unknown family refused");
    {
        QTemporaryDir tmp;Policy policy;policy.addRoot(tmp.path(),true);policy.budget.engines=0;
        EnginePool pool(policy,[]{return new HeadlessWorkspace;});SessionManager sessions(pool,policy,tmp.path());JobManager jobs;ToolRegistry tools;QEventLoop loop;
        jobs.start("existence_find",{},[&](JobHandle &h){runExistenceJob(tools,sessions,pool,jobs,h,{}, {},[&](QJsonObject result,QString error){h.fail(error,result);loop.quit();});});
        QTimer::singleShot(5000,&loop,&QEventLoop::quit);loop.exec();
        RunStore store(tmp.path());const auto parents=QDir(tmp.path()+"/runs").entryList(QDir::Dirs|QDir::NoDotAndDotDot);
        const auto status=parents.size()==1?store.readJson(parents[0],"status.json"):std::nullopt;
        u.check(status&&status->value("status")=="failed"&&status->value("existence_state")=="failed","existence parent finalizes even when no engine can start");
        u.check(std::isfinite(store.recordedSeconds()),"finished existence parent leaves a finite durable budget after restart");
    }
}
