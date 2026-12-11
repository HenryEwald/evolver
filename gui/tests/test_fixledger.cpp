// D-258 Tasks 9-10: fix ledger numbering, duplicates, round trip, sessions
// and the issue tools.
#include "unit.h"
#include "assist/chatqueue.h"
#include "assist/fixledger.h"
#include "assist/sessionsummary.h"
#include "mcp/assisthost.h"
#include "mcp/enginepool.h"
#include "mcp/sessions.h"
#include "mcp/tools_issues.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>

namespace {

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void writeAll(const QString &path, const QByteArray &bytes)
{
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write(bytes);
}

FixEntry sample(const QString &target, const QString &observed, const QString &session)
{
    FixEntry e;
    e.target = target; e.kind = "broken"; e.observed = observed; e.session = session;
    e.build = "unit"; e.tried = "pressed it"; e.expected = "it works";
    return e;
}

} // namespace

UNIT_SUITE(fixLedger)
{
    QTemporaryDir tmp;
    u.check(tmp.isValid(), "temporary folder");
    const QString path = tmp.filePath("ledger/fix-ledger.md");

    // Numbering: a missing file starts at FIX-001; an existing ledger continues
    // after its highest number, whatever its order.
    FixLedger ledger(path);
    QString error;
    u.check(ledger.record(sample("evolve.go", "Nothing happens. The run never starts.", "s1"), &error) == "FIX-001"
            && error.isEmpty(), "first entry in a new file is FIX-001");
    u.check(readAll(path).startsWith("# Fix ledger\n\n## Entries\n\n### FIX-001: evolve.go: Nothing happens\n"),
            "a new file gets the header and the first sentence as the symptom");
    const QString seeded = tmp.filePath("seeded.md");
    writeAll(seeded, "# Fix ledger\r\n\r\n## Entries\r\n\r\n### FIX-012: a: x\r\n\r\n- Kind: broken\r\n"
                     "- Observed: x\r\n- Status: fixed (abc)\r\n### FIX-007: b: y\r\n- Observed: y\r\n"
                     "- Audit: one\r\n  two\r\n- Status: open\r\n");
    FixLedger old(seeded);
    u.check(old.record(sample("c", "z", "s1"), &error) == "FIX-013", "next number follows the highest, not the last");
    const QByteArray seededText = readAll(seeded);
    u.check(seededText.startsWith("# Fix ledger\r\n\r\n## Entries\r\n\r\n### FIX-012: a: x\r\n")
            && seededText.contains("- Audit: one\r\n  two\r\n- Status: open\r\n\r\n### FIX-013: c: z\r\n")
            && !seededText.contains("\r\r") && seededText.count('\n') == seededText.count("\r\n"),
            "existing text and CRLF line ends are kept");

    // Duplicates: the same target and observation append to the open entry.
    FixEntry again = sample("evolve.go", "Nothing happens.  The run\nnever starts.", "s2");
    again.date = "2026-12-10"; again.build = "b2";
    u.check(ledger.record(again, &error) == "FIX-001", "same target and observation returns the existing id");
    u.check(readAll(path).contains("- Seen again: 2026-12-10, b2, s2\n- Status: open\n"),
            "the second report adds a Seen again line before Status");
    u.check(ledger.record(sample("evolve.go", "A different symptom", "s1"), &error) == "FIX-002",
            "a different observation is a new entry");
    u.check(old.record(sample("a", "x", "s3"), &error) == "FIX-014", "a fixed entry is not reopened by a duplicate");

    // Round trip of every field.
    FixEntry full = sample("tool:design_solve", "Error 1043 on solve", "s3");
    full.date = "2026-12-09"; full.kind = "wrong-doc"; full.errorText = "Error 1043:\n  bad";
    full.workaround = "used the CLI";
    const QString id = ledger.record(full, &error);
    FixEntry back;
    for (const auto &e : ledger.entries()) if (e.id == id) back = e;
    u.check(id == "FIX-003" && back.target == "tool:design_solve" && back.date == "2026-12-09"
            && back.build == "unit" && back.kind == "wrong-doc" && back.tried == "pressed it"
            && back.observed == "Error 1043 on solve" && back.expected == "it works"
            && back.errorText == "Error 1043: bad" && back.workaround == "used the CLI"
            && back.session == "s3" && back.status == "open", "every field reads back");
    FixEntry blank = sample("t", "o", "");
    blank.tried.clear(); blank.expected.clear(); blank.build.clear();
    ledger.record(blank, &error);
    const FixEntry last = ledger.entries().last();
    u.check(last.tried == "not given" && last.workaround == "none" && last.session == "unknown"
            && last.build == "unknown" && last.errorText.isEmpty() && !readAll(path).contains("- Error text: \n"),
            "empty fields get placeholders and an empty error text is left out");
    u.check(old.entries().size() == 4 && old.entries()[1].status == "open" && old.entries()[0].status == "fixed",
            "status reads open or fixed");
    u.check(old.open().size() == 3, "open() leaves fixed entries out");

    // Session filter: reported or seen again by the session.
    QStringList s2;
    for (const auto &e : ledger.forSession("s2")) s2 << e.id;
    QStringList s1;
    for (const auto &e : ledger.forSession("s1")) s1 << e.id;
    u.check(s2 == QStringList{"FIX-001"} && s1 == QStringList{"FIX-001", "FIX-002"}, "forSession includes Seen again");

    // Refusals leave the file unchanged.
    const QByteArray before = readAll(path);
    FixEntry bad = sample("x", "y", "s");
    bad.kind = "cosmetic";
    u.check(ledger.record(bad, &error).isEmpty() && error.contains("Kind"), "unknown kind is refused");
    u.check(ledger.record(sample(" ", "y", "s"), &error).isEmpty() && error.contains("target"), "empty target is refused");
    u.check(ledger.record(sample("x", "\n", "s"), &error).isEmpty() && error.contains("observation"),
            "empty observation is refused");
    u.check(readAll(path) == before, "refused entries write nothing");

    // Default path: the checkout's ledger from inside it, else the data folder.
    QDir(tmp.path()).mkpath("repo/planning/gui");
    QDir(tmp.path()).mkpath("repo/build/gui/bin");
    writeAll(tmp.filePath("repo/planning/gui/DECISIONS.md"), "x");
    u.check(QDir::cleanPath(defaultFixLedgerPath(tmp.filePath("repo/build/gui/bin")))
            == QDir::cleanPath(tmp.filePath("repo/planning/gui/fix-ledger.md")), "repository checkout ledger");
    u.check(defaultFixLedgerPath(tmp.filePath("ledger")).endsWith("/automation/fix-ledger.md"),
            "outside a checkout the data folder ledger");
}

