#include "unit.h"
#include "mcp/tools_core.h"
#include "mcp/sessions.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
namespace {
class FakeWorkspace:public Mcp::Workspace {
public:
    QString transcript,origin; int pages=0;
    QString id() const override { return "fake"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    qint64 revision() const override { return 9; }
    void submit(const QString &,const QString &who,std::function<void(Mcp::CommandOutcome)> done) override {
        origin=who; Mcp::CommandOutcome r; r.ok=true; r.outcome="ok"; r.revision=9;
        for(int i=0;i<45;++i) r.stdoutText+=QString::number(i)+'\n';
        r.stderrText=r.stdoutText; done(r);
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
UNIT_SUITE(mcpCoreTools)
{
    using namespace Mcp; QTemporaryDir tmp; FakeWorkspace w; w.transcript=QDir(tmp.path()).filePath("transcript.txt");
    Policy policy; policy.addRoot(tmp.path(),true); EnginePool pool(policy,[] { return new HeadlessWorkspace; });
    SessionManager sessions(pool,policy,tmp.path()); sessions.clientName="test"; sessions.addWorkspace(&w,"fake");
    ToolRegistry tools; registerCoreTools(tools,sessions);
    auto call=[&](const QString &name,QJsonObject args) { args["session"]="fake"; ToolResult result; bool replied=false; tools.find(name)->handler(args,{},[&](const ToolResult &r) { result=r; replied=true; }); u.check(replied,"fake synchronous reply"); return result; };
    auto r=call("engine_command",{{"command","g 1"}});
    u.check(!r.isError && r.structured["ok"].toBool() && r.structured["stdout_tail"].toString().split('\n').size()==40 && r.structured["stdout_tail"].toString().startsWith("5\n"),"last forty lines");
    u.check(w.origin=="Agent (test)" && !r.extraContent.isEmpty(),"origin and transcript link");
    r=call("history_get",{}); u.check(r.structured["history"].toArray()[0].toObject()["outcome"]=="ok","outcome in session history");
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
    r=call("elements_query",{{"type","vertex"},{"limit",1000000000000.0}}); u.check(r.isError,"overflowing limit refused");
}
