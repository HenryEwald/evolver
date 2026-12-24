#include "unit.h"
#include "assist/consentgate.h"
#include "mcp/tools_actions.h"
#include "mcp/sessions.h"
#include "mcp/schema.h"
#include <QDir>
#include <QTemporaryDir>
#include <QFile>
namespace {
class ActionWorkspace:public Mcp::Workspace {
public:
    QString command; int submitted=0;
    bool capturing=false,occupied=false;int captures=0,remembered=0;QByteArray tail;
    void rememberCapturedView(const QJsonObject &) override { ++remembered; }
    Mcp::ViewCapture captureView(const QString &name,bool) override {
        if(!capturing)return Workspace::captureView(name,false);
        ++captures;return {QByteArray::fromBase64("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+aV1kAAAAASUVORK5CYII=")+tail,{{"saved_view",name},{"display_only",true},{"width",1},{"height",1}}, {}};
    }
    QString id() const override { return "test"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return occupied; }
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
    for(const auto &spec:Actions::all()) {
        const auto values=Actions::defaults(spec);
        QString error;
        const auto expected=Actions::preview(spec,values,&error);
        const auto prepared=Actions::prepare(spec,values,{},false);
        u.check(prepared.command==expected && prepared.error==error &&
                prepared.capability.state==Actions::availability(spec,{},false).state,
                "preserve preview bytes and unknown capability for "+spec.id);
    }
    QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true); EnginePool pool(policy,[] { return new HeadlessWorkspace; });
    SessionManager sessions(pool,policy,tmp.path()); ActionWorkspace workspace; sessions.addWorkspace(&workspace,"test");
    ToolRegistry tools; tools.setEnabledToolsets({"advanced"}); registerActionTools(tools,sessions);
    auto run=[&](const QString &id,const QJsonObject &params) { ToolResult result; bool replied=false; tools.find("action_run")->handler({{"session","test"},{"id",id},{"params",params}}, {},[&](const ToolResult &r) { result=r; replied=true; }); u.check(replied,"action reply"); return result; };
    for(const auto &entry:QVector<QPair<QString,QJsonObject>>{{"evolve.scale",{{"value",0.2}}},{"model.order",{{"order","linear"}}},{"mesh.refine",{}}}) {
        const auto *action=Actions::find(entry.first); auto values=Actions::defaults(*action);
        for(auto it=entry.second.begin();it!=entry.second.end();++it) values[it.key()]=actionArgText(it.value());
        const auto expected=Actions::preview(*action,values,&why); const auto result=run(entry.first,entry.second);
        u.check(!result.isError && workspace.command==expected && !expected.isEmpty(),"real number/choice/parameterless action uses exact form preview");
        if(entry.first=="evolve.scale") u.check(workspace.command.contains("0.2") && !workspace.command.contains("0.2000"),"action_run sends 0.2 as the form would, not 0.20000000000000001: "+workspace.command);
    }
    u.check(workspace.command=="'r'","refine uses quoted built-in letter");
    // D-226 excludes advanced tools from attachment. Exercise the enabled
    // registry with the real gate and count Workspace submissions here.
    QString level="explain";
    Assist::ConsentGate gate([&] { return level; },Assist::ConsentGate::changesFrom(tools));
    const QJsonObject action{{"session","test"},{"id","evolve.recalc"},{"params",QJsonObject{}}};
    gate.approvePlan("once",{{"action_run",action,{}}});
    const int start=workspace.submitted;
    auto attempt=[&](const QString &id,const QString &plan) {
        auto request=action;
        request["id"]=id;
        if(!gate.check("action_run",request,plan).allowed) return false;
        return !run(id,{}).isError;
    };
    u.check(!attempt("evolve.recalc","once") && workspace.submitted==start,"Explain refuses even a matching action");
    level="ask";
    u.check(!attempt("evolve.recalc",{}) && !attempt("mesh.refine","once") && workspace.submitted==start,
            "Ask refuses absent or mismatched action approval");
    u.check(attempt("evolve.recalc","once") && workspace.command=="recalc" && workspace.submitted==start+1,
            "exact approved action submits once");
    u.check(!attempt("evolve.recalc","once") && workspace.submitted==start+1,"spent action cannot replay");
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
    tools.setEnabledToolsets({"advanced","research"});const auto *capture=tools.find("viewport_capture");
    auto shot=[&](QJsonObject args,ToolContext ctx=ToolContext{}) { ToolResult r;capture->handler(args,ctx,[&](const ToolResult &v){r=v;});return r; };
    QJsonObject args{{"session","test"},{"path","view.png"},{"saved_view","Front"}};
    u.check(shot(args).isError&&!QFile::exists(tmp.path()+"/view.png"),"headless refuses capture without synthesizing an image");
    workspace.capturing=true;
    auto bad=args;bad["path"]="../outside.png";
    u.check(shot(bad).isError&&workspace.captures==0,"capture root refusal precedes framebuffer access");
    bad=args;bad["path"]="model.fe";u.check(shot(bad).isError&&workspace.captures==0,"capture cannot overwrite a model file");
    workspace.occupied=true;u.check(shot(args).isError&&workspace.captures==0,"busy capture refuses without work");workspace.occupied=false;
    ToolContext cancelled;cancelled.cancelled=[]{return true;};u.check(shot(args,cancelled).isError&&workspace.captures==0,"cancelled capture creates no file");
    const auto saved=shot(args);u.check(!saved.isError&&QFile::exists(tmp.path()+"/view.png.json")&&saved.extraContent.size()==2,"capture writes linked PNG and view sidecar without unsolicited image");
    QFile png(tmp.path()+"/view.png");png.open(QIODevice::ReadOnly);const auto original=png.readAll();png.close();
    u.check(shot(args).structured["needs_confirmation"].toBool()&&workspace.captures==1,"existing output requires explicit overwrite before capture");
    args["overwrite"]=true;args["return_image"]=true;
    const auto imageReply=shot(args);u.check(!imageReply.isError&&imageReply.extraContent.last().toObject()["type"]==QJsonValue("image"),"explicit image request returns PNG image block");
    // FIX-224: a failed replacement leaves the earlier image and its sidecar.
    auto contents=[](const QString &file) { QFile f(file);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray("missing"); };
    const QString image=tmp.path()+"/view.png",sidecar=image+".json";const auto oldImage=contents(image),oldMeta=contents(sidecar);
    const auto oldFiles=QDir(tmp.path()).entryList(QDir::Files|QDir::Hidden,QDir::Name);const int views=workspace.remembered;workspace.tail="new";
    for(const auto &blocked:{sidecar,image}) {
        const auto usual=QFile::permissions(blocked);QFile::setPermissions(blocked,QFile::ReadOwner|QFile::ReadUser);
        const auto failed=shot(args);QFile::setPermissions(blocked,usual);
        u.check(failed.isError&&contents(image)==oldImage&&contents(sidecar)==oldMeta&&workspace.remembered==views&&QDir(tmp.path()).entryList(QDir::Files|QDir::Hidden,QDir::Name)==oldFiles,
                "FIX-224 failed replacement keeps the earlier pair and saved view: "+QFileInfo(blocked).fileName());
    }
    u.check(!shot(args).isError&&contents(image)==oldImage+"new"&&contents(sidecar)!=oldMeta&&workspace.remembered==views+1&&QDir(tmp.path()).entryList(QDir::Files|QDir::Hidden,QDir::Name)==oldFiles,"FIX-224 replacement updates image, sidecar and saved view");
    workspace.tail.clear();shot(args);
    policy.budget.diskGb=0;const int remembered=workspace.remembered;const auto over=shot(args);png.open(QIODevice::ReadOnly);
    u.check(over.isError&&over.structured["kind"]==QJsonValue("over_budget")&&png.readAll()==original&&workspace.remembered==remembered,"disk-budget refusal preserves existing PNG and saved views");
}
