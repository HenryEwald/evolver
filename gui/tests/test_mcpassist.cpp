#include "unit.h"
#include "mcp/assisthost.h"
#include "mcp/tools_assist.h"
#include <QJsonArray>

// D-258 Task 12: the assist tools' argument checks and replies over a fake
// host; the real host and overlay are checked by --verify-agent-overlay.
UNIT_SUITE(assistTools)
{
    using namespace Mcp;
    struct Fake : AssistHost {
        QStringList calls;
        int lastLimit = 0, lastDelay = -1;
        QJsonObject snapshot(int limit) override
        {
            lastLimit = limit;
            return {{"workspace", "evolve"}, {"controls", QJsonArray{QJsonObject{{"id", "a"}}}}, {"truncated", false}};
        }
        QJsonObject describe(const QStringList &ids) override
        {
            calls << "describe:" + ids.join(',');
            return {{"entries", QJsonArray{}}, {"unknown", QJsonArray::fromStringList(ids)}};
        }
        QJsonObject highlight(const QStringList &ids, bool numbered, int afterMs) override
        {
            calls << QString("highlight:%1:%2").arg(ids.join(',')).arg(numbered);
            lastDelay = afterMs;
            if (ids.contains("bad")) return {{"unknown", QJsonArray{"bad"}}};
            return {{"targets", QJsonArray{}}};
        }
        QJsonObject callout(const QString &id, const QString &, const QString &, const QString &placement, int) override
        {
            calls << "callout:" + id + ":" + placement;
            return {{"id", id}, {"number", 1}, {"visible", true}, {"where", "Evolve"}};
        }
        void clear(int afterMs) override { lastDelay = afterMs; calls << "clear"; }
        QJsonObject manual(const QString &query, int limit) override
        {
            lastLimit = limit;
            if (query != "refine") return {};
            return {{"file", "commands.htm"}, {"anchor", "refine"}, {"title", "refine"}, {"text", "Refines."}, {"truncated", false}};
        }
    } fake;
    ToolRegistry none, tools;
    none.setEnabledToolsets({"assist"});
    tools.setEnabledToolsets({"assist"});
    registerAssistTools(none, nullptr);
    registerAssistTools(tools, &fake);
    auto run = [](ToolRegistry &r, const QString &name, const QJsonObject &args) {
        ToolResult out;
        r.find(name)->handler(args, ToolContext{}, [&](const ToolResult &x) { out = x; });
        return out;
    };
    const QStringList names{"ui_snapshot", "ui_describe", "ui_highlight", "ui_callout", "ui_clear", "manual_lookup",
                            "chat_wait", "chat_reply", "tutorial_state", "tutorial_note"};
    bool registered = true, headless = true;
    for (const auto &n : names) {
        registered &= tools.find(n) && tools.find(n)->toolset == "assist";
        headless &= run(none, n, {}).structured.value("error") == "requires an attached GUI session";
    }
    u.check(registered && tools.listJson().size() == 10, "ten tools in the assist toolset");
    u.check(headless, "no host: every tool requires an attached GUI session");
    u.check(tools.find("ui_snapshot")->readOnly && tools.find("ui_describe")->readOnly && tools.find("manual_lookup")->readOnly
                && !tools.find("ui_highlight")->readOnly, "read-only flags");
    // D-258 Task 17: a host without a lesson.
    u.check(tools.find("tutorial_state")->readOnly && !tools.find("tutorial_note")->readOnly
                && run(tools, "tutorial_state", {}).structured == QJsonObject{{"active", false}},
            "tutorial_state is read-only and reports no running lesson");
    u.check(run(tools, "tutorial_note", {{"kind", "help_used"}}).isError
                && run(tools, "tutorial_note", {{"kind", "help_used"}}).summary.contains("no lesson"),
            "tutorial_note without a running lesson is refused");
    ToolRegistry defaults;
    registerAssistTools(defaults, &fake);
    u.check(!defaults.find("ui_snapshot"), "the assist toolset is off unless the host enables it");

    u.check(!run(tools, "ui_snapshot", {}).isError && fake.lastLimit == 200, "snapshot limit defaults to 200");
    u.check(run(tools, "ui_snapshot", {{"limit", 0}}).isError && run(tools, "ui_snapshot", {{"limit", 201}}).isError,
            "snapshot limit outside 1 to 200 is refused");
    u.check(run(tools, "ui_describe", {{"ids", QJsonArray{"a", "a", "b"}}}).summary.contains("2 unknown")
                && fake.calls.last() == "describe:a,b", "describe removes repeated ids and counts unknown ones");
    u.check(run(tools, "ui_describe", {{"ids", QJsonArray{}}}).isError && run(tools, "ui_describe", {{"ids", QJsonArray{1}}}).isError,
            "empty or non-string ids are refused");
    QJsonArray many;
    for (int i = 0; i < 21; ++i) many.append(QString("id%1").arg(i));
    u.check(run(tools, "ui_highlight", {{"ids", many}}).isError, "more than 20 highlight ids are refused");
    const auto hl = run(tools, "ui_highlight", {{"ids", QJsonArray{"a", "b"}}, {"numbered", true}, {"after_ms", 500}});
    u.check(!hl.isError && fake.calls.last() == "highlight:a,b:1" && fake.lastDelay == 500, "highlight passes ids, numbering and delay");
    u.check(run(tools, "ui_highlight", {{"ids", QJsonArray{"bad"}}}).isError, "an unknown target is an error");
    u.check(run(tools, "ui_highlight", {{"ids", QJsonArray{"a"}}, {"after_ms", -1}}).isError, "a negative delay is refused");
    u.check(!run(tools, "ui_callout", {{"id", "a"}, {"text", "t"}}).isError && fake.calls.last() == "callout:a:auto",
            "callout placement defaults to auto");
    u.check(run(tools, "ui_callout", {{"id", "a"}, {"text", " "}}).isError
                && run(tools, "ui_callout", {{"id", "a"}, {"text", "t"}, {"title", QString(81, 'x')}}).isError,
            "blank text and long titles are refused");
    u.check(!run(tools, "ui_clear", {{"after_ms", 100}}).isError && fake.lastDelay == 100, "clear passes its delay");
    const auto m = run(tools, "manual_lookup", {{"query", "refine"}});
    u.check(!m.isError && m.structured["uri"] == "evolver://manual/commands.htm" && fake.lastLimit == 4000,
            "manual_lookup asks for 4000 characters and links the page");
    u.check(run(tools, "manual_lookup", {{"query", "nothing"}}).isError, "no section is an error");
}