// D-258 Task 10: issue_record and issue_list write and read the same ledger.
UNIT_SUITE(issueTools)
{
    using namespace Mcp;
    QTemporaryDir tmp;
    Policy policy;
    policy.addRoot(tmp.path(), true);
    EnginePool pool(policy, []() -> HeadlessWorkspace * { return nullptr; });
    SessionManager sessions(pool, policy, tmp.path());
    sessions.clientName = "unit-agent";
    const QString path = tmp.filePath("fix-ledger.md");
    sessions.setProperty("fixLedgerPath", path);
    ToolRegistry tools;
    registerIssueTools(tools, sessions);
    auto call = [&](const QString &name, const QJsonObject &args) {
        ToolResult out;
        tools.find(name)->handler(args, ToolContext{}, [&](const ToolResult &r) { out = r; });
        return out;
    };
    u.check(tools.find("issue_record") && tools.find("issue_list") && tools.find("issue_list")->readOnly
            && tools.find("issue_record")->toolset == "core", "both tools registered in core");
    const QJsonObject report{{"target", "design_solve"}, {"kind", "broken"}, {"observed", "Error 1043"},
                             {"tried", "design_solve with defaults"}, {"error_text", "Error 1043: bad"}};
    auto first = call("issue_record", report);
    u.check(!first.isError && first.structured["id"] == "FIX-001" && !first.structured["existing"].toBool()
            && first.structured["path"] == path, "issue_record returns the new id and the ledger path");
    auto second = call("issue_record", report);
    u.check(!second.isError && second.structured["id"] == "FIX-001" && second.structured["existing"].toBool(),
            "a repeat report adds to the open entry");
    const FixEntry e = FixLedger(path).entries().value(0);
    u.check(e.session == "agent (unit-agent)" && e.build.contains(" built ") && e.errorText == "Error 1043: bad"
            && e.seenAgain.size() == 1, "session, build and error text are recorded");
    u.check(call("issue_record", QJsonObject{{"target", "x"}, {"kind", "cosmetic"}, {"observed", "y"}}).isError,
            "unknown kind is an error");
    u.check(call("issue_record", QJsonObject{{"target", "x"}, {"kind", "broken"}, {"observed", QString(2001, 'y')}}).isError,
            "fields over 2000 characters are refused");
    auto listed = call("issue_list", {});
    u.check(!listed.isError && listed.structured["entries"].toArray().size() == 1
            && listed.structured["entries"].toArray()[0].toObject()["target"] == "design_solve", "issue_list lists open entries");
    u.check(call("issue_list", QJsonObject{{"status", "fixed"}}).structured["entries"].toArray().isEmpty()
            && call("issue_list", QJsonObject{{"status", "all"}}).structured["entries"].toArray().size() == 1,
            "status filter");
    u.check(call("issue_list", QJsonObject{{"status", "closed"}}).isError, "unknown status is an error");

    const QString sessionPath=tmp.filePath("ledger/attached-session.md");
    sessions.setProperty("testProfile",tmp.path());
    sessions.setProperty("masterFixLedgerPath",path);
    sessions.setProperty("fixLedgerPath",sessionPath);
    u.check(call("issue_record",report).structured["error"]=="repro_steps is required in test mode",
            "test reports require reproduction steps");
    auto tested=report;
    tested["repro_steps"]=QJsonArray{"Open the Design workspace.","Press Solve."};
    tested["card"]="design-apply";
    auto reply=call("issue_record",tested);
    const auto detail=FixLedger(sessionPath).entries().value(0);
    u.check(!reply.isError && reply.structured["path"]==sessionPath && detail.triage=="unconfirmed" &&
            detail.reproSteps.size()==2 && detail.card=="design-apply" && detail.buildHash==fixLedgerBuildHash(),
            "test reports round trip the assigned ledger and provenance");
    tested["triage"]="reproduced";
    u.check(call("issue_record",tested).isError,"the tester cannot promote a finding to reproduced");
    u.check(call("issue_list",{}).structured["entries"].toArray().size()==1,"test listing deduplicates the master and session files");
}

