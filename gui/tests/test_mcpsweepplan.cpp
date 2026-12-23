#include "unit.h"
#include "mcp/sweepattempts.h"
#include "mcp/sweepplan.h"
#include "fluid/templates.h"
#include "fluid/generator.h"
#include "fluid/datafiledoc.h"
#include "mcp/sessions.h"
#include "mcp/jobs.h"
#include <QEventLoop>
#include <QTemporaryDir>
UNIT_SUITE(mcpSweepEngine)
{
    QTemporaryDir tmp;
    Mcp::Policy policy;
    policy.budget.engines=1;
    QFile file(tmp.filePath("worker"));
    Mcp::EnginePool pool(file.fileName(),tmp.path(),policy);
    QString why,pin="original";
    u.check(!pool.acquire(&why,&pin) && why.contains("Cannot verify"),"missing engine refused before launch");
    u.check(file.open(QIODevice::WriteOnly) && file.write("changed")==7,"create changed executable fixture");
    file.close();
    u.check(!pool.acquire(&why,&pin) && why.contains("changed before launch"),"engine drift refused before launch");
    u.check(pin=="original" && !pool.inUse(),"failed checks preserve pin and capacity");
    bool launched=false;
    Mcp::EnginePool opaque(policy,[&]()->Mcp::HeadlessWorkspace* { launched=true; return nullptr; });
    pin.clear();
    u.check(!opaque.acquire(&why,&pin) && !launched && pin.isEmpty(),"unknown executable cannot establish pin");
    policy.budget.engines=2;
    u.check(opaque.available()==2 && opaque.reserveProcess(&why) && opaque.available()==1 && !opaque.settling(),"free engines count reserved processes");
    opaque.releaseProcess(); policy.budget.engines=0;
    u.check(opaque.available()==0,"no free engine without a budget");
}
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
    auto both=spec({a},"grid","warm"); both["traces"]="both"; both["on_failure"]="skip";
    const auto traced=Mcp::planSweep(*design,both,200,&why);
    u.check(traced && traced->skip && traced->points.size()%2==0 && traced->traces.count("forward")==traced->points.size()/2
        && traced->points.first()==traced->points.last() && traced->traces.first()=="forward" && traced->traces.last()=="reverse","both traces mirror the cases");
    u.check(traced && !Mcp::planSweep(*design,both,traced->points.size()-1,&why) && why=="over_budget","both traces count against the point budget");
    if(traced) {
        const int half=traced->points.size()/2;
        u.check(Mcp::sweepChains(*traced)==QVector<int>{0,half},"each warm trace is one chain");
        u.check(!Mcp::sweepContinues(*traced,0) && Mcp::sweepContinues(*traced,1) && !Mcp::sweepContinues(*traced,half),"a warm case continues only its own trace");
    }
    u.check(grid && Mcp::sweepChains(*grid)==QVector<int>{0,1,2,3,4,5},"every cold case is its own chain");
    auto ceiling=spec({a}); u.check(grid && grid->parallel==0,"parallel is automatic when not given");
    ceiling["parallel"]=3; const auto capped=Mcp::planSweep(*design,ceiling,200,&why); u.check(capped && capped->parallel==3,"parallel ceiling kept");
    for(const auto &bad:QJsonArray{0,-1,1.5,"4"}) { ceiling["parallel"]=bad; u.check(!Mcp::planSweep(*design,ceiling,200,&why) && why.contains("parallel"),"invalid parallel refused"); }
    u.check(Mcp::sweepLanes(0,20,13,3600)==12 && Mcp::sweepLanes(4,20,13,3600)==4,"lanes leave one engine for Apply and respect the ceiling");
    u.check(Mcp::sweepLanes(8,2,13,3600)==2 && Mcp::sweepLanes(8,20,3,3600)==2,"lanes never exceed chains or engines");
    u.check(Mcp::sweepLanes(8,20,13,3.5)==3,"a short balance starts fewer lanes");
    u.check(Mcp::sweepLanes(0,20,0,3600)==1 && Mcp::sweepLanes(0,20,1,3600)==1 && Mcp::sweepLanes(0,0,8,0)==1,"one lane always reports the refusal");
    both["on_failure"]="ignore"; u.check(!Mcp::planSweep(*design,both,200,&why) && why.contains("on_failure"),"unknown failure policy refused");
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

