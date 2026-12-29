#include "toolregistry.h"
#include <QJsonDocument>
#include <QRegularExpression>
namespace Mcp {
Effect effect(const QString &name,const QJsonObject &args)
{
    if(name=="elements_query") return args.contains("to_file")?Effect::Write:Effect::Inspect;
    if(name=="engine_cancel" || name=="job_cancel") return Effect::Cancel;
    if(name=="editor_propose" || name=="ui_plan_propose" || name=="lesson_offer") return Effect::Propose;
    static const QSet<QString> navigation{"editor_reveal","editor_mark","ui_highlight","ui_callout","ui_clear"};
    static const QSet<QString> inspect{
        "session_list","state_get","history_get","issue_list","ui_snapshot","ui_inventory","ui_capture",
        "ui_describe","manual_lookup","chat_wait","chat_reply","tutorial_state","tutorial_note","editor_get",
        "editor_outline","actions_list","design_get","reference_faces","job_status","job_wait","job_result",
        "acceleration_compute","scales_compute","topology_get","checks_get","moments_get","target_list",
        "target_get","ledger_query","case_queue_check","ui_ask","tool_describe","tool_run",
        // U2 step 3: an analytic reference; no engine, no file (readOnly hint).
        "oracle_solve",
        // D-297 Task 51: reads the tutorials, the control help and the manual.
        "learn_search",
        // D-297 Task 52: checks the lesson it is given; stores and shows nothing.
        "lesson_draft",
        // Fix-ledger records go to the ledger the user configured, not to the model or project.
        "issue_record","session_summary"};
    static const QSet<QString> engine{
        "session_open","session_close","engine_command","action_run","design_apply","design_solve",
        "results_get","sweep_run","cold_branch_start","case_queue_run","replay_cli","critical_fill_find","limit_search_find","limit_family_find","stability_check","mesh_target_check","mesh_cleanup","mesh_loop","mesh_distribution","point_classify","saddle_escape_start",
        "existence_find","regime_map_run"};
    static const QSet<QString> writes{
        "viewport_capture","design_save","design_generate","export_data",
        "project_create","target_evaluate","assumption_add","discrepancy_add","discrepancy_update",
        "figure_register","report_build","case_queue_create"};
    if(navigation.contains(name)) return Effect::Navigate;
    if(inspect.contains(name)) return Effect::Inspect;
    if(engine.contains(name)) return Effect::Engine;
    if(writes.contains(name)) return Effect::Write;
    return Effect::Document; // ui_act, Design changes, project_open and unknown operations
}

void ToolRegistry::add(ToolSpec spec)
{
    for(const auto &s:specs) if(s.name==spec.name) { Q_ASSERT_X(false,"ToolRegistry","duplicate tool"); return; }
    if(protectedCall(spec.name,{{"to_file",true}})) {
        auto properties=spec.inputSchema.value("properties").toObject();
        if(!properties.contains("plan_id"))
            properties["plan_id"]=QJsonObject{{"type","string"},{"description","Approved attached step"}};
        spec.inputSchema["properties"]=properties;
    }
    specs.append(std::move(spec));
}
void ToolRegistry::setEnabledToolsets(const QSet<QString> &sets)
{ enabled=sets.isEmpty()?QSet<QString>{"core","design","jobs","research","physics"}:sets; }
const ToolSpec *ToolRegistry::find(const QString &name) const
{ for(const auto &s:specs) if(s.name==name && enabled.contains(s.toolset)) return &s; return nullptr; }
QJsonObject ToolRegistry::specJson(const ToolSpec &s)
{
    QJsonObject o{{"name",s.name},{"title",s.title},{"description",s.description},{"inputSchema",s.inputSchema},
        {"annotations",QJsonObject{{"readOnlyHint",s.readOnly},{"destructiveHint",s.destructive},
        {"idempotentHint",s.idempotent},{"openWorldHint",s.openWorld}}}};
    if(!s.outputSchema.isEmpty()) o["outputSchema"]=s.outputSchema;
    return o;
}
QJsonArray ToolRegistry::listJson() const { return listJson([](const ToolSpec &) { return true; }); }
QJsonArray ToolRegistry::listJson(const std::function<bool(const ToolSpec &)> &include) const
{
    QJsonArray result;
    for(const auto &s:specs) if(enabled.contains(s.toolset) && include(s)) result.append(specJson(s));
    return result;
}
QVector<const ToolSpec *> ToolRegistry::enabledTools() const
{ QVector<const ToolSpec *> result; for(const auto &s:specs) if(enabled.contains(s.toolset)) result.append(&s); return result; }
QJsonObject ToolRegistry::callResultJson(const ToolResult &r) const
{
    QJsonArray content{QJsonObject{{"type","text"},{"text",r.summary.split('\n').mid(0,3).join('\n')}}};
    // Error details travel as a second text item, not structuredContent:
    // clients validate structuredContent against the success outputSchema
    // and would replace the real error with a schema mismatch.
    if(r.isError && !r.structured.isEmpty())
        content.append(QJsonObject{{"type","text"},{"text",QString::fromUtf8(QJsonDocument(r.structured).toJson(QJsonDocument::Compact))}});
    for(const auto &item:r.extraContent) content.append(item);
    if(r.isError) return {{"content",content},{"isError",true}};
    return {{"content",content},{"structuredContent",r.structured},{"isError",false}};
}
QJsonObject callResultData(const QJsonObject &result)
{
    if(result.contains("structuredContent")) return result.value("structuredContent").toObject();
    if(!result.value("isError").toBool()) return {};
    const auto content=result.value("content").toArray();
    for(qsizetype i=1;i<content.size();++i) {
        const auto item=content.at(i).toObject();
        if(item.value("type")!="text") continue;
        const auto doc=QJsonDocument::fromJson(item.value("text").toString().toUtf8());
        if(doc.isObject()) return doc.object();
    }
    return {};
}
void ResourceRegistry::add(ResourceSpec spec) { specs.append(std::move(spec)); }
static QJsonObject resourceJson(const ResourceSpec &s)
{ return {{s.isTemplate?"uriTemplate":"uri",s.uri},{"name",s.name},{"title",s.title},{"description",s.description},{"mimeType",s.mimeType}}; }
QJsonArray ResourceRegistry::listJson() const
{ QJsonArray a; for(const auto &s:specs) if(!s.isTemplate) a.append(resourceJson(s)); return a; }
QJsonArray ResourceRegistry::templatesJson() const
{ QJsonArray a; for(const auto &s:specs) if(s.isTemplate) a.append(resourceJson(s)); return a; }
static bool matches(const QString &pattern,const QString &uri)
{
    QString regex="^"; qsizetype from=0;
    const QRegularExpression placeholder("\\{[^{}]+\\}");
    auto it=placeholder.globalMatch(pattern);
    while(it.hasNext()) {
        const auto m=it.next(); regex+=QRegularExpression::escape(pattern.mid(from,m.capturedStart()-from))+"[^/]+";
        from=m.capturedEnd();
    }
    regex+=QRegularExpression::escape(pattern.mid(from))+"$";
    return QRegularExpression(regex).match(uri).hasMatch();
}
std::optional<QJsonObject> ResourceRegistry::read(const QString &uri,QString *error) const
{
    error->clear();
    for(const auto &s:specs) if(s.isTemplate?matches(s.uri,uri):s.uri==uri) {
        const auto data=s.read(uri);
        if(!data) { *error="Resource unavailable"; return {}; }
        const auto mime=s.mimeTypeForUri?s.mimeTypeForUri(uri):s.mimeType;
        QJsonObject item{{"uri",uri},{"mimeType",mime}};
        if(mime.startsWith("text/") || mime=="application/json" || mime=="application/xml") item["text"]=QString::fromUtf8(*data);
        else item["blob"]=QString::fromLatin1(data->toBase64());
        return QJsonObject{{"contents",QJsonArray{item}}};
    }
    *error="Unknown resource"; return {};
}
void PromptRegistry::add(PromptSpec spec) { specs.append(std::move(spec)); }
QJsonArray PromptRegistry::listJson() const
{
    QJsonArray a;
    for(const auto &s:specs) a.append(QJsonObject{{"name",s.name},{"title",s.title},{"description",s.description},{"arguments",s.arguments}});
    return a;
}
std::optional<QJsonObject> PromptRegistry::get(const QString &name,const QJsonObject &args,QString *error) const
{
    error->clear();
    for(const auto &s:specs) if(s.name==name) {
        QSet<QString> names;
        for(const auto &v:s.arguments) {
            const auto a=v.toObject(); const auto key=a.value("name").toString(); names.insert(key);
            if((a.value("required").toBool() && !args.contains(key)) || (args.contains(key) && !args.value(key).isString())) {
                *error="Missing or invalid prompt argument: "+key; return {};
            }
        }
        for(auto i=args.begin();i!=args.end();++i) if(!names.contains(i.key())) { *error="Unknown prompt argument: "+i.key(); return {}; }
        return QJsonObject{{"description",s.description},{"messages",s.messages(args)}};
    }
    *error="Unknown prompt"; return {};
}
}
