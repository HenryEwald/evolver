#include "unit.h"
#include "mcp/hosttools.h"
#include "mcp/sessions.h"
#include "mcp/jobs.h"
#include "mcp/version.h"
#include "mcp/tools_catalog.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTemporaryDir>

// D-258 Task 24: the registered tools match gui/mcp/tools.csv, and every
// tool and guide the server instructions name exists.
UNIT_SUITE(mcpDrift)
{
    using namespace Mcp;
    QFile csv(QStringLiteral(EVOLVER_SOURCE_ROOT) + "/gui/mcp/tools.csv");
    u.check(csv.open(QIODevice::ReadOnly | QIODevice::Text), "tools.csv opens");
    QMap<QString, QString> rows;
    const auto lines = QString::fromUtf8(csv.readAll()).split('\n', Qt::SkipEmptyParts);
    for (int i = 1; i < lines.size(); ++i) {
        const auto cells = lines[i].trimmed().split(',');
        if (cells.size() < 2) continue;
        u.check(!rows.contains(cells[0]), "tools.csv names " + cells[0] + " once");
        rows.insert(cells[0], cells[1]);
    }
    u.check(rows.size() > 0, "tools.csv has rows");

    QTemporaryDir tmp;
    Policy policy;
    policy.addRoot(tmp.path(), true);
    EnginePool pool(policy, []() -> HeadlessWorkspace * { return nullptr; });
    SessionManager sessions(pool, policy, tmp.path());
    JobManager jobs;
    ToolRegistry tools;
    ResourceRegistry resources;
    registerHostTools(tools, resources, sessions, pool, jobs, {});
    const auto toolsets = QSet<QString>(rows.begin(), rows.end());
    tools.setEnabledToolsets(toolsets);

    QSet<QString> registered;
    for (const auto &v : tools.listJson()) registered.insert(v.toObject().value("name").toString());
    for (auto it = rows.begin(); it != rows.end(); ++it) {
        const auto *spec = tools.find(it.key());
        u.check(spec, "tools.csv row is registered: " + it.key());
        if (spec && protectedCall(it.key(),{{"to_file","out.csv"}}))
            u.check(spec->inputSchema.value("properties").toObject().contains("plan_id"),"plan_id on "+it.key());
        if (spec) u.check(spec->toolset == it.value(), "toolset of " + it.key() + " is " + it.value());
        // U2 step 3: the readOnly display hint and the consent effect agree.
        // A tool the client may treat as read-only never needs attached
        // consent, and an inspect-only tool is not shown as a change.
        if (spec) {
            const auto plain = effect(it.key(), {});
            const auto exported = effect(it.key(), {{"to_file", "out.csv"}});
            if (spec->readOnly)
                u.check(plain <= Effect::Navigate && exported != Effect::Engine && exported != Effect::Document,
                        "readOnly hint has an inspect or navigate effect: " + it.key());
            if (plain >= Effect::Document)
                u.check(!spec->readOnly, "a protected tool is not hinted read-only: " + it.key());
            if (spec->destructive)
                u.check(plain >= Effect::Cancel, "a destructive hint has a changing effect: " + it.key());
        }
    }
    // Unknown and attached-only change tools stay protected by default.
    u.check(effect("no_such_tool", {}) == Effect::Document && protectedCall("ui_act", {}) &&
            protectedCall("design_edit", {}), "unknown tools and ui_act default to protected");
    u.check(effect("elements_query", {}) == Effect::Inspect && effect("elements_query", {{"to_file", "x"}}) == Effect::Write,
            "a mixed read/export tool is protected only when it writes");
    for (const auto &name : registered) u.check(rows.contains(name), "registered tool is in tools.csv: " + name);

    const QString text = serverInstructions();
    QSet<QString> named;
    auto m = QRegularExpression("\\b[a-z]+(?:_[a-z]+)+\\b").globalMatch(text);
    while (m.hasNext()) named.insert(m.next().captured());
    for (const auto &name : named) u.check(rows.contains(name), "instructions name a real tool: " + name);
    u.check(text.contains("Read evolver://guide/research for research workflow and provenance. Use explicit sessions and "
                          "the documented project budget."),
            "instructions keep the research sentence");
    // Lean profile: the catalog names only real tools, every tool has a UI
    // location and guides for tool_describe, and schemas stay within budget.
    const QString lean = leanCatalogInstructions(tools);
    auto leanNames = QRegularExpression("\\b[a-z]+(?:_[a-z]+)+\\b").globalMatch(lean);
    while (leanNames.hasNext()) {
        const auto name = leanNames.next().captured();
        if (name != "list_changed") u.check(rows.contains(name), "lean catalog names a real tool: " + name);
    }
    QSet<QString> guideNames;
    for (const auto &g : instructionGuides()) guideNames.insert(g);
    for (const auto *spec : tools.enabledTools()) {
        u.check(!toolUiLocation(spec->name).isEmpty(), "tool_describe has a UI location for " + spec->name);
        for (const auto &g : toolsetGuides(spec->toolset)) u.check(guideNames.contains(g), "toolset guide exists: " + g);
        if (spec->toolset != "core") u.check(lean.contains(spec->name), "lean catalog names " + spec->name);
        const auto bytes = QJsonDocument(ToolRegistry::specJson(*spec)).toJson(QJsonDocument::Compact).size();
        u.check(bytes <= 3072, QString("schema of %1 is %2 bytes; budget 3072").arg(spec->name).arg(bytes));
    }
    for (const auto &guide : instructionGuides()) {
        QString why;
        const auto read = resources.read("evolver://guide/" + guide, &why);
        const auto contents = read ? read->value("contents").toArray() : QJsonArray{};
        u.check(contents.size() == 1 && !contents[0].toObject().value("text").toString().isEmpty(),
                "guide exists and has text: " + guide);
    }
}
