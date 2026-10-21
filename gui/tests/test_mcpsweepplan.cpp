#include "unit.h"
#include "mcp/sweepplan.h"
#include "fluid/templates.h"
#include "mcp/sessions.h"
#include "mcp/jobs.h"
#include <QEventLoop>
#include <QTemporaryDir>
UNIT_SUITE(mcpSweepPlan)
{
    QString why; auto design=Fluid::loadTemplate(":/fluid/templates/01-sessile-drop.fe",&why);
    u.check(bool(design),"valid design fixture"); if(!design) return;
    design->parameters.append({"sweep-r","rr","1",true}); design->parameters.append({"sweep-d","dd","2",false});
    auto spec=[](QJsonArray axes,QString combine="grid",QString start="cold") { return QJsonObject{{"parameters",axes},{"combine",combine},{"start",start}}; };
    auto axis=[](QString name,QString mode,QJsonArray values) { return QJsonObject{{"name",name},{mode,values}}; };
    const auto a=axis("rr","values",{1,2}),b=axis("dd","values",{3,4,5});
    auto grid=Mcp::planSweep(*design,spec({a,b}),200,&why);
    u.check(grid && grid->points.size()==6 && grid->points[0]==QVector<double>{1,3} && grid->points[5]==QVector<double>{2,5},"grid expands with final axis fastest");
    u.check(grid && grid->runtime==QVector<bool>{true,false},"runtime and design classification uses document flags");
    u.check(!Mcp::planSweep(*design,spec({a,b},"zip"),200,&why) && why.contains("equal"),"zip rejects mismatched axes");
    auto zip=Mcp::planSweep(*design,spec({a,axis("dd","values",{3,4})},"zip"),200,&why);
    u.check(zip && zip->points==QVector<QVector<double>>{{1,3},{2,4}},"zip pairs values in order");
    auto linear=Mcp::planSweep(*design,spec({axis("rr","linspace",{-2,2,3})}),200,&why);
    u.check(linear && linear->points==QVector<QVector<double>>{{-2},{0},{2}},"linspace includes endpoints");
    auto log=Mcp::planSweep(*design,spec({axis("rr","logspace",{-1,1,3})}),200,&why);
    u.check(log && log->points==QVector<QVector<double>>{{0.1},{1},{10}},"logspace uses decimal exponents");
    u.check(Mcp::planSweep(*design,spec({a},"grid","warm"),200,&why).has_value(),"warm runtime sweep allowed");
    u.check(!Mcp::planSweep(*design,spec({b},"grid","warm"),200,&why) && why.contains("runtime"),"warm regeneration refused");
    u.check(!Mcp::planSweep(*design,spec({a,b}),5,&why) && why=="over_budget","grid budget checked before allocation");
    u.check(!Mcp::planSweep(*design,spec({axis("rr","linspace",{0,1,201})}),200,&why) && why=="over_budget","range budget checked before expansion");
    for(const auto &bad:QJsonArray{QJsonObject{{"name","rr"},{"values",QJsonArray{}}},axis("rr","linspace",{0,1,1.5}),axis("rr","logspace",{0,400,2}),axis("unknown","values",{1}),QJsonObject{{"name","rr"},{"values",QJsonArray{1}},{"linspace",QJsonArray{0,1,2}}}})
        u.check(!Mcp::planSweep(*design,spec({bad}),200,&why),"invalid axis rejected");
    u.check(!Mcp::planSweep(*design,spec({a,a}),200,&why),"duplicate axes rejected");
    auto unknown=spec({a}); unknown["schedule"]="raw; g 1"; u.check(!Mcp::planSweep(*design,unknown,200,&why),"schedule is a known symbol, not raw code");
    auto single=Mcp::planSweep(*design,spec({axis("rr","linspace",{7,9,1})}),200,&why); u.check(single && single->points[0][0]==7,"single point uses first endpoint");
    auto outputs=spec({a}); outputs["outputs"]=QJsonArray{"not_a_result"}; u.check(!Mcp::planSweep(*design,outputs,200,&why),"unknown output refused");
    QTemporaryDir tmp; Mcp::Policy policy; policy.addRoot(tmp.path(),true); policy.budget.engines=0;
    Mcp::EnginePool pool(policy,[]()->Mcp::HeadlessWorkspace* { return nullptr; }); Mcp::SessionManager sessions(pool,policy,tmp.path()); Mcp::JobManager jobs; Mcp::ToolRegistry tools;
    Mcp::registerSweepTools(tools,sessions,pool,jobs); auto request=spec({a}); request["design"]=design->toJson(); Mcp::ToolResult response;
    tools.find("sweep_run")->handler(request,{},[&](const Mcp::ToolResult &r) { response=r; });
    const auto id=response.structured.value("id").toString(); QEventLoop loop; Mcp::JobRecord done;
    jobs.wait(id,2000,[&](Mcp::JobRecord r) { done=r; loop.quit(); }); if(done.id.isEmpty()) loop.exec();
    u.check(Mcp::jobTerminal(done.state) && done.result.value("needs_confirmation").toBool() && done.result.value("kind")==QJsonValue("over_budget"),"engine budget refusal survives partial job result");
    auto tooMany=spec({axis("rr","linspace",{0,1,201})}); tooMany["design"]=design->toJson();
    tools.find("sweep_run")->handler(tooMany,{},[&](const Mcp::ToolResult &r) { response=r; });
    u.check(response.isError && response.structured.value("needs_confirmation").toBool(),"point budget requires confirmation before job allocation");
}
