#include "tools_issues.h"
#include "assisthost.h"
#include "sessions.h"
#include "schema.h"
#include "../assist/chatqueue.h"
#include "../assist/fixledger.h"
#include "../assist/sessionsummary.h"

// D-258 Task 10: agents record broken or unusable tools, controls and
// features in the fix ledger (plan section 4.7) and list its entries.
namespace Mcp {
namespace {
ToolResult failure(const QString &why) { return {{{"error", why}}, why, {}, true}; }
constexpr int FieldLimit = 2000, DoneLimit = 40, DoneItemLimit = 500, NotesLimit = 4000;
const QStringList textFields{"target", "kind", "tried", "observed", "expected", "error_text", "workaround"};

QJsonObject entryJson(const FixEntry &e)
{
    return {{"id", e.id}, {"date", e.date}, {"build", e.build}, {"target", e.target}, {"kind", e.kind},
            {"tried", e.tried}, {"observed", e.observed}, {"expected", e.expected}, {"error_text", e.errorText},
            {"workaround", e.workaround}, {"session", e.session}, {"status", e.status},
            {"seen_again", QJsonArray::fromStringList(e.seenAgain)}};
}
}

QString issueLedgerPath(const SessionManager &sessions)
{
    const QString set = sessions.property("fixLedgerPath").toString();
    return set.isEmpty() ? configuredFixLedgerPath() : set;
}

QString issueSession(const SessionManager &sessions) { return "agent (" + sessions.clientName + ")"; }

void registerIssueTools(ToolRegistry &tools, SessionManager &sessions, AssistHost *assist)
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
        FixLedger ledger(issueLedgerPath(sessions));
        QSet<QString> before;
        for (const auto &e : ledger.entries()) before.insert(e.id);
        FixEntry e;
        e.target = a.value("target").toString(); e.kind = a.value("kind").toString();
        e.tried = a.value("tried").toString(); e.observed = a.value("observed").toString();
        e.expected = a.value("expected").toString(); e.errorText = a.value("error_text").toString();
        e.workaround = a.value("workaround").toString();
        e.build = fixLedgerBuild(); e.session = issueSession(sessions);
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
        FixLedger ledger(issueLedgerPath(sessions));
        QJsonArray rows;
        for (const auto &e : ledger.entries())
            if (status == "all" || e.status == status) rows.append(entryJson(e));
        reply({{{"path", ledger.path()}, {"entries", rows}},
               QString("%1 %2 entries in %3").arg(rows.size()).arg(status == "all" ? QString() : status).arg(ledger.path()).simplified(),
               {}, false});
    };
    tools.add(list);

    ToolSpec summary;
    summary.name = summary.title = "session_summary";
    summary.description = "Post the end-of-session summary to the user's chat: what was done, notes, and the fix ledger entries "
                          "this session recorded since the last summary. Without a GUI chat it only returns the text.";
    summary.toolset = "core";
    auto done = prop("array", "What was done, one item each (at most 40 items of at most 500 characters)");
    done["items"] = QJsonObject{{"type", "string"}};
    summary.inputSchema = objectSchema({{"done", done}, {"notes", prop("string", "Anything else the user should know")}}, {"done"});
    summary.outputSchema = objectSchema({{"posted", prop("boolean", {})}, {"recorded", prop("array", {})}, {"text", prop("string", {})}},
                                        {"posted", "recorded", "text"});
    summary.handler = [&sessions, assist](const QJsonObject &a, ToolContext, ToolReply reply) {
        QStringList items;
        for (const auto &v : a.value("done").toArray()) {
            if (!v.isString() || v.toString().trimmed().isEmpty()) { reply(failure("done items must be non-empty strings")); return; }
            if (v.toString().size() > DoneItemLimit) { reply(failure("each done item is at most 500 characters")); return; }
            items << v.toString();
        }
        if (items.size() > DoneLimit) { reply(failure("done has at most 40 items")); return; }
        const QString notes = a.value("notes").toString();
        if (notes.size() > NotesLimit) { reply(failure("notes is longer than 4000 characters")); return; }
        FixLedger ledger(issueLedgerPath(sessions));
        auto *chat = assist ? assist->chat() : nullptr;
        const auto recorded = Assist::recordedSince(ledger, issueSession(sessions), chat ? chat->ledgerMark : QHash<QString, int>{});
        const QString text = Assist::summaryMarkdown(items, notes, recorded);
        QJsonArray ids;
        for (const auto &e : recorded) ids.append(e.id);
        if (chat) {
            chat->postSummary(text);
            chat->ledgerMark = Assist::markLedger(ledger);
        }
        reply({{{"posted", chat != nullptr}, {"recorded", ids}, {"text", text}},
               QString("Summary %1; %2 recorded for fixing").arg(chat ? "posted to the chat" : "not posted (no GUI chat)").arg(ids.size()),
               {}, false});
    };
    tools.add(summary);
}
}
