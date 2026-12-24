#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QVector>
#include <functional>
#include <optional>
#include <memory>
namespace Fluid { struct GeneratedStudy; struct FluidDesign; }
namespace Mcp {
struct ToolResult { QJsonObject structured; QString summary; QJsonArray extraContent; bool isError=false; };
// Attached consent is separate from the MCP readOnly hint. Some tools
// navigate or prepare a local proposal, and elements_query also exports.
enum class Effect { Inspect, Navigate, Propose, Cancel, Document, Engine, Write };
Effect effect(const QString &name,const QJsonObject &args);
inline bool protectedCall(const QString &name,const QJsonObject &args)
{ return effect(name,args)>=Effect::Document; }

struct Admission {
    bool reserved=false;
    std::function<bool()> current;
};
struct ToolContext {
    std::shared_ptr<Admission> admission=std::make_shared<Admission>();
    bool jobUsage=false; // internal only: command time is already included by a server job
    bool undo=false; // internal only: puts back a checkpoint, so it runs and is charged even with no time left
    QJsonValue requestId,progressToken;
    std::function<void(double,double,const QString &)> progress=[](double,double,const QString &) {};
    std::function<bool()> cancelled=[] { return false; };
    using QuestionReply=std::function<void(QJsonObject)>;
    std::function<void(const QString &,const QJsonObject &,const QString &,QuestionReply)> ask;
    QString preparedDesign;
    std::shared_ptr<const Fluid::GeneratedStudy> preparedStudy;
    QString preparedOriginal;
    std::shared_ptr<const Fluid::FluidDesign> preparedDocument;
    QStringList preparedChanges;
    // Lean profile: adds the named tools to this connection's tools/list and
    // returns the names newly added. Empty when every enabled tool is listed.
    std::function<QStringList(const QStringList &)> loadTools;
};
using ToolReply=std::function<void(const ToolResult &)>;
using ToolHandler=std::function<void(const QJsonObject &,ToolContext,ToolReply)>;
struct ToolSpec {
    QString name,title,description,toolset;
    QJsonObject inputSchema,outputSchema;
    bool readOnly=false,destructive=false,idempotent=false,openWorld=false;
    ToolHandler handler;
};
class ToolRegistry {
public:
    void add(ToolSpec spec);
    void setEnabledToolsets(const QSet<QString> &sets);
    const ToolSpec *find(const QString &name) const;
    QJsonArray listJson() const;
    // Enabled tools for which include returns true.
    QJsonArray listJson(const std::function<bool(const ToolSpec &)> &include) const;
    static QJsonObject specJson(const ToolSpec &);
    QVector<const ToolSpec *> enabledTools() const;
    QJsonObject callResultJson(const ToolResult &) const;
private:
    QVector<ToolSpec> specs;
    QSet<QString> enabled={"core","design","jobs","research","physics"};
};
// A tools/call result's structured object: structuredContent on success, the
// JSON text item that error results carry in its place.
QJsonObject callResultData(const QJsonObject &result);
struct ResourceSpec {
    QString uri,name,title,description,mimeType;
    std::function<std::optional<QByteArray>(const QString &)> read;
    bool isTemplate=false;
    std::function<QString(const QString &)> mimeTypeForUri={};
};
class ResourceRegistry {
public:
    void add(ResourceSpec);
    QJsonArray listJson() const;
    QJsonArray templatesJson() const;
    std::optional<QJsonObject> read(const QString &uri,QString *error) const;
private: QVector<ResourceSpec> specs;
};
struct PromptSpec {
    QString name,title,description;
    QJsonArray arguments;
    std::function<QJsonArray(const QJsonObject &)> messages;
};
class PromptRegistry {
public:
    void add(PromptSpec);
    QJsonArray listJson() const;
    std::optional<QJsonObject> get(const QString &name,const QJsonObject &args,QString *error) const;
private: QVector<PromptSpec> specs;
};
}