UNIT_SUITE(mcpSweepClosure)
{
    QString why;
    auto d=Fluid::loadTemplate(":/fluid/templates/01-sessile-drop.fe",&why);
    u.check(bool(d),"embedded plate example available"); if(!d) return;
    d->userText.clear();
    d->parameters.append({"axis-id","axis_value","1",true});
    Mcp::SweepPlan p;
    p.names={"axis_value","theta"}; p.runtime={true,false}; p.points={{2,60}}; p.command="fluid_solve";
    const QString commands="axis_value := 2;\nfluid_solve\nprintf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy\n";
    auto render=[](const Fluid::FluidDesign &design) {
        QStringList problems;
        return Fluid::writeDesignFile(design.userText,Fluid::emitDatafile(Fluid::generate(design)),&design,&problems);
    };
    const auto model=render(*d);
    auto closed=[&] { return Mcp::closedColdSource(*d,p,0,model,commands); };
    u.check(closed(),"generated plate with runtime and fixed axes closes");
    u.check(!Mcp::closedColdSource(*d,p,0,model+"\nread \"other.fe\"\n",commands),"extra source refused");
    u.check(!Mcp::closedColdSource(*d,p,0,model,commands+"exec \"other\"\n"),"extra command refused");
    p.warm=true; u.check(!closed(),"warm history excluded"); p.warm=false;
    p.points[0][0]=3; u.check(!closed(),"runtime value bound"); p.points[0][0]=2;
    p.points[0][1]=61; u.check(!closed(),"fixed value bound"); p.points[0][1]=60;
    p.command="fluid_report()"; u.check(!closed(),"schedule bound"); p.command="fluid_solve";
    d->userText="// extra text\n";
    u.check(!Mcp::closedColdSource(*d,p,0,render(*d),commands),"even matching user source excluded");
    d->userText.clear();
    d->name="changed";
    u.check(!Mcp::closedColdSource(*d,p,0,render(*d),commands),"matching custom document excluded");
    d->references.append(Fluid::ReferenceBody{});
    u.check(!closed(),"imports excluded");
}

UNIT_SUITE(mcpSweepAttempts)
{
    Mcp::SweepAttempts attempts;
    u.check(attempts.begin(0) && !attempts.begin(1),"one serial point owns the worker");
    const auto ready=attempts.ticket();
    for(int i=0;i<7;++i) {
        const auto callback=attempts.ticket();
        u.check(attempts.take(callback) && !attempts.take(callback),"worker callback consumed once");
    }
    u.check(attempts.claimPublication(ready.id) && !attempts.claimPublication(ready.id),"only one publisher before artifact writes");
    u.check(attempts.settle(false,false,"digest",2) && !attempts.settle(false,false,"digest",2),"single result charge");
    u.check(!attempts.begin(0) && attempts.begin(1),"accepted point cannot launch again");
    const auto close=attempts.ticket();
    u.check(!attempts.take(ready) && !attempts.claimPublication(ready.id) && attempts.take(close),"late callback leaves next worker intact");
    u.check(attempts.claimPublication(close.id) && attempts.settle(true,false,"",3),"Stop during close overrides success");
    u.check(!attempts.ledger.accepted("1") && attempts.ledger.chargedSeconds()==5 && !attempts.begin(2),"Stop charges once and prevents launch");
    Mcp::SweepAttempts retry;
    retry.ledger.retriesPerCase=1;
    retry.begin(0);
    const auto first=retry.ticket();
    u.check(retry.claimPublication(first.id) && retry.settle(false,true,"exit",2,true),"failed attempt published");
    const auto gap=retry.ticket();
    u.check(retry.take(gap) && retry.begin(0) && !retry.take(gap) && !retry.take(first),"restart consumes ticket once");
    u.check(!retry.claimPublication(first.id) && retry.claimPublication(retry.ticket().id)
            && retry.settle(false,true,"exit",3,true) && !retry.begin(0)
            && retry.ledger.chargedSeconds()==5,"late publication refused and both failures charged once");
    Mcp::SweepAttempts denied;
    u.check(denied.begin(0) && denied.claimPublication(denied.ticket().id) && denied.settle(false,true,"write denied",1),"publication denial settles failure");
    u.check(!denied.ledger.accepted("0") && !denied.begin(0) && denied.ledger.chargedSeconds()==1,"storage failure never retries");
}
