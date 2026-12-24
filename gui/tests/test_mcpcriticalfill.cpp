#include "../fluid/generator.h"
#include "unit.h"
#include "mcp/tools_criticalfill.h"
#include "mcp/jobs.h"
#include "mcp/sessions.h"
#include "fluid/templates.h"
#include <QEventLoop>
#include <QTimer>
#include <QTemporaryDir>
UNIT_SUITE(mcpWindowConvergence) {
    using namespace Mcp;using namespace Fluid;
    auto d=FluidDesign::empty();d.study.fixedScaleWindow=true;d.study.tolerance="0.5";d.study.convergenceIterations=20;
    QJsonArray parameters;for(const auto &p:QVector<QPair<QString,QString>>{{"fluid_relax_converged","1"},{"fluid_window_count","11"},{"fluid_window_steps","10"},{"fluid_window_span","0.5"},{"gui_converge_previous","2"},{"gui_converge_steps","10"}})parameters.append(QJsonObject{{"name",p.first},{"value",p.second}});
    for(int i=0;i<11;++i)parameters.append(QJsonObject{{"name","fluid_window_e"+QString::number(i)},{"value",i==5?"2.5":"2"}});
    QJsonObject state{{"total_energy","2"},{"solver",QJsonObject{{"conjugate_gradient",false},{"scale_mode","fixed"},{"scale","0.001"}}},{"parameters",parameters}};
    auto changed=[&](const QString &name,const QJsonValue &value){auto copy=state;auto ps=copy["parameters"].toArray();for(int i=0;i<ps.size();++i){auto p=ps[i].toObject();if(p["name"]==name){p["value"]=value;ps[i]=p;}}copy["parameters"]=ps;return copy;};
    u.check(criticalFillConvergence(state,d,"fluid_solve")==std::optional<bool>(true),"full eleven-state window accepts exact numeric boundary at ten transitions");
    u.check(!criticalFillConvergence(state,d,"custom").has_value(),"F1 does not inherit a certificate for a custom schedule");
    for(int i=0;i<parameters.size();++i) {
        if(parameters[i].toObject()["name"].toString().startsWith("gui_"))continue;
        auto copy=state;auto ps=parameters;ps.removeAt(i);copy["parameters"]=ps;
        u.check(!criticalFillConvergence(copy,d,"fluid_solve").has_value(),"every certificate/history value is required; legacy single-step match cannot substitute");
    }
    u.check(criticalFillConvergence(changed("fluid_window_e5","3"),d,"fluid_solve")==std::optional<bool>(false),"history contradicting a small published span cannot certify");
    u.check(criticalFillConvergence(changed("fluid_window_span","0"),d,"fluid_solve")==std::optional<bool>(false),"a forged zero span cannot conceal dips");
    u.check(criticalFillConvergence(changed("fluid_window_count","10"),d,"fluid_solve")==std::optional<bool>(false),"partial window cannot pass");
    u.check(criticalFillConvergence(changed("fluid_window_steps","9"),d,"fluid_solve")==std::optional<bool>(false),"full stale history before ten new steps cannot pass");
    u.check(!criticalFillConvergence(changed("fluid_window_steps","21"),d,"fluid_solve").has_value(),"steps beyond recorded cap are refused");
    for(const auto &bad:QStringList{"nan","inf","no"})u.check(!criticalFillConvergence(changed("fluid_window_e4",bad),d,"fluid_solve").has_value(),"nonfinite or invalid energy cannot certify");
    u.check(criticalFillConvergence(changed("fluid_relax_converged","0"),d,"fluid_solve")==std::optional<bool>(false),"explicit failed flag stays failed");
    for(const auto &mode:QStringList{"optimizing",""}){auto copy=state;auto solver=copy["solver"].toObject();solver["scale_mode"]=mode;copy["solver"]=solver;u.check(!criticalFillConvergence(copy,d,"fluid_solve").has_value(),"F1 requires fixed scale mode");}
    auto copy=state;auto solver=copy["solver"].toObject();solver["scale"]="0.01";copy["solver"]=solver;u.check(!criticalFillConvergence(copy,d,"fluid_solve").has_value(),"F1 requires its exact fixed scale");
    copy=state;solver=copy["solver"].toObject();solver["conjugate_gradient"]=true;copy["solver"]=solver;u.check(!criticalFillConvergence(copy,d,"fluid_solve").has_value(),"F1 refuses conjugate final state");
    copy=state;copy["detail_truncated"]=true;u.check(!criticalFillConvergence(copy,d,"fluid_solve").has_value(),"truncated history never falls back");
}
UNIT_SUITE(mcpCriticalFill)
{
    using namespace Mcp; using namespace Fluid;
    for(int mode=0;mode<6;++mode) {
        JobManager jobs; CriticalFillPlan p; p.lo=0.1; p.hi=0.9; p.tolerance=0.01; if(mode==4) p.perRound=1;
        QEventLoop loop; QJsonObject output; int calls=0; const int maximum=mode==3?3:100;
        const auto id=jobs.start("test",{},[&](JobHandle &job) {
            driveCriticalFill(jobs,job,p,maximum,[&](double fill,int lane,auto done) {
                ++calls;
                QTimer::singleShot(lane%2,&jobs,[=] {
                    bool event=fill<0.6; if(mode==1) event=fill<0.15 || (fill>=0.4 && fill<0.6); if(mode==2) event=false;
                    if(mode==5) event=fill>=0.6;
                    done({{"event",event},{"run_id",QString::number(fill,'g',17)}},{});
                });
            },[&](CriticalFillPlan final,QJsonArray rows,QString why) { output={{"state",final.state},{"rows",rows},{"lo",final.lo},{"hi",final.hi},{"error",why}}; job.finish(output); loop.quit(); });
        });
        QTimer::singleShot(3000,&loop,&QEventLoop::quit); loop.exec(); const auto status=jobs.status(id);
        u.check(status && jobTerminal(status->state),"fake async probe job terminates");
        u.check(output.value("rows").toArray().size()==calls,"every dispatched probe is retained");
        if(mode==0 || mode==4 || mode==5) u.check(output["state"]==QJsonValue("done") && output["lo"].toDouble()<=0.6 && output["hi"].toDouble()>=0.6 && output["hi"].toDouble()-output["lo"].toDouble()<=0.01,"either monotone event direction brackets with fixed tolerance");
        if(mode==1) u.check(output["state"]==QJsonValue("non_monotone") && calls==6,"nonmonotone stops after whole round, no probe discarded");
        if(mode==2) u.check(output["state"]==QJsonValue("not_bracketed") && calls==2,"equal endpoints do not invent a crossing");
        if(mode==3) u.check(output["state"]==QJsonValue("over_budget") && calls==2,"point budget stops before dispatching a partial round");
        if(mode==5) { bool actual=true; for(const auto &v:output["rows"].toArray()) { const auto row=v.toObject(); actual=actual && row["event"].toBool()==(row["fill"].toDouble()>=0.6); } u.check(actual,"ascending event evidence retains original booleans"); }
    }
    QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true); EnginePool pool(policy,[]()->HeadlessWorkspace * { return nullptr; }); SessionManager sessions(pool,policy,tmp.path()); JobManager jobs;
    ToolRegistry tools; registerCriticalFillTools(tools,sessions,pool,jobs); const auto *tool=tools.find("critical_fill_find"); u.check(tool && tool->toolset=="jobs","critical-fill job registered");
    ToolResult r; tool->handler({{"design",QJsonObject{}},{"gas","gas"},{"event","severed"},{"bracket",QJsonArray{0.1,0.9}}},{},[&](ToolResult v) { r=v; });
    u.check(r.isError,"invalid document fails before scheduling engines");
    FluidDesign d=FluidDesign::empty(); d.units.system="dimensionless"; d.gravity.enabled=false;
    Feature tank; tank.id="tank"; tank.name="Tank"; tank.kind=FeatureKind::DomedTank; tank.role=Role::Wall; tank.dims={{"radius","1"},{"length","0"},{"low_aspect","1"},{"high_aspect","1"},{"wall","0"}};
    Feature gas; gas.id="gas"; gas.name="Gas"; gas.kind=FeatureKind::Sphere; gas.role=Role::Gas; gas.dims={{"radius","0.8"}}; for(const auto &f:d.fluids) if(!f.ambient) gas.fluid=f.id; d.features={tank,gas};
    QJsonObject convergence{{"total_energy","2.8544081561519934"},{"parameters",QJsonArray{QJsonObject{{"name","gui_converge_previous"},{"value","2.854408249985025"}},QJsonObject{{"name","gui_converge_steps"},{"value","154"}}}}};
    u.check(criticalFillConvergence(convergence,d,"fluid_solve")==std::optional<bool>(true),"recorded sphere schedule satisfies fixed absolute energy-change criterion");
    u.check(!criticalFillConvergence(convergence,d,"custom").has_value(),"custom schedule cannot inherit default convergence claim");
    auto unconverged=convergence;unconverged["total_energy"]="2";
    u.check(criticalFillConvergence(unconverged,d,"fluid_solve")==std::optional<bool>(false),"iterations alone do not establish convergence");
    auto truncated=convergence;truncated["detail_truncated"]=true;
    u.check(!criticalFillConvergence(truncated,d,"fluid_solve").has_value(),"truncated state leaves convergence unknown");
    auto extended=convergence;auto parameters=extended["parameters"].toArray();parameters[1]=QJsonObject{{"name","gui_converge_steps"},{"value","3000"}};extended["parameters"]=parameters;
    u.check(!criticalFillConvergence(extended,d,"fluid_solve").has_value(),"default design refuses steps beyond recorded cap");
    auto longer=d;longer.study.convergenceIterations=3000;
    u.check(criticalFillConvergence(extended,longer,"fluid_solve")==std::optional<bool>(true),"longer recorded cap permits certified energy change at cap");
    extended["total_energy"]="2";
    u.check(criticalFillConvergence(extended,longer,"fluid_solve")==std::optional<bool>(false),"reaching longer cap never establishes convergence");
    for(const QString steps:{"3001","1.5"}) {
        auto invalid=convergence;auto p=invalid["parameters"].toArray();p[1]=QJsonObject{{"name","gui_converge_steps"},{"value",steps}};invalid["parameters"]=p;
        u.check(!criticalFillConvergence(invalid,longer,"fluid_solve").has_value(),"out of range or fractional published step count refuses certification");
    }
    {   // FIX-184: a probe needs the conjugate-gradient continuation, not one small plain step.
        GeneratedStudy study;
        const auto text=settleCommand(study,d,"fluid_solve");
        u.check(settleCheck(study,d,"fluid_solve")==SettleCheck::Continue&&text.contains("conj_grad on")&&text.trimmed().endsWith("conj_grad off };"),"standard probe continues with conjugate gradients and turns them off");
        bool lines=true;for(const auto &line:text.split('\n'))lines&=line.size()<400;u.check(lines,"settle lines fit the CLI input line");
        u.check(!probeConvergence(convergence,study,d,"fluid_solve").has_value(),"one small plain step no longer certifies a probe");
        const double tolerance=d.study.tolerance.toDouble();
        auto settled=[&](double change,double blocks,double step,const QString &energy) {
            auto s=convergence;auto p=s["parameters"].toArray();
            const QList<QPair<QString,QString>> added{{"fluid_settle_change",QString::number(change,'g',17)},{"fluid_settle_blocks",QString::number(blocks)},{"fluid_settle_step",QString::number(step)},{"fluid_settle_energy",energy}};
            for(const auto &v:added)p.append(QJsonObject{{"name",v.first},{"value",v.second}});
            s["parameters"]=p;return probeConvergence(s,study,d,"fluid_solve");
        };
        const QString energy=convergence["total_energy"].toString();
        u.check(settled(49*tolerance,2,50,energy)==std::optional<bool>(true),"settled continuation certifies");
        u.check(settled(4e-4,40,50,energy)==std::optional<bool>(false),"creeping bubble at the block limit is not converged");
        u.check(settled(0,2,50,"2.9")==std::optional<bool>(false),"certificate of another state is refused");
        u.check(settled(0,2,12,energy)==std::optional<bool>(false),"interrupted block does not certify");
        u.check(!settled(0,41,50,energy).has_value(),"more blocks than the cap allows are refused");
        u.check(settleCommand(study,d,"custom").isEmpty(),"custom schedule keeps its own evidence");
        auto window=d;window.study.fixedScaleWindow=true;u.check(settleCommand(study,window,"fluid_solve").isEmpty(),"fixed-scale window keeps its own certificate");
        study.gapConstant=1;u.check(settleCheck(study,d,"fluid_solve")==SettleCheck::None,"gap energy report keeps the published evidence");study.gapConstant=0;
        auto cylinder=d;cylinder.features[0].kind=FeatureKind::CylinderTank;GeneratedStudy::Wall w;w.planar=false;w.face.feature="tank";study.reportWalls={w};
        u.check(settleCheck(study,cylinder,"fluid_solve")==SettleCheck::Winding&&!probeConvergence(convergence,study,cylinder,"fluid_solve").has_value(),"contact on a cylinder without gap energy leaves convergence unknown");
    }
    QJsonObject args{{"design",d.toJson()},{"gas","Gas"},{"event","severed"},{"bracket",QJsonArray{0.2,0.8}},{"per_round",2}};
    for(const auto &bad:QVector<QJsonObject>{{{"contact_tolerance",0}},{{"contact_tolerance",-1}},{{"require_convergence","yes"}},{{"per_round",1.5}}}) {
        auto invalid=args;for(auto it=bad.begin();it!=bad.end();++it)invalid[it.key()]=it.value();
        findCriticalFill(tools,sessions,pool,jobs,invalid,{},[&](ToolResult v){r=v;});
        u.check(r.isError && !r.structured.contains("id"),"shared entry rejects invalid controls before engine admission");
    }
    // The registry adds the attached-approval plan_id to every protected tool.
    auto registered=tool->inputSchema; auto properties=registered.value("properties").toObject();
    properties.remove("plan_id"); registered["properties"]=properties;
    u.check(criticalFillSchema()==registered,"panel and MCP share one spec schema");
    policy.budget.engines=0; tool->handler(args,{},[&](ToolResult v) { r=v; });
    u.check(r.isError && r.structured.value("needs_confirmation").toBool(),"engine budget asks before launching"); policy.budget.engines=4;
    // S4: the typed first answer names its kind; refusals start no job.
    {
        auto invalid=args;invalid["contact_tolerance"]=0;bool answered=false;CriticalFillStart refusedStart;
        startCriticalFill(tools,sessions,pool,jobs,invalid,{},[&](CriticalFillStart s){refusedStart=s;answered=true;});
        u.check(answered&&refusedStart.kind==CriticalFillStart::Refused&&refusedStart.result.isError&&refusedStart.job.isEmpty(),"typed start: invalid controls are refused before any job");
    }
    policy.budget.diskGb=0;
    {
        CriticalFillStart queued;startCriticalFill(tools,sessions,pool,jobs,args,{},[&](CriticalFillStart s){queued=s;});
        u.check(queued.kind==CriticalFillStart::Queued&&!queued.result.isError&&!queued.job.isEmpty()&&queued.job==queued.result.structured.value("id").toString(),"typed start: queued answer names its job");
        QEventLoop typedLoop;jobs.wait(queued.job,1000,[&](JobRecord){typedLoop.quit();});typedLoop.exec();
    }
    tool->handler(args,{},[&](ToolResult v) { r=v; }); const QString id=r.structured.value("id").toString();
    QEventLoop budgetLoop; jobs.wait(id,1000,[&](JobRecord record) { u.check(record.state=="failed" && record.result.value("needs_confirmation").toBool(),"disk refusal remains needs_confirmation on job failure"); budgetLoop.quit(); }); budgetLoop.exec();
}
