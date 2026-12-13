#include "unit.h"
#include "assist/chatqueue.h"
#include "assist/uiinventory.h"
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
        Assist::ChatQueue queue;
        bool testing=false;
        int lastLimit = 0, lastDelay = -1;
        Assist::ChatQueue *chat() override { return &queue; }
        bool testMode() const override { return testing; }
        QJsonObject inventory(int offset,int limit,bool record) override
        {
            calls << QString("inventory:%1:%2:%3").arg(offset).arg(limit).arg(record);
            return {{"controls",QJsonArray{}},{"total",0}};
        }
        QJsonObject capture(const QString &target,const QString &theme,bool checks) override
        {
            calls << QString("capture:%1:%2:%3").arg(target,theme).arg(checks);
            return {{"path","fixture.png"},{"device_pixel_ratio",1},{"width",100},{"height",100},{"findings",QJsonArray{}}};
        }
        void act(const QJsonObject &args, std::function<void(QJsonObject)> done, std::function<bool()> ) override
        {
            calls << "act:" + args.value("input").toString();
            done({{"error","covered"},{"covered_by","fixtureCover"}});
        }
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
                            "chat_wait", "chat_reply", "tutorial_state", "tutorial_note",
                            "editor_get", "editor_outline", "editor_mark", "editor_reveal", "editor_propose",
                            "ui_plan_propose", "ui_act", "ui_inventory", "ui_capture"};
    bool registered = true, headless = true;
    for (const auto &n : names) {
        registered &= tools.find(n) && tools.find(n)->toolset == "assist";
        headless &= run(none, n, {}).structured.value("error") == "requires an attached GUI session";
    }
    u.check(registered && tools.listJson().size() == names.size(), "all assist tools registered");
    u.check(headless, "no host: every tool requires an attached GUI session");
    fake.queue.plans.gate.setTestMode(true);
    const auto real=run(tools,"ui_act",{{"target","a"},{"action","trigger"},{"input","real"}});
    u.check(real.isError && real.structured.value("covered_by")=="fixtureCover" &&
            fake.calls.last()=="act:real", "real input mode and hit-test details reach the caller");
    u.check(run(tools,"ui_act",{{"target","a"},{"action","trigger"},{"input","other"}}).isError &&
            fake.calls.count("act:real")==1, "unknown input mode is refused");
    u.check(run(tools,"ui_inventory",{{"record_missing",true}}).isError,"missing controls can be recorded only in test mode");
    u.check(run(tools,"ui_capture",{{"target","window"}}).isError,"the capture tool requires a test workspace");
    u.check(run(tools,"ui_act",{{"object_path","/a"},{"action","trigger"},{"input","real"}}).isError &&
            fake.calls.count("act:real")==1,"object paths require test mode");
    fake.testing=true;
    const auto capture=run(tools,"ui_capture",{{"target","window"},{"theme","dark"},{"checks",false}});
    u.check(!capture.isError && fake.calls.last()=="capture:window:dark:0" && capture.extraContent.size()==1
            && capture.extraContent.first().toObject().value("type")=="resource_link","capture options forwarded and PNG linked by default");
    u.check(!run(tools,"ui_inventory",{{"offset",1},{"limit",200},{"record_missing",true}}).isError &&
            fake.calls.last()=="inventory:1:200:1" && tools.find("ui_inventory")->readOnly,"inventory forwards bounded paging and record request");
    u.check(run(tools,"ui_inventory",{{"limit",201}}).isError,"inventory refuses oversized page");
    u.check(run(tools,"ui_act",{{"object_path","/a"},{"action","trigger"}}).isError &&
            fake.calls.count("act:real")==1,"object paths require real input");
    run(tools,"ui_act",{{"object_path","/a"},{"action","trigger"},{"input","real"}});
    u.check(fake.calls.count("act:real")==2,"real object path reaches the test host");
    u.check(tools.find("ui_snapshot")->readOnly && tools.find("ui_describe")->readOnly && tools.find("manual_lookup")->readOnly
                && !tools.find("ui_highlight")->readOnly, "read-only flags");
    // D-258 Task 17: a host without a lesson.
    u.check(tools.find("tutorial_state")->readOnly && !tools.find("tutorial_note")->readOnly
                && run(tools, "tutorial_state", {}).structured == QJsonObject{{"active", false}},
            "tutorial_state is read-only and reports no running lesson");
    u.check(run(tools, "tutorial_note", {{"kind", "help_used"}}).isError
                && run(tools, "tutorial_note", {{"kind", "help_used"}}).summary.contains("no lesson"),
            "tutorial_note without a running lesson is refused");
    // D-258 Task 18: a host without an Editor, then the argument checks.
    u.check(run(tools, "editor_get", {}).isError && run(tools, "editor_get", {}).summary == "the Editor is not available"
                && tools.find("editor_get")->readOnly && tools.find("editor_outline")->readOnly
                && !tools.find("editor_mark")->readOnly && !tools.find("editor_reveal")->readOnly,
            "editor tools without an Editor are refused; get and outline are read-only");
    u.check(run(tools, "editor_get", {{"from", 0}}).summary.contains("from must")
                && run(tools, "editor_get", {{"from", 5}, {"to", 2}}).summary.contains("from must")
                && run(tools, "editor_get", {{"limit", 60001}}).summary.contains("limit"),
            "editor_get refuses bad line ranges and limits");
    u.check(run(tools, "editor_outline", {{"depth", 5}}).summary.contains("depth"), "editor_outline depth is 1 to 4");
    QJsonArray tenMarks;
    for (int i = 0; i < 10; ++i) tenMarks.append(QJsonObject{{"from", i + 1}, {"label", "x"}});
    u.check(run(tools, "editor_mark", {}).summary.contains("at most 9") && run(tools, "editor_mark", {{"marks", tenMarks}}).summary.contains("at most 9")
                && run(tools, "editor_mark", {{"marks", QJsonArray{QJsonObject{{"from", 3}, {"to", 2}, {"label", "x"}}}}}).summary.contains("from at least")
                && run(tools, "editor_mark", {{"marks", QJsonArray{QJsonObject{{"from", 1}, {"label", QString(81, 'x')}}}}}).summary.contains("label"),
            "editor_mark refuses missing or ten marks, reversed ranges and long labels");
    u.check(run(tools, "editor_reveal", {}).summary.contains("at least 1"), "editor_reveal needs a line");
    // D-258 Task 19: editor_propose argument checks, then a host without an Editor.
    u.check(!tools.find("editor_propose")->readOnly && run(tools, "editor_propose", {}).summary.contains("from must")
                && run(tools, "editor_propose", {{"from", 4}, {"to", 2}, {"replacement", "x"}}).summary.contains("from must")
                && run(tools, "editor_propose", {{"from", 1}}).summary.contains("replacement")
                && run(tools, "editor_propose", {{"from", 1}, {"replacement", QString(20001, 'x')}}).summary.contains("replacement")
                && run(tools, "editor_propose", {{"from", 1}, {"replacement", "x"}, {"reason", QString(601, 'x')}}).summary.contains("reason")
                && run(tools, "editor_propose", {{"from", 1}, {"replacement", "x"}, {"wait_s", 21}}).summary.contains("wait_s"),
            "editor_propose refuses bad ranges, missing or long text and long waits");
    u.check(run(tools, "editor_propose", {{"from", 1}, {"replacement", "x"}}).summary == "the Editor is not available"
                && run(tools, "editor_propose", {{"proposal_id", "proposal-1"}}).summary == "the Editor is not available",
            "editor_propose without an Editor is refused");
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

UNIT_SUITE(uiObjectPath)
{
    QObject root;
    root.setObjectName("window");
    QObject first(&root), second(&root), named(&root);
    named.setObjectName("name/with[delimiters]");
    u.check(Assist::objectPath(first,{&root})=="/window/QObject[0]" &&
            Assist::objectPath(second,{&root})=="/window/QObject[1]","unnamed siblings have distinct indexed paths");
    u.check(Assist::objectPath(named,{&root})=="/window/name%2Fwith%5Bdelimiters%5D","path delimiters are escaped");
    QObject duplicate(&root);
    duplicate.setObjectName(named.objectName());
    u.check(Assist::objectPath(duplicate,{&root}).endsWith("%5D[1]"),"duplicate object names have separate paths");
}
