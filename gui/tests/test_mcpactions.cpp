#include "unit.h"
#include "mcp/tools_actions.h"
#include "mcp/sessions.h"
#include "mcp/schema.h"
#include <QTemporaryDir>
#include <QFile>
namespace {
class ActionWorkspace:public Mcp::Workspace {
public:
    QString command; int submitted=0;
    QString id() const override { return "test"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    void submit(const QString &text,const QString &,std::function<void(Mcp::CommandOutcome)> done) override { command=text; ++submitted; Mcp::CommandOutcome r; r.ok=true; r.outcome="ok"; done(r); }
    void queryState(std::function<void(QJsonObject,QString)> done) override { done({{"model_present",true},{"capabilities",capabilities()}},{}); }
    void queryElements(const QJsonObject &,std::function<void(QJsonObject,QString)> done) override { done({},"unused"); }
    void cancel() override {}
    QJsonObject capabilities() const override { return {{"model_loaded",true},{"refinement",true},{"model_order_change",true}}; }
    bool loadModel(const QString &,QString *) override { return true; }
    std::optional<Fluid::FluidDesign> design() const override { return {}; }
    bool replaceDesign(const Fluid::FluidDesign &,const QString &,QString *) override { return true; }
    QString transcriptPath() const override { return {}; }
};
}
UNIT_SUITE(mcpActions)
{
    using namespace Mcp; QString why;
    for(auto kind:{ParamSpec::SelectedElement,ParamSpec::Count,ParamSpec::Number,ParamSpec::Enum,ParamSpec::FilePath,ParamSpec::Selector,ParamSpec::Text,ParamSpec::Name,ParamSpec::Quoted}) {
        ParamSpec p; p.kind=kind; p.choices={"a","b"};
        const auto schema=parameterSchema(p);
        u.check(kind==ParamSpec::Number?schema["type"].isArray():schema["type"]==QJsonValue(kind==ParamSpec::Count?"integer":"string"),"schema maps parameter kind");
        if(kind==ParamSpec::Enum) u.check(schema["enum"].toArray()==QJsonArray{"a","b"},"enum choices retained");
    }
    const auto *scale=Actions::find("evolve.scale"); const auto scaleSchema=actionSchema(*scale);
    u.check(validateArgs(scaleSchema,{{"value",0.2}},&why) && validateArgs(scaleSchema,{{"value","1/5"}},&why) && !validateArgs(scaleSchema,{{"value",true}},&why),"Number accepts literal/expression and refuses boolean");
    QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true); EnginePool pool(policy,[] { return new HeadlessWorkspace; });
    SessionManager sessions(pool,policy,tmp.path()); ActionWorkspace workspace; sessions.addWorkspace(&workspace,"test");
    ToolRegistry tools; tools.setEnabledToolsets({"advanced"}); registerActionTools(tools,sessions);
    auto run=[&](const QString &id,const QJsonObject &params) { ToolResult result; bool replied=false; tools.find("action_run")->handler({{"session","test"},{"id",id},{"params",params}}, {},[&](const ToolResult &r) { result=r; replied=true; }); u.check(replied,"action reply"); return result; };
    for(const auto &entry:QVector<QPair<QString,QJsonObject>>{{"evolve.scale",{{"value",0.2}}},{"model.order",{{"order","linear"}}},{"mesh.refine",{}}}) {
        const auto *action=Actions::find(entry.first); auto values=Actions::defaults(*action);
        for(auto it=entry.second.begin();it!=entry.second.end();++it) values[it.key()]=it.value().isString()?it.value().toString():QString::number(it.value().toDouble(),'g',17);
        const auto expected=Actions::preview(*action,values,&why); const auto result=run(entry.first,entry.second);
        u.check(!result.isError && workspace.command==expected && !expected.isEmpty(),"real number/choice/parameterless action uses exact form preview");
    }
    u.check(workspace.command=="'r'","refine uses quoted built-in letter");
    const int before=workspace.submitted;
    const auto *preferences=Actions::find("automation.preferences");
    u.check(preferences && preferences->coverageRow=="automation.connect" && !preferences->needsModel,"Automation is a registered GUI-local action");
    u.check(run("automation.preferences",{}).isError && workspace.submitted==before,"agent action_run cannot open or edit Automation preferences");
    QDir().mkpath(tmp.path()+"/doc"); QFile guide(tmp.path()+"/user-guide.html"); guide.open(QIODevice::WriteOnly); guide.write("<a name=\"automation\"></a>"); guide.close();
    u.check(preferences && Actions::manualPath(*preferences,tmp.path()+"/doc")==guide.fileName(),"Automation manual resolves in the shipped package layout");
    u.check(run("evolve.scale",{{"value",true}}).isError && workspace.submitted==before,"bad parameter never submitted");
    u.check(Actions::find("file.dump")!=nullptr,"real file-output action exists");
    const auto outside=run("file.dump",{{"path",QDir(tmp.path()).filePath("../outside.fe")}});
    u.check(outside.isError && outside.structured["error"].toString().contains("outside writable roots") && workspace.submitted==before,"action file path obeys policy");
    const auto *merge=Actions::find("mesh.vertex_merge"); u.check(merge!=nullptr,"real captured-selection action exists");
    if(merge) {
        QJsonObject params;
        for(const auto &p:merge->parameters) params[p.id]=p.kind==ParamSpec::Count?QJsonValue(p.defaultValue.toInt()):QJsonValue(p.kind==ParamSpec::SelectedElement?"1":p.defaultValue);
        const auto captured=run(merge->id,params);
        u.check(captured.isError && captured.structured["error"].toString().contains("generation and revision") && workspace.submitted==before,"ordinal cannot forge a selection capture");
    }
    ToolResult listed;
    tools.find("actions_list")->handler({{"session","test"},{"filter","mesh.refine"}}, {},[&](const ToolResult &r){listed=r;});
    u.check(!listed.isError && !listed.structured["actions"].toArray().isEmpty(),"registry listing reads published state");
    tools.find("actions_list")->handler({{"available_only",true}}, {},[&](const ToolResult &r){listed=r;});
    u.check(listed.isError,"availability filtering requires explicit session");
}
