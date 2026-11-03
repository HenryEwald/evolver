#include "unit.h"
#include "mcp/tools_design.h"
#include "mcp/sessions.h"
#include "mcp/schema.h"
#include "mcp/designops.h"
#include "mcp/interactive.h"
#include "fluid/datafiledoc.h"
#include "fluid/templates.h"
#include <QJsonDocument>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
namespace {
class DesignWorkspace:public Mcp::Workspace {
public:
    std::optional<Fluid::FluidDesign> document; int edits=0; bool occupied=false,refuse=false;
    QString id() const override { return "fake"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return occupied; }
    void submit(const QString &,const QString &,std::function<void(Mcp::CommandOutcome)>) override {}
    void queryState(std::function<void(QJsonObject,QString)>) override {}
    void queryElements(const QJsonObject &,std::function<void(QJsonObject,QString)>) override {}
    void cancel() override {}
    QJsonObject capabilities() const override { return {}; }
    bool loadModel(const QString &,QString *) override { return false; }
    std::optional<Fluid::FluidDesign> design() const override { return document; }
    bool replaceDesign(const Fluid::FluidDesign &d,const QString &,QString *why) override {
        if(refuse) { *why="refused"; return false; } document=d; ++edits; return true;
    }
    QString transcriptPath() const override { return {}; }
};
}
UNIT_SUITE(mcpDesignTools)
{
    using namespace Mcp; QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true);
    EnginePool pool(policy,[] { return new HeadlessWorkspace; }); SessionManager sessions(pool,policy,tmp.path());
    DesignWorkspace w; sessions.addWorkspace(&w,"fake"); ToolRegistry tools; registerDesignTools(tools,sessions);
    auto call=[&](const QString &name,QJsonObject args) {
        args["session"]="fake"; ToolResult result; bool replied=false; QString why;
        u.check(validateArgs(tools.find(name)->inputSchema,args,&why),"valid tool arguments");
        tools.find(name)->handler(args,{},[&](const ToolResult &r) { result=r; replied=true; });
        u.check(replied,"one synchronous reply");
        if(!result.isError) u.check(validateArgs(tools.find(name)->outputSchema,result.structured,&why),"output matches declared schema");
        return result;
    };
    u.check(call("design_get",{}).isError,"no document refused");
    auto r=call("design_new",{{"template","01-sessile-drop"},{"name","MCP drop"}});
    u.check(!r.isError && w.document && w.document->name=="MCP drop" && !w.document->features.isEmpty(),"template creates named document");
    if(!w.document) return;
    const auto id=w.document->id;
    call("design_new",{{"template","01-sessile-drop"}});
    u.check(w.document->id!=id,"template instances have fresh identities");
    r=call("design_edit",{{"ops",QJsonArray{QJsonObject{{"op","set_parameter"},{"name","drop_volume"},{"value","3/2"}}}},{"what","Change drop volume"}});
    u.check(!r.isError,"edit template parameter");
    r=call("design_get",{}); const auto outline=r.structured;
    u.check(!r.isError && outline.contains("parameters") && outline.contains("diagnostics") && outline["sketches"].isArray(),"outline includes additive compact sketch summaries");
    r=call("design_edit",{{"ops",QJsonArray{QJsonObject{{"op","add_sketch"},{"name","Summary witness"},{"plane","xz"},
        {"loops",QJsonArray{QJsonArray{QJsonArray{0,0},QJsonArray{1,0},QJsonArray{1,1},QJsonArray{0,1}}}}}}},{"what","Add sketch summary witness"}});
    u.check(!r.isError,"create unused sketch through shared edit tool");
    r=call("design_get",{});const auto sketches=r.structured["sketches"].toArray();bool compact=false;
    for(const auto &v:sketches){const auto s=v.toObject();if(s["name"]=="Summary witness")compact=s["points"].toInt()==4&&s["entities"].toInt()==4&&!s.contains("loops")&&!s["points"].isArray();}
    u.check(compact,"sketch summary gives counts and identity without coordinate arrays");
    {   // CC-16: channel walls and starting shapes appear in the outline.
        Fluid::Sketch circle; circle.id=Authoring::newAuthorId(); circle.name="Channel"; circle.points={{0,0,0}};
        Fluid::SketchEntity e; e.id=0; e.kind=Fluid::EntityKind::Circle; e.centre=0; e.radius=1; circle.entities={e};
        auto channel=Fluid::FluidDesign::empty(); channel.sketches={circle}; const auto saved=w.document; w.document=channel;
        r=call("design_edit",{{"ops",QJsonArray{QJsonObject{{"op","tube_wall"},{"sketch","Channel"},{"name","Tube"}},QJsonObject{{"op","place_fluid"},{"shape","plug"},{"host","Tube"},{"volume","4"}},
            QJsonObject{{"op","report_scales"},{"length","1"},{"label","r"}}}},{"what","Channel"}});
        u.check(!r.isError,"channel ops through design_edit: "+r.summary);
        r=call("design_get",{}); const auto tubes=r.structured["tube_walls"].toArray(),shapes=r.structured["fluid_shapes"].toArray();
        u.check(tubes.size()==1 && tubes[0].toObject()["profile"]=="circle" && tubes[0].toObject()["extent"]=="infinite" && tubes[0].toObject()["patches"].isArray(),"outline lists the tube wall with profile, extent and patches");
        u.check(shapes.size()==1 && shapes[0].toObject()["shape"]=="plug" && shapes[0].toObject()["volume"]=="4" && shapes[0].toObject()["suppressed"]==false,"outline lists the fluid shape");
        u.check(r.structured["report_scales"].toObject()["length"]=="1","outline carries report scales");
        w.document=saved;
    }
    bool expression=false; for(const auto &v:outline["parameters"].toArray()) if(v.toObject()["expression"]=="3/2") expression=true;
    u.check(expression,"get retains unevaluated expressions");
    const auto before=w.document->serialize(); const int edits=w.edits;
    r=call("design_edit",{{"ops",QJsonArray{QJsonObject{{"op","set_parameter"},{"name","drop_volume"},{"value","2"}},QJsonObject{{"op","unknown"}}}},{"what","Invalid edit"}});
    u.check(r.isError && w.edits==edits && w.document->serialize()==before,"failed operation list never replaces document");
    w.document->userText="// preserved user text\n";
    const auto saved=*w.document; const QString path=QDir(tmp.path()).filePath("drop.fe");
    r=call("design_save",{{"path",path}}); u.check(!r.isError && QFileInfo::exists(path),"save generated embedded design");
    QFile f(path); f.open(QIODevice::ReadOnly); const auto bytes=f.readAll(); f.close();
    u.check(bytes.contains("preserved user text") && bytes.contains("evolver-design 1") && bytes.contains("vertices"),"save user text, design and generated mesh");
    QString why;
    const auto read=readDesignDocument("drop.FE",bytes,&why);
    u.check(read && read->sameDocument(saved) && read->userText==saved.userText,"shared reader preserves saved user text with case-insensitive extension");
    const auto corrupt=readDesignDocument("broken.fe","/* evolver-design 1\n{broken}\n*/\n",&why);
    u.check(!corrupt && why.startsWith("Invalid embedded design"),"shared reader refuses corrupt embedded design");
    const auto json=readDesignDocument("drop.json",QJsonDocument(saved.toJson()).toJson(),&why);
    u.check(json && json->userText.isEmpty(),"JSON design has no user text");
    for(const auto &t:Fluid::templateLibrary()) {
        QFile resource(t.resource); const bool opened=resource.open(QIODevice::ReadOnly);
        u.check(opened && Fluid::readDesignFile(resource.readAll()).userText.trimmed().isEmpty(),"template has no user text: "+t.resource);
    }
    r=call("design_save",{{"path",path}});
    u.check(r.isError && r.structured["needs_confirmation"].toBool(),"save refuses implicit overwrite");
    f.open(QIODevice::ReadOnly); u.check(f.readAll()==bytes,"refusal preserves file bytes"); f.close();
    call("design_new",{}); r=call("design_open",{{"path",path}});
    u.check(!r.isError && w.document->sameDocument(saved) && w.document->userText==saved.userText,"open round trip preserves complete document");
    r=call("design_save",{{"path",path},{"overwrite",true}}); u.check(!r.isError,"explicit overwrite accepted");
    policy.budget.diskGb=0;
    r=call("design_save",{{"path",path},{"overwrite",true}});
    u.check(r.isError && r.structured["kind"]=="over_budget","disk budget applies even to explicit overwrite");
    policy.budget.diskGb=2;
    QFile broken(QDir(tmp.path()).filePath("broken.fe")); broken.open(QIODevice::WriteOnly); broken.write("vertices\n"); broken.close();
    const auto retained=w.document->serialize();
    r=call("design_open",{{"path",broken.fileName()}});
    u.check(r.isError && w.document->serialize()==retained,"file without embedded design preserves document");
    const QString outside=QDir(tmp.path()).filePath("../outside.fe");
    u.check(call("design_open",{{"path",outside}}).isError && call("design_save",{{"path",outside}}).isError,"read and write roots enforced");
    w.occupied=true; u.check(call("design_new",{}).isError,"busy workspace preserved"); w.occupied=false;
    w.refuse=true; u.check(call("design_new",{}).isError,"workspace replacement refusal propagated"); w.refuse=false;
    u.check(call("design_new",{{"template","../../outside"}}).isError,"template name cannot escape library");
    sessions.setProperty("mcpInteractiveHost",true);
    auto pump=[&](auto ready) { QElapsedTimer timer; timer.start(); while(!ready() && timer.elapsed()<10000) QCoreApplication::processEvents(QEventLoop::AllEvents,5); return ready(); };
    bool answered=false,ticked=false; ToolResult async;
    QTimer::singleShot(0,&sessions,[&] { ticked=true; });
    tools.find("design_get")->handler({{"session","fake"}},{},[&](const ToolResult &r) { async=r; answered=true; });
    u.check(!answered,"interactive generation returns to the GUI event loop");
    u.check(pump([&] { return answered; }) && ticked && !async.isError,"interactive generation completes while GUI events run");
    answered=false;
    tools.find("design_get")->handler({{"session","fake"}},{},[&](const ToolResult &r) { async=r; answered=true; });
    w.document->name+=" changed during generation";
    u.check(pump([&] { return answered; }) && async.isError && async.summary.contains("changed"),"generation refuses stale documents");
    answered=false; bool cancelled=false; ToolContext context; context.cancelled=[&] { return cancelled; };
    tools.find("design_get")->handler({{"session","fake"}},context,[&](const ToolResult &r) { async=r; answered=true; }); cancelled=true;
    u.check(pump([&] { return answered; }) && async.isError && async.summary=="Cancelled","cancelled interactive generation never applies a result");
    const QJsonArray ops{QJsonObject{{"op","set_parameter"},{"name","new_identity"},{"value","2"}}};
    auto edited=*w.document; const auto op=applyDesignOps(edited,ops); ToolContext prepared;
    const QJsonObject editArgs{{"session","fake"},{"ops",ops},{"what","Prepared edit"}};
    prepared.preparedOriginal=editPreparationKey(*w.document,editArgs); prepared.preparedDesign=edited.sha256Hex();
    prepared.preparedDocument=std::make_shared<Fluid::FluidDesign>(edited); prepared.preparedChanges=op.changed;
    prepared.preparedStudy=std::make_shared<Fluid::GeneratedStudy>(Fluid::generate(edited)); answered=false;
    tools.find("design_edit")->handler(editArgs,prepared,[&](const ToolResult &r) { async=r; answered=true; });
    u.check(answered && !async.isError && w.document->sameDocument(edited),"prepared edit preserves new author IDs without applying operations twice");
}
