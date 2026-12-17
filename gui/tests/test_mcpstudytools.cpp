#include "unit.h"
#include "mcp/tools_study.h"
#include "mcp/sessions.h"
#include "mcp/schema.h"
#include "mcp/jobs.h"
#include "fluid/datafiledoc.h"
#include "fluid/generator.h"
#include "fluid/templates.h"
#include <QDir>
#include <QTemporaryDir>
namespace {
class StudyWorkspace:public Mcp::Workspace {
public:
    Fluid::FluidDesign document; bool occupied=false; int loads=0;
    QString id() const override { return "fake"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return occupied; }
    void submit(const QString &,const QString &,std::function<void(Mcp::CommandOutcome)>) override {}
    void queryState(std::function<void(QJsonObject,QString)>) override {}
    void queryElements(const QJsonObject &,std::function<void(QJsonObject,QString)>) override {}
    void cancel() override {}
    QJsonObject capabilities() const override { return {}; }
    bool loadModel(const QString &,QString *) override { ++loads; return true; }
    std::optional<Fluid::FluidDesign> design() const override { return document; }
    bool replaceDesign(const Fluid::FluidDesign &,const QString &,QString *) override { return false; }
    QString transcriptPath() const override { return {}; }
};
class NumericalWorkspace:public StudyWorkspace {
public:
    bool supported=true,loaded=true,defer=false,change=false;int plain=0,selected=0;qint64 rev=2;
    QJsonObject state;QString error;std::function<void(QJsonObject,QString)> pending;
    qint64 generation() const override { return 1; }
    qint64 revision() const override { return rev; }
    QJsonObject capabilities() const override { return {{"state_numerical_details",supported},{"model_loaded",loaded}}; }
    void queryState(std::function<void(QJsonObject,QString)> done) override { ++plain;done(state,error); }
    void queryNumericalDetails(std::function<void(QJsonObject,QString)> done) override {
        ++selected;if(defer)pending=std::move(done);else { if(change)++rev;done(state,error); }
    }
};
}
UNIT_SUITE(mcpNumericalState)
{
    NumericalWorkspace w;w.state={{"detail_profile","numerical"},{"detail_truncated",false}};
    for(const auto &name:{"bodies","parameters","quantities","constraints","boundaries"}) { w.state[name]=QJsonArray{};w.state[QString(name)+"_listed"]="0"; }
    const auto complete=w.state;QString error;QJsonObject value;
    auto read=[&] { error="unreplied";w.queryNumericalState([&](QJsonObject s,QString e){value=s;error=e;}); };
    read();u.check(error.isEmpty()&&value==complete&&w.selected==1&&w.plain==0,"capable workspace accepts exact complete numerical reply");
    w.supported=false;w.state={{"legacy",true},{"detail_truncated",true}};read();
    u.check(error.isEmpty()&&value["legacy"].toBool()&&w.plain==1&&w.selected==1,"older engine keeps legacy truncated evidence and consumer refusal path");
    w.supported=true;
    w.loaded=false;w.state={{"model_present",false}};read();
    u.check(error.isEmpty()&&!value["model_present"].toBool()&&w.plain==2&&w.selected==1,"no-model state remains readable without a numerical query");w.loaded=true;
    for(const auto &name:{"detail_profile","detail_truncated","parameters","quantities","bodies","constraints","boundaries","parameters_listed"}) {
        w.state=complete;w.state.remove(name);read();u.check(!error.isEmpty(),"missing numerical profile/list metadata refused: "+QString(name));
    }
    w.state=complete;w.state["detail_truncated"]=true;read();
    u.check(!error.isEmpty()&&value["detail_truncated"].toBool(),"truncation refuses without erasing failed engine evidence");
    w.state=complete;w.state["parameters_listed"]="1";read();u.check(!error.isEmpty(),"contradictory numerical list size refused");
    w.state=complete;w.state["detail_profile"]="other";read();u.check(!error.isEmpty(),"wrong profile never relabelled");
    w.state=complete;w.change=true;read();u.check(!error.isEmpty(),"source revision change during numerical read refused");w.change=false;
    w.error="transport refused";read();u.check(error==w.error,"transport error retained");w.error.clear();
    const int selected=w.selected;w.occupied=true;read();u.check(error=="busy"&&w.selected==selected,"busy read refuses before a query");
    error.clear();auto *closed=new NumericalWorkspace;closed->defer=true;closed->queryNumericalState([&](QJsonObject,QString e){error=e;});
    auto pending=std::move(closed->pending);delete closed;pending(complete,{});
    u.check(!error.isEmpty(),"closed workspace reply is safe and cannot certify state");
}
UNIT_SUITE(mcpStudyTools)
{
    using namespace Mcp; QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true);
    EnginePool pool(policy,[]()->HeadlessWorkspace* { return nullptr; }); SessionManager sessions(pool,policy,tmp.path());
    StudyWorkspace w; QString why; auto templateDesign=Fluid::loadTemplate(":/fluid/templates/01-sessile-drop.fe",&why);
    u.check(bool(templateDesign),"template fixture loads"); if(!templateDesign) return;
    w.document=*templateDesign; w.document.name="MCP study"; w.document.userText="// user text survives generation\n";
    sessions.addWorkspace(&w,"fake"); ToolRegistry tools; JobManager jobs; registerStudyTools(tools,sessions,pool,jobs);
    auto call=[&](const QString &name,QJsonObject args) {
        args["session"]="fake"; ToolResult result; bool replied=false; QString why;
        u.check(validateArgs(tools.find(name)->inputSchema,args,&why),"valid arguments");
        tools.find(name)->handler(args,{},[&](const ToolResult &r) { result=r; replied=true; });
        u.check(replied,"synchronous refusal or generation reply");
        if(!result.isError) u.check(validateArgs(tools.find(name)->outputSchema,result.structured,&why),"output schema");
        return result;
    };
    auto r=call("design_generate",{}); const QString path=r.structured.value("path").toString();
    u.check(!r.isError && path==QDir(tmp.path()).filePath("designs/MCP_study.generated.fe") && r.extraContent.size()==1,"default project path and resource link");
    QFile file(path); file.open(QIODevice::ReadOnly); const auto bytes=file.readAll(); file.close();
    const auto read=Fluid::readDesignFile(bytes);
    u.check(read.design && read.design->serialize()==w.document.serialize() && read.userText==w.document.userText && bytes.contains("vertices"),"generated mesh with exact embedded document and user text");
    u.check(r.structured.value("diagnostics").toObject().value("errors").toArray().isEmpty() && r.structured.value("scales").toObject().value("L0").toDouble()>0,"diagnostics and scales");
    u.near(r.structured.value("bond").toObject().value("Water").toDouble(),1,0,"capillary-scaled template declares unit Bond number");
    {
        // N3 (FIX-089): coefficient, tension and signed Bo are separate explicit fields.
        auto num=[](const QJsonValue &v) { return v.isString()?v.toString().toDouble():v.isDouble()?v.toDouble():double(NAN); };
        auto detail=r.structured.value("bond_detail").toObject().value("Water").toObject();
        u.check(num(detail.value("coefficient"))==num(r.structured.value("bond").toObject().value("Water"))&&num(detail.value("tension"))==1&&num(detail.value("signed"))==1&&r.structured.value("bond_requested").isNull(),
            "SI generate: coefficient equals the legacy bond field, no typed Bo");
        const auto saved=w.document; w.document.units.system="dimensionless"; w.document.units.lengthScale="1"; w.document.gravity.enabled=true; w.document.gravity.bond="0.3";
        for(auto &f:w.document.fluids) if(f.name=="Water") f.tension="72.75";
        auto g=call("design_generate",{{"path","bond-dimensionless.fe"}}); detail=g.structured.value("bond_detail").toObject().value("Water").toObject();
        const double coefficient=num(detail.value("coefficient")),tension=num(detail.value("tension")),sign=num(detail.value("signed"));
        u.check(!g.isError&&num(g.structured.value("bond_requested"))==0.3,"dimensionless generate reports the typed Bo: "+g.summary);
        u.near(coefficient,num(g.structured.value("bond").toObject().value("Water")),0,"dimensionless coefficient equals the legacy bond field");
        u.near(tension,72.75,0,"dimensionless tension is the emitted body tension");
        u.near(sign,coefficient/tension,1e-9,"signed Bo is coefficient over tension (compact replies keep 10 digits)");
        u.check(sign>0&&sign<=0.3,"signed Bo is density-adjusted and need not equal the typed value");
        w.document=saved;
    }
    r=call("design_generate",{}); u.check(r.isError && r.structured.value("kind")=="overwrite","generation asks before replacing output");
    r=call("design_generate",{{"overwrite",true}}); u.check(!r.isError,"explicit overwrite");
    file.open(QIODevice::ReadOnly); u.check(file.readAll()==bytes,"unchanged document reuses exact generated bytes"); file.close();
    r=call("design_generate",{{"path","../../escape.fe"}}); u.check(r.isError,"outside-root output refused");
    r=call("design_generate",{{"path","bad.txt"}}); u.check(r.isError,"requires datafile suffix");
    policy.budget.diskGb=0; r=call("design_generate",{{"path","budget.fe"}});
    u.check(r.isError && r.structured.value("kind")=="over_budget" && !QFileInfo::exists(QDir(tmp.path()).filePath("budget.fe")),"disk budget refuses before creation"); policy.budget.diskGb=2;
    r=call("results_get",{}); u.check(r.isError,"no report without an applied generation");
    policy.budget.engines=0; r=call("design_apply",{});
    u.check(r.isError && r.structured.value("kind")=="over_budget" && w.loads==0,"required disposable validation cannot bypass engine budget or alter active model"); policy.budget.engines=4;
    r=call("design_apply",{}); u.check(r.isError && w.loads==0,"failed disposable engine launch preserves active model");
    w.occupied=true; r=call("design_apply",{}); u.check(r.isError && w.loads==0,"busy session refused"); w.occupied=false;
    w.document.parameters[0].expression="missing_parameter";
    r=call("design_generate",{{"path","invalid.fe"}});
    u.check(r.isError && !QFileInfo::exists(QDir(tmp.path()).filePath("invalid.fe")),"invalid expression diagnostics prevent generated file creation");
    Fluid::GeneratedStudy study; study.scales.L0=2; study.bodyNames["1"]="Gas"; study.bodyMomentQuantities["1"]={"mx","my","mz"};
    QJsonObject state{{"volumes_current",true},{"values_stale",false},{"bodies",QJsonArray{QJsonObject{{"ordinal","1"},{"volume","4"}}}},
        {"quantities",QJsonArray{QJsonObject{{"name","mx"},{"value","8"}},QJsonObject{{"name","my"},{"value","-4"}},QJsonObject{{"name","mz"},{"value","0"}}}}};
    auto momentTable=bodyMomentTable(study,state,true,false); auto row=momentTable["rows"].toArray()[0].toArray();
    u.check(row[1]==QJsonValue("32") && row[2]==QJsonValue("128") && row[3]==QJsonValue("-64") && row[5]==QJsonValue("4") && row[6]==QJsonValue("-2"),"engine moments convert with L cubed/fourth and centroid length scale");
    u.check(momentTable["units"].toObject()["M_x"]==QJsonValue("m^4"),"first volume moments have length to fourth units");
    auto quantities=state["quantities"].toArray(); auto q=quantities[0].toObject(); q["stale"]=true; quantities[0]=q; state["quantities"]=quantities;
    row=bodyMomentTable(study,state,true,false)["rows"].toArray()[0].toArray();
    u.check(row[2].isNull() && row[5].isNull() && row[3].isString(),"stale moment and centroid unavailable without hiding current axes");
    state["volumes_current"]=false; row=bodyMomentTable(study,state,true,false)["rows"].toArray()[0].toArray();
    u.check(row[1].isNull() && row[6].isNull(),"stale volume cannot give a centroid");
    state["detail_truncated"]=true; state["volumes_current"]=true; quantities=state["quantities"].toArray(); quantities.removeAt(1); state["quantities"]=quantities; row=bodyMomentTable(study,state,true,false)["rows"].toArray()[0].toArray();
    u.check(row[3].isNull() && row[4].isString() && row[1].isString(),"truncated state: an absent moment is unavailable, listed current values stay valid (D-278)");
    state["detail_truncated"]=false; state["values_stale"]=true; row=bodyMomentTable(study,state,true,false)["rows"].toArray()[0].toArray();
    u.check(row[4].isNull() && row[1].isString(),"values_stale refuses published moments but not a current body volume, as on the desktop");
    u.check(tools.find("moments_get") && tools.find("moments_get")->toolset=="design","moments tool registered in design toolset");
}
// T5: one budget enumeration per write group, refusals before any byte, and
// cleanup of files the group created when a later write fails.
UNIT_SUITE(mcpStudyWriteGroup)
{
    using namespace Mcp; QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true);
    EnginePool pool(policy,[]()->HeadlessWorkspace* { return nullptr; }); SessionManager sessions(pool,policy,tmp.path());
    const QDir root(tmp.path()); const QString a=root.filePath("out/a.csv"),b=root.filePath("out/a.csv.json");
    const QByteArray big(4096,'x'),small(16,'y'); const double gb=1024.0*1024*1024; QString why;
    auto writeFile=[](const QString &path,const QByteArray &bytes) { QDir().mkpath(QFileInfo(path).absolutePath()); QFile f(path); f.open(QIODevice::WriteOnly); f.write(bytes); };
    resetStorageScanStats();
    u.check(writeStudyFiles(sessions,{{a,big},{b,small}},false,&why) && QFileInfo(a).size()==4096 && QFileInfo(b).size()==16,"group writes both files: "+why);
    u.check(storageScanStats().scans==1 && storageScanStats().lastRoot==tmp.path(),"one enumeration for a two-file group");
    resetStorageScanStats();
    u.check(!writeStudyFiles(sessions,{{root.filePath("c.csv"),small},{b,small}},false,&why) && why=="overwrite" && !QFileInfo::exists(root.filePath("c.csv")),"existing second file refuses before the first is written");
    u.check(storageScanStats().scans==0,"overwrite refusal needs no enumeration");
    u.check(!writeStudyFiles(sessions,{{root.filePath("d.csv"),small},{root.filePath("../escape.csv"),small}},false,&why) && !QFileInfo::exists(root.filePath("d.csv")),"outside-root second path refuses the whole group");
    u.check(!writeStudyFiles(sessions,{{root.filePath("e.csv"),small},{root.filePath("./e.csv"),small}},false,&why) && !QFileInfo::exists(root.filePath("e.csv")),"duplicate path refused");
    const qint64 used=4096+16;
    policy.budget.diskGb=(used+4096+2048)/gb;
    u.check(!writeStudyFiles(sessions,{{root.filePath("f.csv"),big},{root.filePath("g.csv"),big}},false,&why) && why=="over_budget" && !QFileInfo::exists(root.filePath("f.csv")) && !QFileInfo::exists(root.filePath("g.csv")),"aggregate growth over budget refuses although the first write fits alone");
    u.check(writeStudyFiles(sessions,{{a,small},{b,small}},true,&why) && QFileInfo(a).size()==16,"replacement credits the replaced bytes: "+why);
    policy.budget.diskGb=(32+4096)/gb;
    writeFile(root.filePath("external.bin"),big);
    u.check(!writeStudyFiles(sessions,{{root.filePath("h.csv"),small}},false,&why) && why=="over_budget","external growth since the last group is counted (no cached total)");
    QFile::remove(root.filePath("external.bin")); policy.budget.diskGb=2;
    QDir().mkpath(root.filePath("blocked.json"));
    u.check(!writeStudyFiles(sessions,{{root.filePath("i.csv"),small},{root.filePath("blocked.json"),small}},true,&why) && why=="Cannot write output file" && !QFileInfo::exists(root.filePath("i.csv")),"failed later write removes the file the group created");
    u.check(QFileInfo(a).size()==16 && QFileInfo(b).size()==16,"earlier groups untouched by a failed group");
}
