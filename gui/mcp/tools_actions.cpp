#include "tools_actions.h"
#include "tools_core.h"
#include "sessions.h"
#include "schema.h"
#include <QFileInfo>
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
    s.outputSchema=objectSchema({{"ok",prop("boolean",{})},{"outcome",prop("string",{})},{"stdout_tail",prop("string",{})},{"stderr_tail",prop("string",{})},
        {"transcript",QJsonObject{{"type",QJsonArray{"string","null"}}}},{"revision",prop("string",{})},{"error",prop("string",{})}}, {"ok","outcome","stdout_tail","stderr_tail","transcript","revision"});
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
            if(p.kind==ParamSpec::SelectedElement) { reply(failure("A confirmed selection capture with generation and revision is required; ordinal-only action parameters cannot establish that capture")); return; }
            if(!p.prompt.isEmpty()) { reply(failure("This action requires an interactive prompt workflow")); return; }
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
        const QString command=Actions::preview(*action,values,&why);
        if(command.isEmpty() || !why.isEmpty()) { reply(failure(why.isEmpty()?"Action has no console command":why)); return; }
        QPointer<SessionManager> owner(&sessions); QPointer<Workspace> workspace(w);
        w->queryState([owner,workspace,id,action,command,ctx,reply](QJsonObject state,QString error) {
            if(!owner || !workspace || !error.isEmpty()) { reply(failure(error.isEmpty()?"Session closed":error)); return; }
            const auto available=Actions::availability(*action,state,true);
            if(!available.usable()) { reply(failure(available.explanation)); return; }
            if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
            runWorkspaceCommand(*owner,id,command,ctx,reply);
        });
    }; tools.add(s);
}
}
