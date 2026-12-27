#include "unit.h"
#include <QStringDecoder>
#include "mcp/tools_core.h"
#include "mcp/sessions.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
namespace {
class FakeWorkspace:public Mcp::Workspace {
public:
    QString transcript,origin,error="fixture failure",stderrLine; int pages=0; bool fail=false;
    QString representation,dimension; int perReply=0,moveAt=0,wrongAt=0; qint64 rev=9; bool declare=true;
    QString id() const override { return "fake"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    qint64 revision() const override { return rev; }
    void submit(const QString &,const QString &who,std::function<void(Mcp::CommandOutcome)> done) override {
        origin=who; Mcp::CommandOutcome r; r.ok=true; r.outcome="ok"; r.revision=9;
        if(fail) { r.ok=false; r.outcome="failed"; r.error=error; }
        for(int i=0;i<45;++i) r.stdoutText+=QString::number(i)+'\n';
        r.stderrText=r.stdoutText+(stderrLine.isEmpty()?QString():"\r\n"+stderrLine+"\r\n\r"); done(r);
    }
    void queryState(std::function<void(QJsonObject,QString)> done) override {
        done({{"representation",representation},{"surface_dimension",dimension},{"total_energy","1.2345678901234567"},{"total_area","2"},{"counts",QJsonObject{{"vertices","8"}}},
            {"bodies",QJsonArray{QJsonObject{{"id","123"},{"ordinal","1"},{"volume","1.2345678901234567"},{"target_volume","1"},{"pressure","2"}}}},
            {"parameters",QJsonArray{QJsonObject{{"name","x"},{"type","real"},{"value","1.2345678901234567"}},QJsonObject{{"name","label"},{"type","string"},{"text","123"}}}},
            {"quantities",QJsonArray{QJsonObject{{"name","q"},{"kind","info"},{"value","3"}}}}},{});
    }
    void queryElements(const QJsonObject &request,std::function<void(QJsonObject,QString)> done) override {
        ++pages;
        if(request.contains("ids")) { // as src/bridge.c: a prefix of the list, in order
            const auto ids=request.value("ids").toArray(); QJsonArray rows;
            for(int i=0;i<qMin(perReply,int(ids.size()));++i) rows.append(QJsonObject{{"id",i+1==wrongAt?QJsonValue("7"):ids[i]},{"valid",true}});
            QJsonObject page{{"by_id",true},{"elements",rows}};
            if(declare) { page["more"]=rows.size()<ids.size(); page["next_offset"]=QString::number(rows.size()<ids.size()?rows.size():0); }
            else { page["more"]=false; page["next_offset"]="0"; }
            if(pages==moveAt) ++rev;
            done(page,{}); return;
        }
        if(!dimension.isEmpty()) { done({{"representation",representation},{"surface_dimension",dimension},{"elements",QJsonArray{QJsonObject{{"id","1"},{"area","1"},{"length","1"},{"volume","1"},{"target_volume","1"},{"volconst","0"}}}}},{}); return; }
        done({{"type",request.value("type")},{"total","1"},{"elements",QJsonArray{QJsonObject{{"id","123"},{"ordinal","1"},{"coordinates",QJsonArray{"1.2345678901234567","0","0"}}}}}},{});
    }
    void cancel() override {}
    QJsonObject capabilities() const override { return {{"model_loaded",true}}; }
    bool loadModel(const QString &,QString *) override { return true; }
    std::optional<Fluid::FluidDesign> design() const override { return {}; }
    bool replaceDesign(const Fluid::FluidDesign &,const QString &,QString *) override { return true; }
    QString transcriptPath() const override { return transcript; }
};
}
UNIT_SUITE(commandCapture)
{
    CommandCapture capture;
    QStringDecoder decode(QStringDecoder::Utf8);
    QByteArray prefix(16384,'a');
    for(int i=0;i<129;++i) capture.err.append(decode(prefix),prefix.size());
    const auto euro=QByteArray::fromHex("e282ac");
    capture.err.append(decode(euro.left(1)),1);
    capture.err.append(decode(euro.mid(1)),2);
    capture.err.append(" late error",11);
    u.check(capture.err.tail.endsWith(QString::fromUtf8(euro)+" late error") &&
        capture.err.tail.size()==65536 && capture.err.truncated &&
        capture.err.bytes==129*16384+14,"split UTF-8 and late stderr beyond raw retention");
    capture.execution=27; capture.completed=true; capture.diagnostic="matched error";
    Mcp::CommandOutcome failed; failed.collect(capture);
    u.check(failed.error=="matched error" && failed.stdoutText.isEmpty() &&
        failed.captureInfo["attribution"]=="best_effort","only published error explains failure");
    CommandCapture next;
    Mcp::CommandOutcome interrupted; interrupted.collect(next);
    u.check(interrupted.stderrText.isEmpty() && interrupted.error.isEmpty() &&
        !interrupted.captureInfo["completed"].toBool(),"interrupted capture cannot reuse previous result");
}
UNIT_SUITE(mcpCoreTools)
{
    using namespace Mcp; QTemporaryDir tmp; FakeWorkspace w; w.transcript=QDir(tmp.path()).filePath("transcript.txt");
    Policy policy; policy.addRoot(tmp.path(),true); EnginePool pool(policy,[] { return new HeadlessWorkspace; });
    SessionManager sessions(pool,policy,tmp.path()); sessions.clientName="test"; sessions.addWorkspace(&w,"fake");
    ToolRegistry tools; registerCoreTools(tools,sessions);
    auto call=[&](const QString &name,QJsonObject args) { args["session"]="fake"; ToolResult result; bool replied=false; tools.find(name)->handler(args,{},[&](const ToolResult &r) { result=r; replied=true; }); u.check(replied,"fake synchronous reply"); return result; };
    int charges=0; double charged=-1; QString chargedTool,chargedSession;
    sessions.charge=[&](const QString &tool,const QString &id,double seconds) { ++charges; charged=seconds; chargedTool=tool; chargedSession=id; };
    auto r=call("engine_command",{{"command","g 1"}});
    u.check(charges==1 && charged>=0 && chargedTool=="engine_command" && chargedSession=="fake","interactive dispatch charges once with measured seconds");
    u.check(!r.isError && r.structured["ok"].toBool() && r.structured["stdout_tail"].toString().split('\n').size()==40 && r.structured["stdout_tail"].toString().startsWith("5\n"),"last forty lines");
    u.check(w.origin=="Agent (test)" && !r.extraContent.isEmpty(),"origin and transcript link");
    sessions.usageRecorded=false;
    sessions.charge=[&](const QString &,const QString &,double seconds) { ++charges; charged=seconds; sessions.usageRecorded=false; };
    r=call("engine_command",{{"command","g 1"}});
    u.check(charges==2 && r.structured.value("usage_recorded")==QJsonValue(false),"durability failure is visible without losing the charge");
    const int beforeJob=charges; ToolResult jobReply;
    runWorkspaceCommand(sessions,"fake","g 1",{},[&](ToolResult result) { jobReply=result; });
    u.check(charges==beforeJob && !jobReply.isError,"job command helper does not charge interactive usage");
    sessions.remainingSeconds=[] { return 0.; };
    r=call("engine_command",{{"command","g 1"}});
    u.check(r.isError && r.structured.value("needs_confirmation").toBool() && charges==beforeJob,"exhausted interactive budget refuses before dispatch and charge");
    ToolContext undo; undo.undo=true;
    runWorkspaceCommand(sessions,"fake","g 1",undo,[&](ToolResult result) { jobReply=result; },20,"mesh_cleanup");
    u.check(!jobReply.isError && charges==beforeJob+1,"a checkpoint restore runs and is charged after the budget is spent");
    sessions.remainingSeconds={};
    w.fail=true; const int beforeFailure=charges;
    r=call("engine_command",{{"command","bad"}});
    u.check(r.isError && charges==beforeFailure+1 && charged>=0,"failed dispatched command still charges once");
    u.check(r.summary=="Command failed: fixture failure","failure summary carries the cause for text-only clients");
    w.error.clear(); w.stderrLine="ERROR 1604: Cannot do gap energy Hessian.";
    r=call("engine_command",{{"command","hessian"}});
    u.check(r.isError && r.summary=="Command failed","unattributed stderr cannot explain a command failure");
    w.fail=false; w.stderrLine.clear(); w.error="fixture failure";
    ToolContext jobContext; jobContext.jobUsage=true; const int beforeReport=charges;
    runWorkspaceCommand(sessions,"fake","fluid_report()",jobContext,[&](ToolResult result) { jobReply=result; },20,"results_get");
    u.check(!jobReply.isError && charges==beforeReport,"internal job report does not enter interactive ledger");
    r=call("history_get",{}); u.check(r.structured["history"].toArray()[0].toObject()["outcome"]=="ok","outcome in session history");
    bool failureRow=false; for(const auto &v:r.structured["history"].toArray()) failureRow|=v.toObject()["error"].toString().contains("ERROR 1604");
    u.check(!failureRow,"history excludes uncorrelated stderr");
    r=call("state_get",{}); u.near(r.structured["energy"].toDouble(),1.23456789,1e-15,"compact state energy");
    u.check(r.structured["bodies"].toObject()["units"].toObject()["volume"]=="model_length^3" && r.structured["revision"]=="9","body column units and revision");
    u.check(r.structured["variables"].toObject()["label"]=="123","numeric-looking string variable preserved");
    r=call("state_get",{{"precision","full"}}); u.check(r.structured["energy"]=="1.2345678901234567" && r.structured["bodies"].toObject()["rows"].toArray()[0].toArray()[2]=="1.2345678901234567","full decimal strings");
    r=call("state_get",{{"fields",QJsonArray{"energy"}}}); u.check(r.structured.contains("energy") && !r.structured.contains("bodies"),"field selection");
    r=call("elements_query",{{"type","vertex"}}); u.check(!r.isError && r.structured["elements"].toArray()[0].toObject()["id"]=="123","page identities remain decimal strings");
    const int pages=w.pages;
    r=call("elements_query",{{"type","vertex"},{"to_file",QDir(tmp.path()).filePath("../outside.csv")}});
    u.check(r.isError && w.pages==pages,"outside-root export refused before query");
    const QString file=QDir(tmp.path()).filePath("page.csv");
    r=call("elements_query",{{"type","vertex"},{"to_file",file}}); QFile exported(file); exported.open(QIODevice::ReadOnly);
    u.check(!r.isError && exported.readAll().contains("1.2345678901234567") && QFileInfo::exists(file+".json") && r.extraContent.size()==2,"full precision CSV plus JSON sidecar and links"); exported.close();
    r=call("elements_query",{{"type","vertex"},{"to_file",file}}); u.check(r.isError && r.structured["needs_confirmation"].toBool(),"existing export never overwritten");
    // FIX-232: both files count against the disk budget before either is written.
    const double unlimited=policy.budget.diskGb,gb=1024.*1024*1024; const auto page=QDir(tmp.path()).filePath("budget.csv");
    const qint64 used=projectUsage(tmp.path()),csvBytes=QFileInfo(file).size(),jsonBytes=QFileInfo(file+".json").size();
    policy.budget.diskGb=(used+csvBytes+jsonBytes/2)/gb;
    r=call("elements_query",{{"type","vertex"},{"to_file",page}});
    u.check(r.isError && r.structured["needs_confirmation"].toBool() && r.structured["kind"]==QJsonValue("over_budget") && !QFileInfo::exists(page) && !QFileInfo::exists(page+".json"),"FIX-232 page refused when only its CSV would fit");
    policy.budget.diskGb=(used+csvBytes+jsonBytes+1)/gb;
    r=call("elements_query",{{"type","vertex"},{"to_file",page}});
    u.check(!r.isError && QFileInfo(page).size()==csvBytes && QFileInfo(page+".json").size()==jsonBytes,"FIX-232 page written when both files fit");
    policy.budget.diskGb=unlimited;
    // FIX-226: a list longer than one engine reply is continued, never returned short.
    auto ask=[&](int n) {
        QJsonArray ids; for(int i=0;i<n;++i) ids.append(QString::number(1000+i));
        ToolResult result; int replies=0; w.pages=0; w.rev=9;
        tools.find("elements_query")->handler({{"session","fake"},{"type","edge"},{"ids",ids}},{},[&](const ToolResult &x) { result=x; ++replies; });
        QElapsedTimer clock; clock.start(); while(!replies && clock.elapsed()<5000) QCoreApplication::processEvents(QEventLoop::AllEvents,5);
        for(int i=0;i<5;++i) QCoreApplication::processEvents();
        u.check(replies==1,"FIX-226 one reply"); return result;
    };
    for(const bool declared:{true,false}) {
        w.perReply=23; w.declare=declared; r=ask(64); const auto got=r.structured["elements"].toArray(); bool ordered=got.size()==64;
        for(int i=0;i<got.size();++i) ordered&=got[i].toObject()["id"]==QString::number(1000+i);
        u.check(!r.isError && ordered && w.pages==3 && r.structured["listed"]=="64" && r.structured["more"]==QJsonValue(false),"FIX-226 all 64 IDs in order from three replies");
    }
    w.perReply=64; r=ask(64); u.check(!r.isError && w.pages==1 && r.structured["elements"].toArray().size()==64,"FIX-226 a complete reply needs no second query");
    w.perReply=0; r=ask(2); u.check(r.isError && r.summary.contains("1000"),"FIX-226 an ID that never fits is refused by name");
    w.perReply=3; w.moveAt=2; r=ask(8); u.check(r.isError && r.summary.contains("changed"),"FIX-226 a model that moves between replies is refused"); w.moveAt=0;
    w.wrongAt=2; r=ask(3); u.check(r.isError,"FIX-226 an answer for another ID is refused"); w.wrongAt=0;
    // FIX-231: units follow the surface dimension.
    struct Case { const char *kind,*dimension,*surface,*facet,*body; };
    for(const Case &c:{Case{"string","1","model_length","model_length^2","model_length^2"},Case{"soapfilm","2","model_length^2","model_length^2","model_length^3"},Case{"simplex","3","model_length^3","model_length^3","model_length^4"}}) {
        w.representation=c.kind; w.dimension=c.dimension; r=call("state_get",{}); const auto bodyUnits=r.structured["bodies"].toObject()["units"].toObject();
        u.check(r.structured["units"].toObject()["area"]==c.surface && bodyUnits["volume"]==c.body && bodyUnits["target_volume"]==c.body && bodyUnits["pressure"]=="engine_pressure",QString("FIX-231 %1 state units").arg(c.kind));
        r=call("elements_query",{{"type","facet"},{"to_file",QDir(tmp.path()).filePath(QString(c.kind)+".csv")}}); const auto units=r.structured["units"].toObject();
        u.check(!r.isError && units["area"]==c.facet && units["length"]=="model_length" && units["volume"]==c.body && units["target_volume"]==c.body && units["volconst"]==c.body,QString("FIX-231 %1 page units").arg(c.kind));
    }
    w.representation.clear(); w.dimension.clear();
    r=call("elements_query",{{"type","vertex"},{"limit",1000000000000.0}}); u.check(r.isError,"overflowing limit refused");
}
