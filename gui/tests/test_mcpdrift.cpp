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

// S2 step 3: the joins among the action registry, gui/commands/coverage.csv,
// the control help catalog and the local manuals. The registry is the one
// source of an operation's command; the other tables point at it.
#include "actions.h"
#include "help/controlhelp.h"
#include "mcp/tools_actions.h"

UNIT_SUITE(operationJoins)
{
    const QString root = QStringLiteral(EVOLVER_SOURCE_ROOT);
    auto offenders = [](const QStringList &bad) {
        return bad.isEmpty() ? QString() : QString(" (%1 bad: %2)").arg(bad.size()).arg(QStringList(bad.mid(0, 8)).join(", "));
    };
    QSet<QString> coverage;
    QFile csv(root + "/gui/commands/coverage.csv");
    u.check(csv.open(QIODevice::ReadOnly | QIODevice::Text), "commands/coverage.csv opens");
    for (const auto &line : QString::fromUtf8(csv.readAll()).split('\n', Qt::SkipEmptyParts).mid(1))
        coverage.insert(line.section(',', 0, 0).trimmed());

    QStringList duplicate, uncovered, command;
    QSet<QString> ids;
    for (const ActionSpec &a : Actions::all()) {
        if (ids.contains(a.id)) duplicate << a.id;
        ids.insert(a.id);
        if (!coverage.contains(a.coverageRow.isEmpty() ? a.id : a.coverageRow)) uncovered << a.id;
        const auto *entry = Help::findByObject(a.id);
        // A Design action without a template submits from its own adapter;
        // its help names what that adapter sends.
        if (entry && !entry->command.isEmpty() && !a.commandTemplate.isEmpty() && entry->command != a.commandTemplate)
            command << a.id + "[" + entry->command + " | " + a.commandTemplate + "]";
    }
    u.check(duplicate.isEmpty(), "action ids are unique" + offenders(duplicate));
    u.check(uncovered.isEmpty(), "every action has a coverage.csv row" + offenders(uncovered));
    u.check(command.isEmpty(), "help shows the registry's command for each action" + offenders(command));

    // action_run and the form send the same text for the same value.
    u.check(Mcp::actionArgText(0.1) == "0.1" && Mcp::actionArgText(6000.0) == "6000" &&
            Mcp::actionArgText(QString("0.10")) == "0.10" && Mcp::actionArgText(1e-7).toDouble() == 1e-7 &&
            Mcp::actionArgText(1.0 / 3).toDouble() == 1.0 / 3,
            "action_run writes a number in its shortest round-trip form (" + Mcp::actionArgText(0.1) + ")");
}
