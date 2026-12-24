#include "unit.h"
#include "mcp/tools_export.h"
#include "mcp/sessions.h"
#include "mcp/schema.h"
#include "mcp/jobs.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QDir>
#include <QFile>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QTemporaryDir>
namespace {
class ExportWorkspace:public Mcp::Workspace {
public:
    qint64 rev=1; bool changeOnRead=false,changeBetweenTables=false;
    int pages=0,total=401,replyAfterMs=0; bool bounds=true;
    std::function<void()> onPage; // runs while a page request is outstanding
    QString id() const override { return "export"; }
    QString representation,dimension;
    QString kind() const override { return "fake"; }
    bool busy() const override { return false; }
    qint64 revision() const override { return rev; }
    qint64 generation() const override { return 1; }
    QString engineBuild() const override { return "test-build"; }
    void submit(const QString &,const QString &,std::function<void(Mcp::CommandOutcome)>) override {}
    void queryState(std::function<void(QJsonObject,QString)> done) override {
        if(changeOnRead) ++rev;
        if(changeBetweenTables) QTimer::singleShot(0,this,[this] { ++rev; });
        done({{"representation",representation},{"surface_dimension",dimension},{"bodies",QJsonArray{QJsonObject{{"id","1"},{"volume","1.2345678901234567"}}}}},{});
    }
    void queryElements(const QJsonObject &a,std::function<void(QJsonObject,QString)> done) override {
        const int offset=a.value("offset").toString().toInt(),limit=a.value("limit").toString().toInt();
        bounds=bounds && limit>0 && limit<=200; ++pages; QJsonArray rows;
        for(int i=offset;i<qMin(total,offset+limit);++i) rows.append(QJsonObject{{"id",QString::number(i)},{"coordinates",QJsonArray{"1.2345678901234567","0","0"}}});
        if(!dimension.isEmpty()) for(int i=0;i<rows.size();++i) { auto row=rows[i].toObject(); row["area"]="1"; rows[i]=row; }
        const QJsonObject page{{"representation",representation},{"surface_dimension",dimension},{"elements",rows},{"more",offset+rows.size()<total},{"next_offset",QString::number(offset+rows.size())}};
        if(onPage) onPage();
        if(replyAfterMs>0) QTimer::singleShot(replyAfterMs,this,[done,page] { done(page,{}); });
        else done(page,{});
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
    // FIX-225: a failure on either file leaves the earlier pair as it was.
    auto contents=[](const QString &file) { QFile f(file); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray("missing"); };
    auto listing=[&path] { return QFileInfo(path).dir().entryList(QDir::Files|QDir::Hidden,QDir::Name); };
    auto newer=data; newer["rows"]=QJsonArray{QJsonArray{"B","2","3"}};
    const auto oldCsv=contents(path),oldJson=contents(path+".json"); const auto oldFiles=listing();
    for(const auto &blocked:{path+".json",path}) {
        const QString which=blocked==path?"table":"sidecar";
        const auto usual=QFile::permissions(blocked); QFile::setPermissions(blocked,QFile::ReadOwner|QFile::ReadUser);
        const auto failed=writeExportTable(sessions,"test","bodies",newer,source,true); QFile::setPermissions(blocked,usual);
        u.check(failed.isError && contents(path)==oldCsv && contents(path+".json")==oldJson && listing()==oldFiles,"FIX-225 read-only "+which+" keeps the earlier pair and leaves no other file");
#ifdef Q_OS_WIN
        QFile reader(blocked); reader.open(QIODevice::ReadOnly); // Windows refuses to replace a file another reader holds
        const auto held=writeExportTable(sessions,"test","bodies",newer,source,true); reader.close();
        u.check(held.isError && contents(path)==oldCsv && contents(path+".json")==oldJson && listing()==oldFiles,"FIX-225 "+which+" open in another program keeps the earlier pair");
#endif
    }
    QFile::remove(path); QFile::setPermissions(path+".json",QFile::ReadOwner|QFile::ReadUser);
    const auto half=writeExportTable(sessions,"test","bodies",newer,source,true); QFile::setPermissions(path+".json",QFile::ReadOwner|QFile::WriteOwner|QFile::ReadUser|QFile::WriteUser);
    u.check(half.isError && !QFileInfo::exists(path) && contents(path+".json")==oldJson,"FIX-225 a new table is not left beside an old sidecar");
    const auto renewed=writeExportTable(sessions,"test","bodies",newer,source,true);
    const auto renewedMeta=QJsonDocument::fromJson(contents(path+".json")).object();
    u.check(!renewed.isError && contents(path)!=oldCsv && listing()==oldFiles && renewedMeta.value("csv_sha256").toString().toLatin1()==QCryptographicHash::hash(contents(path),QCryptographicHash::Sha256).toHex(),"FIX-225 a successful replacement matches its sidecar and leaves no other file");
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
    // FIX-231: a string model's bodies are areas, and its facets too.
    workspace.total=1; workspace.representation="string"; workspace.dimension="1";
    const auto planar=invoke("planar",{"bodies","facets"}); const auto tables=[&](const QString &file) { return contents(QDir(tmp.path()).filePath("data/tables/"+file)); };
    u.check(!planar.isError && tables("planar-bodies.csv").contains("volume [model_length^2]") && tables("planar-bodies.csv").contains("target_volume [model_length^2]") && tables("planar-facets.csv").contains("area [model_length^2]"),"FIX-231 string model tables");
    workspace.representation="soapfilm"; workspace.dimension="2"; const auto film=invoke("film",{"bodies","facets"});
    u.check(!film.isError && tables("film-bodies.csv").contains("volume [model_length^3]") && tables("film-facets.csv").contains("area [model_length^2]"),"FIX-231 soap film tables keep their units");
    workspace.representation="simplex"; workspace.dimension="3"; const auto cell=invoke("cell",{"bodies","facets"});
    u.check(!cell.isError && tables("cell-bodies.csv").contains("volume [model_length^4]") && tables("cell-facets.csv").contains("area [model_length^3]"),"FIX-231 simplex tables");
    workspace.representation.clear(); workspace.dimension.clear();
    workspace.pages=0; workspace.total=200001;
    const auto capped=invoke("capped",{"vertices"});
    u.check(!capped.isError && workspace.pages==1000 && workspace.bounds && capped.structured.value("files").toArray()[0].toObject().value("rows")==200000 && !capped.structured.value("warnings").toArray().isEmpty(),"element cap returns warning and bounded rows");
    workspace.changeOnRead=true;
    const auto stale=invoke("stale",{"bodies"});
    u.check(stale.isError && !QFileInfo::exists(QDir(tmp.path()).filePath("data/tables/stale-bodies.csv")),"changed source during state read refuses stale body export");
    workspace.changeOnRead=false; workspace.changeBetweenTables=true;
    const auto changed=invoke("changed",{"bodies","moments"});
    u.check(changed.isError && !QFileInfo::exists(QDir(tmp.path()).filePath("data/tables/changed-moments.csv")),"changed source between queued tables refuses mixed export");
    // FIX-241: the failure lists the table that was already written.
    const auto kept=changed.structured.value("files").toArray();
    u.check(kept.size()==1 && kept[0].toObject().value("table")==QJsonValue("bodies") && QFileInfo::exists(kept[0].toObject().value("file").toString()) && QFileInfo::exists(kept[0].toObject().value("sidecar").toString())
            && changed.structured.value("artifacts").toArray().size()==2 && changed.extraContent.size()==2,"FIX-241 failed export lists the files it already wrote");
    u.check(changed.structured.value("state")==QJsonValue("failed") && changed.structured.value("error").toString().contains("Session changed") && changed.summary.contains("1 table"),"FIX-241 failure keeps its reason and counts the written tables: "+changed.summary);
    u.check(stale.structured.value("files").toArray().isEmpty(),"FIX-241 failure before any table lists none");
    // FIX-240 and FIX-242: a stop while a page is outstanding publishes nothing
    // more, and the first reply already carries the job state.
    workspace.changeBetweenTables=false; const QDir out(QDir(tmp.path()).filePath("data/tables"));
    auto ended=[&](const ToolResult &r,const QString &what) {
        const auto job=jobs.status(r.structured.value("id").toString());
        u.check(r.isError && r.structured.value("state")==QJsonValue("cancelled") && job && job->state=="cancelled" && !r.structured.value("error").toString().isEmpty(),"FIX-242 "+what+" returns the job id and cancelled state");
    };
    workspace.onPage=[&jobs] { jobs.cancel(jobs.current()); };
    workspace.total=100; workspace.pages=0;
    auto stopped=invoke("onepage",{"vertices"}); ended(stopped,"one-page stop");
    u.check(workspace.pages==1 && out.entryList({"onepage-*"}).isEmpty(),"FIX-240 stop during the only page publishes nothing");
    workspace.total=401; workspace.pages=0;
    stopped=invoke("firstpage",{"vertices"}); ended(stopped,"first-page stop");
    u.check(workspace.pages==1 && out.entryList({"firstpage-*"}).isEmpty(),"FIX-240 stop during a non-final page publishes nothing");
    workspace.onPage=[&] { if(workspace.pages==3) jobs.cancel(jobs.current()); }; workspace.pages=0;
    stopped=invoke("lastpage",{"bodies","vertices"}); ended(stopped,"last-page stop");
    u.check(workspace.pages==3 && out.entryList({"lastpage-vertices*"}).isEmpty() && out.entryList({"lastpage-*"}).size()==2 && stopped.structured.value("files").toArray().size()==1,"FIX-240 stop during the last page keeps and lists only the earlier table");
    workspace.onPage={}; workspace.total=100; bool answered=false; ToolResult early;
    tools.find("export_data")->handler({{"session","export"},{"name","queued"},{"tables",QJsonArray{"vertices"}}}, {},[&](const ToolResult &r) { early=r; answered=true; });
    jobs.cancel(jobs.current()); u.check(answered,"stop before the job starts replies at once"); ended(early,"queued stop");
    workspace.replyAfterMs=400; const double allowance=jobs.hourBudget; jobs.hourBudget=(jobs.runtimeSeconds()+0.1)/3600;
    const auto spent=invoke("budget",{"vertices"}); jobs.hourBudget=allowance; workspace.replyAfterMs=0; ended(spent,"budget stop");
    u.check(spent.structured.value("needs_confirmation").toBool() && spent.structured.value("kind")==QJsonValue("over_budget") && out.entryList({"budget-*"}).isEmpty(),"FIX-242 budget stop says which budget ended it");
    const auto complete=invoke("complete",{"vertices"});
    u.check(!complete.isError && complete.structured.value("state")==QJsonValue("done") && jobs.status(complete.structured.value("id").toString()) && complete.structured.value("files").toArray().size()==1,"FIX-242 a finished export carries its job id and state too");
}
