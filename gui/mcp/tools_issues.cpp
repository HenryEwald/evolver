#include "tools_issues.h"
#include "sessions.h"
#include "schema.h"
#include "../assist/fixledger.h"

// D-258 Task 10: agents record broken or unusable tools, controls and
// features in the fix ledger (plan section 4.7) and list its entries.
namespace Mcp {
namespace {
ToolResult failure(const QString &why) { return {{{"error", why}}, why, {}, true}; }
constexpr int FieldLimit = 2000;
const QStringList textFields{"target", "kind", "tried", "observed", "expected", "error_text", "workaround"};

QString ledgerPath(const SessionManager &sessions)
{
    const QString set = sessions.property("fixLedgerPath").toString();
    return set.isEmpty() ? configuredFixLedgerPath() : set;
}

QJsonObject entryJson(const FixEntry &e)
{
    return {{"id", e.id}, {"date", e.date}, {"build", e.build}, {"target", e.target}, {"kind", e.kind},
            {"tried", e.tried}, {"observed", e.observed}, {"expected", e.expected}, {"error_text", e.errorText},
            {"workaround", e.workaround}, {"session", e.session}, {"status", e.status},
            {"seen_again", QJsonArray::fromStringList(e.seenAgain)}};
}
}

void registerIssueTools(ToolRegistry &tools, SessionManager &sessions)
{
    ToolSpec record;
    record.name = record.title = "issue_record";
    record.description = "Record a tool, control or feature that is broken, unusable or wrongly documented in the fix ledger. "
                         "A repeat of an open entry's target and observation adds to that entry.";
    record.toolset = "core";
    record.inputSchema = objectSchema({{"target", prop("string", "Control id, tool name or feature")},
                                       {"kind", prop("string", "broken, unusable or wrong-doc")},
                                       {"tried", prop("string", "What was done: exact command, arguments or clicks")},
                                       {"observed", prop("string", "What happened")},
                                       {"expected", prop("string", "What should happen, and the source that says so")},
                                       {"error_text", prop("string", "Exact error message, if any")},
                                       {"workaround", prop("string", "What was used instead, or none")}},
                                      {"target", "kind", "observed"});
    record.outputSchema = objectSchema({{"id", prop("string", {})}, {"path", prop("string", {})}, {"existing", prop("boolean", {})}},
                                       {"id", "path", "existing"});
    record.handler = [&sessions](const QJsonObject &a, ToolContext, ToolReply reply) {
        for (const auto &key : textFields)
            if (a.value(key).toString().size() > FieldLimit) { reply(failure(key + " is longer than 2000 characters")); return; }
        FixLedger ledger(ledgerPath(sessions));
        QSet<QString> before;
        for (const auto &e : ledger.entries()) before.insert(e.id);
        FixEntry e;
        e.target = a.value("target").toString(); e.kind = a.value("kind").toString();
        e.tried = a.value("tried").toString(); e.observed = a.value("observed").toString();
        e.expected = a.value("expected").toString(); e.errorText = a.value("error_text").toString();
        e.workaround = a.value("workaround").toString();
        e.build = fixLedgerBuild(); e.session = "agent (" + sessions.clientName + ")";
        QString why;
        const QString id = ledger.record(e, &why);
        if (id.isEmpty()) { reply(failure(why)); return; }
        const bool existing = before.contains(id);
        reply({{{"id", id}, {"path", ledger.path()}, {"existing", existing}},
               (existing ? "Added to " : "Recorded ") + id + " in " + ledger.path(), {}, false});
    };
    tools.add(record);

    ToolSpec list;
    list.name = list.title = "issue_list";
    list.description = "List fix ledger entries, open ones by default.";
    list.toolset = "core";
    list.readOnly = true; list.idempotent = true;
    list.inputSchema = objectSchema({{"status", prop("string", "open (default), fixed or all")}}, {});
    list.outputSchema = objectSchema({{"path", prop("string", {})}, {"entries", prop("array", {})}}, {"path", "entries"});
    list.handler = [&sessions](const QJsonObject &a, ToolContext, ToolReply reply) {
        const QString status = a.value("status").toString("open");
        if (!QStringList{"open", "fixed", "all"}.contains(status)) { reply(failure("status must be open, fixed or all")); return; }
        FixLedger ledger(ledgerPath(sessions));
        QJsonArray rows;
        for (const auto &e : ledger.entries())
            if (status == "all" || e.status == status) rows.append(entryJson(e));
        reply({{{"path", ledger.path()}, {"entries", rows}},
               QString("%1 %2 entries in %3").arg(rows.size()).arg(status == "all" ? QString() : status).arg(ledger.path()).simplified(),
               {}, false});
    };
    tools.add(list);
}
}
