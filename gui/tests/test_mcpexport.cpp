#include "unit.h"
#include "mcp/tools_export.h"
#include "mcp/sessions.h"
#include "mcp/schema.h"
#include "mcp/jobs.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
namespace {
class ExportWorkspace:public Mcp::Workspace {
public:
    qint64 rev=1; bool changeOnRead=false,changeBetweenTables=false;
    int pages=0,total=401; bool bounds=true;
    QString id() const override { return "export"; }
    QString kind() const override { return "fake"; }
    bool busy() const override { return false; }
    qint64 revision() const override { return rev; }
    qint64 generation() const override { return 1; }
    QString engineBuild() const override { return "test-build"; }
    void submit(const QString &,const QString &,std::function<void(Mcp::CommandOutcome)>) override {}
    void queryState(std::function<void(QJsonObject,QString)> done) override {
        if(changeOnRead) ++rev;
        if(changeBetweenTables) QTimer::singleShot(0,this,[this] { ++rev; });
        done({{"bodies",QJsonArray{QJsonObject{{"id","1"},{"volume","1.2345678901234567"}}}}},{});
    }
    void queryElements(const QJsonObject &a,std::function<void(QJsonObject,QString)> done) override {
        const int offset=a.value("offset").toString().toInt(),limit=a.value("limit").toString().toInt();
        bounds=bounds && limit>0 && limit<=200; ++pages; QJsonArray rows;
        for(int i=offset;i<qMin(total,offset+limit);++i) rows.append(QJsonObject{{"id",QString::number(i)},{"coordinates",QJsonArray{"1.2345678901234567","0","0"}}});
        done({{"elements",rows},{"more",offset+rows.size()<total},{"next_offset",QString::number(offset+rows.size())}},{});
    }
    void cancel() override {}
    QJsonObject capabilities() const override { return {}; }
    bool loadModel(const QString &,QString *) override { return false; }
    std::optional<Fluid::FluidDesign> design() const override { return {}; }
    bool replaceDesign(const Fluid::FluidDesign &,const QString &,QString *) override { return false; }
    QString transcriptPath() const override { return {}; }
};
}
UNIT_SUITE(mcpExport)
{
    using namespace Mcp; QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true);
    EnginePool pool(policy,[]()->HeadlessWorkspace* { return nullptr; }); SessionManager sessions(pool,policy,tmp.path());
    QJsonObject data{{"columns",QJsonArray{"name","volume","pressure"}},{"units",QJsonObject{{"name","1"},{"volume","m^3"},{"pressure","Pa"}}},{"rows",QJsonArray{QJsonArray{"A, \"B\"\nC","1.2345678901234567",QJsonValue(QJsonValue::Null)}}}};
    const QJsonObject source{{"run","20261020-123456-1"},{"engine_build","sha256-build"}};
    const auto r=writeExportTable(sessions,"test","bodies",data,source,false);
    u.check(!r.isError && r.structured.value("rows").toInt()==1 && r.extraContent.size()==2,"files and row count only");
    const auto path=r.structured.value("file").toString(); QFile csv(path); csv.open(QIODevice::ReadOnly); const auto bytes=csv.readAll(); csv.close();
    u.check(bytes.startsWith("\"name [1]\",\"volume [m^3]\",\"pressure [Pa]\"\r\n"),"headers contain column units");
    u.check(bytes.contains("\"A, \"\"B\"\"\nC\",\"1.2345678901234567\",\"\""),"RFC quoting, full precision and null cell");
    QFile json(path+".json"); json.open(QIODevice::ReadOnly); const auto meta=QJsonDocument::fromJson(json.readAll()).object(); json.close();
    u.check(meta.value("columns")==data.value("columns") && meta.value("units")==data.value("units") && meta.value("run")==source.value("run") && meta.value("engine_build")==source.value("engine_build") && !meta.value("time").toString().isEmpty() && meta.value("csv_sha256").toString().size()==64,"sidecar shape and provenance");
    const auto refused=writeExportTable(sessions,"test","bodies",data,source,false);
    u.check(refused.isError && refused.structured.value("needs_confirmation").toBool() && refused.structured.value("kind")==QJsonValue("overwrite"),"overwrite requires explicit approval");
    csv.open(QIODevice::ReadOnly); u.check(csv.readAll()==bytes,"refusal preserves existing bytes"); csv.close();
    u.check(!writeExportTable(sessions,"test","bodies",data,source,true).isError,"explicit replacement supported");
    u.check(writeExportTable(sessions,"../escape","bodies",data,source,false).isError,"name traversal refused");
    u.check(writeExportTable(sessions,"safe","unknown",data,source,false).isError,"unknown table refused");
    auto broken=data; broken["rows"]=QJsonArray{QJsonArray{"short"}};
    u.check(writeExportTable(sessions,"broken","bodies",broken,source,false).isError,"malformed row refused before write");
    policy.budget.diskGb=0; const auto quota=writeExportTable(sessions,"quota","bodies",data,source,false);
    u.check(quota.isError && quota.structured.value("needs_confirmation").toBool() && !QFileInfo::exists(QDir(tmp.path()).filePath("data/tables/quota-bodies.csv")),"disk budget enforced before output");
    policy.budget.diskGb=2; ExportWorkspace workspace; sessions.addWorkspace(&workspace,"export");
    JobManager jobs; ToolRegistry tools; registerExportTools(tools,sessions,pool,jobs);
    auto invoke=[&](QString name,QJsonArray tables) {
        bool done=false; ToolResult result;
        tools.find("export_data")->handler({{"session","export"},{"name",name},{"tables",tables}}, {},[&](const ToolResult &r) { result=r; done=true; });
        QElapsedTimer clock; clock.start();
        while(!done && clock.elapsed()<19000) QCoreApplication::processEvents(QEventLoop::AllEvents,5);
        u.check(done,"export completes asynchronously"); return result;
    };
    const auto paged=invoke("paged",{"vertices"});
    u.check(!paged.isError && workspace.pages==3 && workspace.bounds && paged.structured.value("files").toArray()[0].toObject().value("rows")==401,"element pages exhaust source at 200 per request");
    workspace.pages=0; workspace.total=200001;
    const auto capped=invoke("capped",{"vertices"});
    u.check(!capped.isError && workspace.pages==1000 && workspace.bounds && capped.structured.value("files").toArray()[0].toObject().value("rows")==200000 && !capped.structured.value("warnings").toArray().isEmpty(),"element cap returns warning and bounded rows");
    workspace.changeOnRead=true;
    const auto stale=invoke("stale",{"bodies"});
    u.check(stale.isError && !QFileInfo::exists(QDir(tmp.path()).filePath("data/tables/stale-bodies.csv")),"changed source during state read refuses stale body export");
    workspace.changeOnRead=false; workspace.changeBetweenTables=true;
    const auto changed=invoke("changed",{"bodies","moments"});
    u.check(changed.isError && !QFileInfo::exists(QDir(tmp.path()).filePath("data/tables/changed-moments.csv")),"changed source between queued tables refuses mixed export");
}
