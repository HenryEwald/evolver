#include "unit.h"
#include <QStringDecoder>
#include "mcp/tools_core.h"
#include "mcp/sessions.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
namespace {
class FakeWorkspace:public Mcp::Workspace {
public:
    QString transcript,origin,error="fixture failure",stderrLine; int pages=0; bool fail=false;
    QString id() const override { return "fake"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    qint64 revision() const override { return 9; }
    void submit(const QString &,const QString &who,std::function<void(Mcp::CommandOutcome)> done) override {
        origin=who; Mcp::CommandOutcome r; r.ok=true; r.outcome="ok"; r.revision=9;
        if(fail) { r.ok=false; r.outcome="failed"; r.error=error; }
        for(int i=0;i<45;++i) r.stdoutText+=QString::number(i)+'\n';
        r.stderrText=r.stdoutText+(stderrLine.isEmpty()?QString():"\r\n"+stderrLine+"\r\n\r"); done(r);
    }
    void queryState(std::function<void(QJsonObject,QString)> done) override {
        done({{"total_energy","1.2345678901234567"},{"total_area","2"},{"counts",QJsonObject{{"vertices","8"}}},
            {"bodies",QJsonArray{QJsonObject{{"id","123"},{"ordinal","1"},{"volume","1.2345678901234567"},{"target_volume","1"},{"pressure","2"}}}},
            {"parameters",QJsonArray{QJsonObject{{"name","x"},{"type","real"},{"value","1.2345678901234567"}},QJsonObject{{"name","label"},{"type","string"},{"text","123"}}}},
            {"quantities",QJsonArray{QJsonObject{{"name","q"},{"kind","info"},{"value","3"}}}}},{});
    }
    void queryElements(const QJsonObject &request,std::function<void(QJsonObject,QString)> done) override {
        ++pages; done({{"type",request.value("type")},{"total","1"},{"elements",QJsonArray{QJsonObject{{"id","123"},{"ordinal","1"},{"coordinates",QJsonArray{"1.2345678901234567","0","0"}}}}}},{});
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
    r=call("elements_query",{{"type","vertex"},{"limit",1000000000000.0}}); u.check(r.isError,"overflowing limit refused");
}
