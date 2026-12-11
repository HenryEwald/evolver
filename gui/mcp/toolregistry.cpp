#include "toolregistry.h"
#include <QRegularExpression>
namespace Mcp {
void ToolRegistry::add(ToolSpec spec)
{
    for(const auto &s:specs) if(s.name==spec.name) { Q_ASSERT_X(false,"ToolRegistry","duplicate tool"); return; }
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
    for(const auto &item:r.extraContent) content.append(item);
    return {{"content",content},{"structuredContent",r.structured},{"isError",r.isError}};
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