UNIT_SUITE(ledgerMerge)
{
    QTemporaryDir tmp;
    const auto master=tmp.filePath("master.md"), session=tmp.filePath("session.md");
    writeAll(master,"### FIX-009: old: legacy\n\n- Kind: broken\n- Observed: legacy\n- Status: open\n");
    FixLedger base(master), source(session);
    QString error;
    auto entry=sample("new_control","clipped label","s1");
    entry.triage="reproduced";
    entry.reproSteps={"Open \"fixture\".\nKeep its default size.","Read the label."};
    entry.buildHash=QString(64,'a');
    entry.capture="captures/window.png";
    entry.card="layout";
    source.record(entry,&error);
    auto pending=sample("another","unknown","s1");
    pending.triage="unconfirmed";
    source.record(pending,&error);
    const auto original=readAll(session);
    u.check(base.mergeReproduced({session},&error)==1 && error.isEmpty(),"only reproduced entries merge");
    const auto merged=base.entries();
    u.check(merged.size()==2 && merged[0].id=="FIX-009" && merged[0].triage=="open" && merged[1].id=="FIX-010",
            "old rows read and merge uses the next FIX number");
    u.check(merged.value(1).reproSteps==entry.reproSteps && merged.value(1).buildHash==entry.buildHash &&
            merged.value(1).capture==entry.capture && merged.value(1).card==entry.card &&
            merged.value(1).triage=="reproduced","new fields survive JSON step encoding and merge");
    const auto after=readAll(master);
    u.check(base.mergeReproduced({session},&error)==0 && readAll(master)==after && readAll(session)==original,
            "retry is deduplicated and session evidence is preserved");
}

