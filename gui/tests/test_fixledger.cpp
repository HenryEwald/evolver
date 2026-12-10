// D-258 Tasks 9-10: fix ledger numbering, duplicates, round trip, sessions
// and the issue tools.
#include "unit.h"
#include "assist/fixledger.h"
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
}
