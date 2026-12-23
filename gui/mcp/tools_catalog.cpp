#include "tools_catalog.h"
#include "schema.h"
#include <QFile>
#include <QHash>
#include <QMap>
#include <QRegularExpression>

// Lean tool context: core tools are listed at connect time, every other tool
// is named in the instructions and described on demand.
namespace Mcp {
namespace {
ToolResult failure(const QString &why) { return {{{"error", why}}, why, {}, true}; }

const QMap<QString, QString> &toolsetPurpose()
{
    static const QMap<QString, QString> purpose{
        {"core", "sessions, engine commands, state, issues"},
        {"assist", "attached GUI: control inventory, input, captures, overlay, chat, editor, tutorials"},
        {"advanced", "action registry and viewport capture"},
        {"design", "fluid design documents, results and checks"},
        {"jobs", "solves, sweeps, searches, exports and replay"},
        {"physics", "analytic references"},
        {"research", "research projects, targets and evidence"}};
    return purpose;
}

const QHash<QString, QString> &uiLocations()
{
    static const QHash<QString, QString> map = [] {
        QHash<QString, QString> m;
        QFile csv(":/mcp-catalog/tools.csv");
        if (!csv.open(QIODevice::ReadOnly | QIODevice::Text)) return m;
        const auto lines = QString::fromUtf8(csv.readAll()).split('\n', Qt::SkipEmptyParts);
        for (int i = 1; i < lines.size(); ++i) {
            const auto cells = lines[i].trimmed().split(',');
            if (cells.size() >= 3) m.insert(cells[0], cells[2]);
        }
        return m;
    }();
    return map;
}

QJsonObject describe(const ToolSpec &s, bool output)
{
    auto o = ToolRegistry::specJson(s);
    if (!output) o.remove("outputSchema");
    o["toolset"] = s.toolset;
    const auto ui = toolUiLocation(s.name);
    if (!ui.isEmpty()) o["ui"] = ui;
    QJsonArray guides;
    for (const auto &g : toolsetGuides(s.toolset)) guides.append("evolver://guide/" + g);
    o["guides"] = guides;
    return o;
}
}  // namespace

QString firstSentence(const QString &text)
{
    const auto m = QRegularExpression("^.*?[.!?](?=\\s|$)").match(text);
    return m.hasMatch() ? m.captured() : text;
}

QStringList toolsetGuides(const QString &toolset)
{
    static const QHash<QString, QStringList> guides{
        {"core", {"index"}},
        {"assist", {"ui-assist", "tutorials", "editor", "testing"}},
        {"advanced", {"index"}},
        {"design", {"design", "fluid-statics", "sketch-operations", "cad-import", "moments", "topology"}},
        {"jobs", {"jobs", "study", "critical-fill", "limit-search", "mesh-target"}},
        {"physics", {"physics", "fluid-statics"}},
        {"research", {"research", "matlab-contract"}}};
    return guides.value(toolset);
}

QString toolUiLocation(const QString &tool) { return uiLocations().value(tool); }

QString leanCatalogInstructions(const ToolRegistry &tools)
{
    QMap<QString, QStringList> bySet;
    for (const auto *s : tools.enabledTools())
        if (s->toolset != "core") bySet[s->toolset].append(s->name);
    QString text =
        "\nLean tool list: only core tools are listed. Before you use any other tool, call tool_describe with tools "
        "set to its names. It returns the schema, UI location and guides and adds the tools to your list "
        "(notifications/tools/list_changed). If a described tool does not appear, call tool_run with name and "
        "arguments. tool_describe with toolset returns one-line summaries.";
    for (auto it = bySet.begin(); it != bySet.end(); ++it) {
        const auto purpose = toolsetPurpose().value(it.key());
        text += "\n" + it.key() + (purpose.isEmpty() ? QString() : " (" + purpose + ")") + ": " + it.value().join(", ");
    }
    return text;
}

void registerCatalogTools(ToolRegistry &tools)
{
    ToolSpec d;
    d.name = "tool_describe";
    d.title = "Describe tools";
    d.description = "Return the full schema, UI location and guides of the named tools and add them to your tool list. "
                    "With only toolset, return one-line summaries of its tools.";
    d.toolset = "core";
    d.readOnly = true;
    d.idempotent = true;
    QJsonObject names = prop("array", "Tool names to describe and load");
    names["items"] = QJsonObject{{"type", "string"}};
    d.inputSchema = objectSchema({{"tools", names},
                                  {"toolset", prop("string", "Toolset to summarize, or with load true to load whole")},
                                  {"load", prop("boolean", "Add the tools to your tool list (default true for tools, false for toolset)")},
                                  {"output_schema", prop("boolean", "Include each tool's output schema (default false)")}},
                                 {});
    d.outputSchema = objectSchema({{"tools", prop("array", {})}, {"loaded", prop("array", {})}}, {"tools", "loaded"});
    d.handler = [&tools](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        const auto set = a.value("toolset").toString();
        QStringList wanted;
        for (const auto &v : a.value("tools").toArray()) {
            if (!v.isString()) { reply(failure("tools must be an array of tool names")); return; }
            wanted.append(v.toString());
        }
        if (wanted.isEmpty() && set.isEmpty()) {
            QJsonArray sets;
            QMap<QString, int> counts;
            for (const auto *s : tools.enabledTools()) ++counts[s->toolset];
            for (auto it = counts.begin(); it != counts.end(); ++it)
                sets.append(QJsonObject{{"toolset", it.key()}, {"tools", it.value()}, {"purpose", toolsetPurpose().value(it.key())}});
            reply({{{"tools", QJsonArray{}}, {"loaded", QJsonArray{}}, {"toolsets", sets}}, "Pass tools or toolset", {}, false});
            return;
        }
        const bool output = a.value("output_schema").toBool();
        QJsonArray described;
        QStringList load, unknown;
        if (!wanted.isEmpty()) {
            for (const auto &name : wanted) {
                const auto *s = tools.find(name);
                if (!s) { unknown.append(name); continue; }
                described.append(describe(*s, output));
                load.append(name);
            }
        } else {
            bool any = false;
            const bool whole = a.value("load").toBool(false);
            for (const auto *s : tools.enabledTools()) {
                if (s->toolset != set) continue;
                any = true;
                if (whole) { described.append(describe(*s, output)); load.append(s->name); }
                else described.append(QJsonObject{{"name", s->name}, {"summary", firstSentence(s->description)},
                                                  {"read_only", s->readOnly}});
            }
            if (!any) { reply(failure("Unknown or disabled toolset: " + set)); return; }
        }
        if (!unknown.isEmpty() && described.isEmpty()) {
            reply(failure("Unknown or disabled tools: " + unknown.join(", ") + ". Call tool_describe with a toolset to list names."));
            return;
        }
        const bool doLoad = wanted.isEmpty() ? a.value("load").toBool(false) : a.value("load").toBool(true);
        QStringList added;
        if (doLoad && ctx.loadTools) added = ctx.loadTools(load);
        QJsonObject result{{"tools", described}, {"loaded", QJsonArray::fromStringList(added)}};
        if (!unknown.isEmpty()) result["unknown"] = QJsonArray::fromStringList(unknown);
        QString summary = QString("%1 tool(s) described").arg(described.size());
        if (!added.isEmpty()) summary += "; added to your tool list: " + added.join(", ");
        if (!unknown.isEmpty()) summary += "\nUnknown: " + unknown.join(", ");
        reply({result, summary, {}, false});
    };
    tools.add(d);

    ToolSpec r;
    r.name = "tool_run";
    r.title = "Run a tool by name";
    r.description = "Call any enabled tool by name with its arguments, for tools your client has not listed. "
                    "Consent, approvals and budgets apply as for a direct call.";
    r.toolset = "core";
    r.inputSchema = objectSchema({{"name", prop("string", "Tool name")},
                                  {"arguments", prop("object", "The tool's arguments; see tool_describe")}},
                                 {"name"});
    // McpServer unwraps tool_run before admission; reaching this handler means
    // a nested or host-internal call, which is refused.
    r.handler = [](const QJsonObject &, ToolContext, ToolReply reply) { reply(failure("tool_run cannot be nested")); };
    tools.add(r);
}
}  // namespace Mcp