// D-258 Task 16: session_summary posts the done list and the entries this
// session recorded since the last summary; without a chat it returns text.
UNIT_SUITE(sessionSummary)
{
    using namespace Mcp;
    QTemporaryDir tmp;
    Policy policy;
    policy.addRoot(tmp.path(), true);
    EnginePool pool(policy, []() -> HeadlessWorkspace * { return nullptr; });
    SessionManager sessions(pool, policy, tmp.path());
    sessions.clientName = "unit-agent";
    const QString path = tmp.filePath("fix-ledger.md");
    sessions.setProperty("fixLedgerPath", path);
    struct Fake : AssistHost {
        Assist::ChatQueue queue;
        QJsonObject snapshot(int) override { return {}; }
        QJsonObject describe(const QStringList &) override { return {}; }
        QJsonObject highlight(const QStringList &, bool, int) override { return {}; }
        QJsonObject callout(const QString &, const QString &, const QString &, const QString &, int) override { return {}; }
        void clear(int) override {}
        QJsonObject manual(const QString &, int) override { return {}; }
        Assist::ChatQueue *chat() override { return &queue; }
    } fake;
    ToolRegistry tools, headless;
    registerIssueTools(tools, sessions, &fake);
    registerIssueTools(headless, sessions);
    auto call = [](ToolRegistry &r, const QString &name, const QJsonObject &args) {
        ToolResult out;
        r.find(name)->handler(args, ToolContext{}, [&](const ToolResult &x) { out = x; });
        return out;
    };
    const auto *spec = tools.find("session_summary");
    u.check(spec && spec->toolset == "core" && !spec->readOnly, "session_summary is a core tool");

    // Another session's entry and one from before the mark stay out.
    FixLedger ledger(path);
    QString why;
    FixEntry other;
    other.target = "design_solve"; other.kind = "broken"; other.observed = "Error 1043"; other.session = "user";
    ledger.record(other, &why);
    FixEntry earlier = other;
    earlier.target = "ui_act"; earlier.observed = "nothing happened"; earlier.session = "agent (unit-agent)";
    ledger.record(earlier, &why);
    fake.queue.ledgerMark = Assist::markLedger(ledger);
    call(tools, "issue_record", {{"target", "global.agentPause"}, {"kind", "unusable"}, {"observed", "Pause stays grey"}});

    auto r = call(tools, "session_summary", {{"done", QJsonArray{"Explained the Pause button"}}, {"notes", "Try again later."}});
    const QString text = r.structured["text"].toString();
    u.check(!r.isError && r.structured["posted"].toBool() && r.structured["recorded"].toArray() == QJsonArray{"FIX-003"},
            "the summary lists only this session's entry recorded since the mark");
    u.check(text.startsWith("**Session summary**") && text.contains("- Explained the Pause button") && text.contains("Try again later.")
                && text.contains("**Recorded for fixing**") && text.contains("- FIX-003 `global.agentPause`: Pause stays grey")
                && !text.contains("FIX-001") && !text.contains("FIX-002"),
            "done, notes and one line per recorded entry");
    const auto &last = fake.queue.messages().last();
    u.check(last.author == "system" && last.summary && last.text == text && last.toJson().value("summary").toBool(),
            "the summary is a system bubble in the chat");
    r = call(tools, "session_summary", {{"done", QJsonArray{}}});
    u.check(r.structured["recorded"].toArray().isEmpty() && r.structured["text"].toString().contains("None")
                && r.structured["text"].toString().contains("did not report"),
            "a second summary shows None and says nothing was reported");
    call(tools, "issue_record", {{"target", "ui_act"}, {"kind", "broken"}, {"observed", "nothing happened"}});
    u.check(call(tools, "session_summary", {{"done", QJsonArray{"x"}}}).structured["recorded"].toArray() == QJsonArray{"FIX-002"},
            "an entry seen again by this session is listed again");
    QJsonArray many;
    for (int i = 0; i < 41; ++i) many.append("step");
    u.check(call(tools, "session_summary", {{"done", many}}).isError, "more than 40 done items is an error");
    u.check(call(tools, "session_summary", {{"done", QJsonArray{""}}}).isError, "blank done items are an error");
    u.check(call(tools, "session_summary", {{"done", QJsonArray{"x"}}, {"notes", QString(4001, 'n')}}).isError, "long notes are an error");
    const int before = fake.queue.messages().size();
    r = call(headless, "session_summary", {{"done", QJsonArray{"x"}}});
    u.check(!r.isError && !r.structured["posted"].toBool() && r.structured["text"].toString().contains("**Session summary**")
                && fake.queue.messages().size() == before,
            "without a GUI chat the tool returns the text and posts nothing");

    // Assist::agentSinceSummary and End chat's closing summary.
    u.check(!Assist::agentSinceSummary(fake.queue), "no agent reply after the last summary");
    fake.queue.postAgent("Hello", {}, true);
    u.check(Assist::agentSinceSummary(fake.queue), "an agent reply after the summary needs a new one");
    fake.queue.transcriptFolder = tmp.filePath("chat");
    fake.queue.postUser("hi", {});
    const QString transcript = fake.queue.transcriptPath();
    fake.queue.endSession("**Session summary**\n\nclosing");
    QFile file(transcript);
    u.check(fake.queue.messages().size() == 1 && fake.queue.messages()[0].summary && fake.queue.session().isEmpty()
                && file.open(QIODevice::ReadOnly) && file.readAll().contains("closing"),
            "End chat's summary goes to the old transcript and stays on view");
}
