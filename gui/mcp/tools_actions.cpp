#include "tools_actions.h"
#include "tools_core.h"
#include "sessions.h"
#include "schema.h"
#include <QFileInfo>
#include <QDirIterator>
#include <QSaveFile>
#include <QDateTime>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <QUrl>
namespace Mcp {
QJsonObject parameterSchema(const ParamSpec &p)
{
    QJsonObject schema=prop("string",p.help);
    if(p.kind==ParamSpec::Count) { schema=prop("integer",p.help); schema["minimum"]=p.minimum; schema["maximum"]=p.maximum; }
    else if(p.kind==ParamSpec::Number) schema["type"]=QJsonArray{"number","string"};
    else if(p.kind==ParamSpec::Enum) schema["enum"]=QJsonArray::fromStringList(p.choices);
    if(p.kind==ParamSpec::SelectedElement) schema["description"]="Requires a confirmed GUI selection capture";
    return schema;
}
QJsonObject actionSchema(const ActionSpec &action)
{
    QJsonObject properties; QStringList required;
    for(const auto &p:action.parameters) {
        properties[p.id]=parameterSchema(p);
        if(!p.optional && p.defaultValue.isEmpty() && p.dependsOn.isEmpty()) required.append(p.id);
    }
    return objectSchema(properties,required);
}
static ToolResult failure(const QString &why) { return {{{"error",why}},why,{},true}; }
static QString statusName(Actions::Availability a)
{
    switch(a) {
        case Actions::Availability::Available: return "available";
        case Actions::Availability::NeedsModel: return "needs_model";
        case Actions::Availability::Disabled: return "disabled";
        case Actions::Availability::Unknown: return "unknown";
    }
    return "unknown";
}
static ToolResult actionRows(const QJsonObject &args,const QJsonObject &values,bool haveState)
{
    QJsonArray rows;
    for(const auto *action:Actions::search(args.value("filter").toString())) {
        const auto status=Actions::availability(*action,values,haveState);
        if(args.value("available_only").toBool() && !status.usable()) continue;
        QStringList parameters; bool capture=false,interactive=false;
        for(const auto &p:action->parameters) {
            const auto schema=parameterSchema(p); const auto type=schema.value("type");
            QString name=type.isArray()?"number|string":type.toString();
            if(p.kind==ParamSpec::Enum) name+="("+p.choices.join('|')+")";
            parameters.append(p.id+":"+name);
            capture=capture || p.kind==ParamSpec::SelectedElement; interactive=interactive || !p.prompt.isEmpty();
        }
        rows.append(QJsonObject{{"id",action->id},{"title",action->title},{"category",action->menu},
            {"ribbon",action->ribbonTab.isEmpty()?QString():action->ribbonTab+"/"+action->ribbonGroup},
            {"availability",QJsonObject{{"state",statusName(status.state)},{"reason",status.explanation}}},{"parameters",parameters.join(", ")},
            {"requires_capture",capture},{"interactive_prompt",interactive}});
    }
    return {{{"actions",rows}},QString::number(rows.size())+" registry actions",{},false};
}
void registerActionTools(ToolRegistry &tools,SessionManager &sessions)
{
    ToolSpec s; s.toolset="advanced"; s.name="actions_list"; s.title="List actions";
    s.description="List registry actions with parameter summaries and published availability."; s.readOnly=true; s.idempotent=true;
    s.inputSchema=objectSchema({{"session",prop("string","Session for current availability")},{"filter",prop("string","Registry search")},{"available_only",prop("boolean","Only available actions; requires session")}},{});
    s.outputSchema=objectSchema({{"actions",prop("array",{})}}, {"actions"});
    s.handler=[&sessions](const QJsonObject &a,ToolContext,ToolReply reply) {
        if(!a.contains("session")) {
            if(a.value("available_only").toBool()) reply(failure("session is required for available_only"));
            else reply(actionRows(a,{},false));
            return;
        }
        auto *w=sessions.find(a.value("session").toString()); if(!w) { reply(failure("Unknown session")); return; }
        w->queryState([a,reply](QJsonObject values,QString error) { reply(error.isEmpty()?actionRows(a,values,true):failure(error)); });
    }; tools.add(s);
    s.name="action_run"; s.title="Run action"; s.description="Validate registry parameters and submit the shared form command."; s.readOnly=false; s.destructive=true; s.idempotent=false;
    s.inputSchema=objectSchema({{"session",prop("string","Session id")},{"id",prop("string","Action registry id")},{"params",prop("object","Typed action parameters")}}, {"session","id","params"});
    s.outputSchema=objectSchema({{"ok",prop("boolean",{})},{"outcome",prop("string",{})},{"stdout_tail",prop("string",{})},{"stderr_tail",prop("string",{})},{"capture",commandCaptureSchema()},
        {"transcript",QJsonObject{{"type",QJsonArray{"string","null"}}}},{"revision",prop("string",{})},{"error",prop("string",{})},{"usage_recorded",prop("boolean",{})}}, {"ok","outcome","stdout_tail","stderr_tail","transcript","revision"});
    s.handler=[&sessions](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        const QString id=a.value("session").toString(); auto *w=sessions.find(id);
        const auto *action=Actions::find(a.value("id").toString());
        if(!w || !action) { reply(failure(!w?"Unknown session":"Unknown action")); return; }
        const auto args=a.value("params").toObject(); const auto schema=actionSchema(*action); QString why;
        if(!validateArgs(schema,args,&why)) { auto r=failure(why); r.structured["input_schema"]=schema; reply(r); return; }
        auto values=Actions::defaults(*action);
        for(auto it=args.begin();it!=args.end();++it) values[it.key()]=it.value().isString()?it.value().toString():QString::number(it.value().toDouble(),'g',17);
        for(const auto &p:action->parameters) {
            if(!Actions::applies(p,values)) continue;
            if(p.kind==ParamSpec::FilePath && !values.value(p.id).isEmpty()) {
                const QString path=sessions.policy.resolve(values.value(p.id),sessions.project);
                if(p.mustExist || p.directory) { if(!sessions.policy.canRead(path,&why)) { reply(failure(why)); return; } }
                else {
                    if(!sessions.policy.canWrite(path,&why)) { reply(failure(why)); return; }
                    if(QFileInfo::exists(path)) { reply({{{"needs_confirmation",true},{"kind","overwrite"}},"Existing output requires confirmation",{},true}); return; }
                }
                values[p.id]=path;
            }
        }
        QPointer<SessionManager> owner(&sessions); QPointer<Workspace> workspace(w);
        w->queryState([owner,workspace,id,action,values,ctx,reply](QJsonObject state,QString error) {
            if(!owner || !workspace || !error.isEmpty()) { reply(failure(error.isEmpty()?"Session closed":error)); return; }
            const auto prepared=Actions::prepare(*action,values,state,true);
            if(!prepared.selectionFields.isEmpty()) { reply(failure("A confirmed selection capture with generation and revision is required; ordinal-only action parameters cannot establish that capture")); return; }
            if(!prepared.promptFields.isEmpty()) { reply(failure("This action requires an interactive prompt workflow")); return; }
            const auto &command=prepared.command;
            if(command.isEmpty() || !prepared.error.isEmpty()) {
                reply(failure(prepared.error.isEmpty()?"Action has no console command":prepared.error)); return;
            }
            const auto &available=prepared.capability;
            if(!available.usable()) { reply(failure(available.explanation)); return; }
            if(ctx.cancelled() || (ctx.admission->current && !ctx.admission->current())) { reply(failure("Cancelled")); return; }
            runWorkspaceCommand(*owner,id,command,ctx,reply,20,"action_run");
        });
    }; tools.add(s);
    s=ToolSpec{};s.toolset="research";s.name="viewport_capture";s.title="Capture viewport";s.destructive=true;
    s.description="Save the current attached viewport and named camera view as display-only PNG evidence. Images are bounded to 1024 pixels; headless sessions require an attached GUI.";
    s.inputSchema=objectSchema({{"session",prop("string","Consented attached session")},{"path",prop("string","PNG output path")},
        {"saved_view",prop("string","Name for the current settled camera")},{"overwrite",prop("boolean","User approved replacement of files and saved view")},
        {"return_image",prop("boolean","Return the PNG image block, default false")}}, {"session","path","saved_view"});
    s.outputSchema=objectSchema({{"path",prop("string",{})},{"sidecar",prop("string",{})},{"display_only",prop("boolean",{})},{"view",prop("object",{})}}, {"path","sidecar","display_only","view"});
    s.handler=[&sessions](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        auto *w=sessions.find(a.value("session").toString());if(!w){reply(failure("Unknown session"));return;}
        if(w->busy()){reply(failure("busy"));return;}
        if(ctx.cancelled()){reply(failure("Cancelled"));return;}
        const QString name=a.value("saved_view").toString().trimmed();
        if(name.isEmpty()||name.size()>200){reply(failure("saved_view must contain 1..200 characters"));return;}
        const QString path=sessions.policy.resolve(a.value("path").toString(),sessions.project),sidecar=path+".json";QString why;
        if(!path.endsWith(".png",Qt::CaseInsensitive)){reply(failure("Expected a .png path"));return;}
        if(!sessions.policy.canWrite(path,&why)||!sessions.policy.canWrite(sidecar,&why)){reply(failure(why));return;}
        const bool overwrite=a.value("overwrite").toBool();
        if(!overwrite&&(QFileInfo::exists(path)||QFileInfo::exists(sidecar))){reply({{{"needs_confirmation",true},{"kind","overwrite"}},"Capture output requires overwrite approval",{},true});return;}
        // Capture is synchronous at an idle GUI boundary; no engine command or
        // event pumping occurs between policy checks, framebuffer and file writes.
        auto capture=w->captureView(name,overwrite);
        if(!capture.error.isEmpty()||capture.png.isEmpty()){reply(failure(capture.error.isEmpty()?"Empty viewport image":capture.error));return;}
        capture.metadata["captured_at"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        capture.metadata["engine_build"]=w->engineBuild();
        capture.metadata["png_sha256"]=QString::fromLatin1(QCryptographicHash::hash(capture.png,QCryptographicHash::Sha256).toHex());
        const auto metadata=QJsonDocument(capture.metadata).toJson();qint64 used=0;
        QDirIterator files(sessions.project,QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);
        while(files.hasNext()){files.next();used+=files.fileInfo().size();}
        if(double(used)+capture.png.size()+metadata.size()-(overwrite?QFileInfo(path).size()+QFileInfo(sidecar).size():0)>sessions.policy.budget.diskGb*1024*1024*1024){
            reply({{{"needs_confirmation",true},{"kind","over_budget"}},"Capture exceeds project disk budget",{},true});return;
        }
        auto write=[overwrite](const QString &file,const QByteArray &data) {
            if(overwrite){QSaveFile f(file);return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size()&&f.commit();}
            QFile f(file);if(!f.open(QIODevice::WriteOnly|QIODevice::NewOnly))return false;
            if(f.write(data)!=data.size()||!f.flush()){f.close();f.remove();return false;}return true;
        };
        if(ctx.cancelled() || (ctx.admission->current && !ctx.admission->current())) {
            reply(failure("Capture cancelled or workspace changed")); return;
        }
        if(!write(path,capture.png)){reply(failure("Cannot write capture PNG"));return;}
        if(!write(sidecar,metadata)){if(!overwrite)QFile::remove(path);reply(failure("Cannot write capture sidecar; capture is incomplete"));return;}
        w->rememberCapturedView(capture.metadata);
        auto resource=[](const QString &p,const QString &mime){return QJsonObject{{"type","resource_link"},{"uri",QUrl::fromLocalFile(p).toString()},{"name",QFileInfo(p).fileName()},{"mimeType",mime}};};
        QJsonArray extra{resource(path,"image/png"),resource(sidecar,"application/json")};
        if(a.value("return_image").toBool())extra.append(QJsonObject{{"type","image"},{"mimeType","image/png"},{"data",QString::fromLatin1(capture.png.toBase64())}});
        reply({{{"path",path},{"sidecar",sidecar},{"display_only",true},{"view",capture.metadata}},"Viewport capture saved (display only)",extra,false});
    };tools.add(s);
}
}
