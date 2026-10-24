#include "unit.h"
#include "mcp/tools_criticalfill.h"
#include "mcp/jobs.h"
#include "mcp/sessions.h"
#include "fluid/templates.h"
#include <QEventLoop>
#include <QTimer>
#include <QTemporaryDir>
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
    QJsonObject args{{"design",d.toJson()},{"gas","Gas"},{"event","severed"},{"bracket",QJsonArray{0.2,0.8}},{"per_round",2}};
    for(const auto &bad:QVector<QJsonObject>{{{"contact_tolerance",0}},{{"contact_tolerance",-1}},{{"require_convergence","yes"}},{{"per_round",1.5}}}) {
        auto invalid=args;for(auto it=bad.begin();it!=bad.end();++it)invalid[it.key()]=it.value();
        findCriticalFill(tools,sessions,pool,jobs,invalid,{},[&](ToolResult v){r=v;});
        u.check(r.isError && !r.structured.contains("id"),"shared entry rejects invalid controls before engine admission");
    }
    u.check(criticalFillSchema()==tool->inputSchema,"panel and MCP share one spec schema");
    policy.budget.engines=0; tool->handler(args,{},[&](ToolResult v) { r=v; });
    u.check(r.isError && r.structured.value("needs_confirmation").toBool(),"engine budget asks before launching"); policy.budget.engines=4;
    policy.budget.diskGb=0; tool->handler(args,{},[&](ToolResult v) { r=v; }); const QString id=r.structured.value("id").toString();
    QEventLoop budgetLoop; jobs.wait(id,1000,[&](JobRecord record) { u.check(record.state=="failed" && record.result.value("needs_confirmation").toBool(),"disk refusal remains needs_confirmation on job failure"); budgetLoop.quit(); }); budgetLoop.exec();
}
