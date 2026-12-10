#include "tools_assist.h"
#include "assisthost.h"
#include "schema.h"
#include "assist/chatqueue.h"
#include <cmath>

// D-258 Task 12: the agent reads the visible interface and the help catalog,
// points with the agent overlay and reads the local manual (plan section 5).
// None of these tools changes the model, the design or a file. Task 13 adds
// chat_wait and chat_reply over the host's chat queue (plan section 4.3).
namespace Mcp {
namespace {
const QString NoGui = "requires an attached GUI session";
ToolResult failure(const QString &why) { return {{{"error", why}}, why, {}, true}; }
constexpr int SnapshotLimit = 200, DescribeLimit = 50, HighlightLimit = 20, ManualLimit = 4000;
constexpr int DelayLimit = 600000, TitleLimit = 80, TextLimit = 600, ChatWaitLimit = 20, ChatWaitDefault = 15;

QJsonObject stringArray(const QString &description)
{
    auto p = prop("array", description);
    p["items"] = QJsonObject{{"type", "string"}};
    return p;
}

QJsonObject afterProp()
{
    return prop("integer", "Clear the overlay after this many milliseconds (0 to 600000, default 0: stay)");
}

// The ids as strings, or an error naming the problem.
QStringList ids(const QJsonValue &value, int limit, QString *why)
{
    QStringList out;
    for (const auto &v : value.toArray()) {
        if (!v.isString() || v.toString().trimmed().isEmpty()) { *why = "ids must be non-empty strings"; return {}; }
        if (!out.contains(v.toString())) out << v.toString();
    }
    if (out.isEmpty()) *why = "ids is empty";
    else if (out.size() > limit) *why = QString("at most %1 ids").arg(limit);
    return out;
}

bool delay(const QJsonObject &a, int *ms, QString *why)
{
    const double v = a.value("after_ms").toDouble(0);
    if (v < 0 || v > DelayLimit) { *why = "after_ms must be 0 to 600000"; return false; }
    *ms = int(v);
    return true;
}

QString unknownText(const QJsonObject &r)
{
    QStringList names;
    for (const auto &v : r.value("unknown").toArray()) names << v.toString();
    return "unknown target: " + names.join(", ") + "; use ids from ui_snapshot";
}

void add(ToolRegistry &tools, ToolSpec spec, AssistHost *host, const ToolHandler &handler)
{
    spec.title = spec.title.isEmpty() ? spec.name : spec.title;
    spec.toolset = "assist";
    spec.handler = host ? handler : ToolHandler([](const QJsonObject &, ToolContext, ToolReply reply) { reply(failure(NoGui)); });
    tools.add(spec);
}
}

void registerAssistTools(ToolRegistry &tools, AssistHost *host)
{
    ToolSpec snapshot;
    snapshot.name = "ui_snapshot";
    snapshot.description = "Visible controls of the current workspace with catalog id, label, enabled state and reason, value and "
                           "screen region. Use the ids with ui_describe, ui_highlight and ui_callout.";
    snapshot.readOnly = snapshot.idempotent = true;
    snapshot.inputSchema = objectSchema({{"limit", prop("integer", "At most this many controls (1 to 200, default 200)")}}, {});
    snapshot.outputSchema = objectSchema({{"workspace", prop("string", {})}, {"controls", prop("array", {})},
                                          {"truncated", prop("boolean", {})}}, {"workspace", "controls", "truncated"});
    add(tools, snapshot, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        const double limit = a.value("limit").toDouble(SnapshotLimit);
        if (limit < 1 || limit > SnapshotLimit) { reply(failure("limit must be 1 to 200")); return; }
        const QJsonObject r = host->snapshot(int(limit));
        const int n = r.value("controls").toArray().size();
        reply({r, QString("%1 visible controls in %2%3").arg(n).arg(r.value("workspace").toString(),
                                                               r.value("truncated").toBool() ? " (truncated)" : ""), {}, false});
    });

    ToolSpec describe;
    describe.name = "ui_describe";
    describe.description = "Help catalog entries for control ids: what, how, when, inputs, command, effects, undo, manual, "
                           "and where the control is now. Read this before you explain or press a control.";
    describe.readOnly = describe.idempotent = true;
    describe.inputSchema = objectSchema({{"ids", stringArray("Catalog ids, at most 50")}}, {"ids"});
    describe.outputSchema = objectSchema({{"entries", prop("array", {})}, {"unknown", prop("array", {})}}, {"entries", "unknown"});
    add(tools, describe, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        QString why;
        const QStringList list = ids(a.value("ids"), DescribeLimit, &why);
        if (!why.isEmpty()) { reply(failure(why)); return; }
        const QJsonObject r = host->describe(list);
        const int unknown = r.value("unknown").toArray().size();
        reply({r, QString("%1 entries%2").arg(r.value("entries").toArray().size())
                      .arg(unknown ? QString(", %1 unknown").arg(unknown) : QString()), {}, false});
    });

    ToolSpec highlight;
    highlight.name = "ui_highlight";
    highlight.description = "Ring controls in the agent overlay, replacing earlier rings; callouts stay. Ids are catalog ids or "
                            "evolve.inspector:KEY, editor.range:FROM-TO and design.feature:NAME.";
    highlight.idempotent = true;
    highlight.inputSchema = objectSchema({{"ids", stringArray("Targets, at most 20")},
                                          {"numbered", prop("boolean", "Number the markers 1, 2, ... in the order given")},
                                          {"after_ms", afterProp()}}, {"ids"});
    highlight.outputSchema = objectSchema({{"targets", prop("array", {})}}, {"targets"});
    add(tools, highlight, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        QString why;
        int ms = 0;
        const QStringList list = ids(a.value("ids"), HighlightLimit, &why);
        if (!why.isEmpty() || !delay(a, &ms, &why)) { reply(failure(why)); return; }
        const QJsonObject r = host->highlight(list, a.value("numbered").toBool(), ms);
        if (r.contains("unknown")) { reply({r, unknownText(r), {}, true}); return; }
        int hidden = 0;
        for (const auto &t : r.value("targets").toArray())
            if (!t.toObject().value("visible").toBool()) ++hidden;
        reply({r, QString("Highlighted %1 targets%2").arg(list.size())
                      .arg(hidden ? QString("; %1 not visible, see where").arg(hidden) : QString()), {}, false});
    });

    ToolSpec callout;
    callout.name = "ui_callout";
    callout.description = "Show a numbered note beside a control in the agent overlay, replacing an earlier note on the same "
                          "target. Ids are as for ui_highlight.";
    callout.idempotent = true;
    callout.inputSchema = objectSchema({{"id", prop("string", "Target")},
                                        {"text", prop("string", "Note text, at most 600 characters")},
                                        {"title", prop("string", "Note title, at most 80 characters (default: the control's title)")},
                                        {"placement", enumProp({"auto", "right", "left", "above", "below"}, "Side of the target (default auto)")},
                                        {"after_ms", afterProp()}}, {"id", "text"});
    callout.outputSchema = objectSchema({{"id", prop("string", {})}, {"number", prop("integer", {})},
                                         {"visible", prop("boolean", {})}, {"where", prop("string", {})}}, {"id", "number", "visible", "where"});
    add(tools, callout, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        QString why;
        int ms = 0;
        const QString id = a.value("id").toString().trimmed(), text = a.value("text").toString();
        const QString title = a.value("title").toString();
        if (id.isEmpty()) { reply(failure("id is empty")); return; }
        if (text.trimmed().isEmpty() || text.size() > TextLimit) { reply(failure("text must be 1 to 600 characters")); return; }
        if (title.size() > TitleLimit) { reply(failure("title is longer than 80 characters")); return; }
        if (!delay(a, &ms, &why)) { reply(failure(why)); return; }
        const QJsonObject r = host->callout(id, title, text, a.value("placement").toString("auto"), ms);
        if (r.contains("unknown")) { reply({r, unknownText(r), {}, true}); return; }
        reply({r, QString("Callout %1 on %2%3").arg(r.value("number").toInt()).arg(id,
                      r.value("visible").toBool() ? QString() : "; not visible, in " + r.value("where").toString()), {}, false});
    });

    ToolSpec clear;
    clear.name = "ui_clear";
    clear.description = "Remove every agent overlay ring and callout, now or after after_ms.";
    clear.idempotent = true;
    clear.inputSchema = objectSchema({{"after_ms", afterProp()}}, {});
    clear.outputSchema = objectSchema({{"cleared", prop("boolean", {})}, {"after_ms", prop("integer", {})}}, {"cleared", "after_ms"});
    add(tools, clear, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        QString why;
        int ms = 0;
        if (!delay(a, &ms, &why)) { reply(failure(why)); return; }
        host->clear(ms);
        reply({{{"cleared", ms == 0}, {"after_ms", ms}}, ms ? QString("Overlay clears in %1 ms").arg(ms) : QString("Overlay cleared"), {}, false});
    });

    ToolSpec manual;
    manual.name = "manual_lookup";
    manual.description = "The local Surface Evolver manual section for a keyword, command or file.htm#anchor, as plain text "
                         "of at most 4000 characters.";
    manual.readOnly = manual.idempotent = true;
    manual.inputSchema = objectSchema({{"query", prop("string", "Keyword, command, or page#anchor such as elements.htm#facet area")}}, {"query"});
    manual.outputSchema = objectSchema({{"file", prop("string", {})}, {"anchor", prop("string", {})}, {"title", prop("string", {})},
                                        {"text", prop("string", {})}, {"truncated", prop("boolean", {})}, {"uri", prop("string", {})}},
                                       {"file", "anchor", "title", "text", "truncated", "uri"});
    add(tools, manual, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        const QString query = a.value("query").toString().trimmed();
        if (query.isEmpty() || query.size() > 200) { reply(failure("query must be 1 to 200 characters")); return; }
        QJsonObject r = host->manual(query, ManualLimit);
        if (r.value("file").toString().isEmpty()) { reply(failure("no manual section for \"" + query + "\"")); return; }
        r["uri"] = "evolver://manual/" + r.value("file").toString();
        reply({r, QString("%1#%2: %3 characters%4").arg(r.value("file").toString(), r.value("anchor").toString())
                      .arg(r.value("text").toString().size()).arg(r.value("truncated").toBool() ? " (truncated)" : ""), {}, false});
    });
    ToolSpec wait;
    wait.name = "chat_wait";
    wait.description = "Wait up to wait_s seconds for the user's next chat message, with its context and consent level; "
                       "returns idle:true when none arrives. Call it again after each reply to keep listening.";
    wait.readOnly = true;
    wait.inputSchema = objectSchema({{"wait_s", prop("number", "Seconds to wait, 0 to 20 (default 15)")}}, {});
    wait.outputSchema = objectSchema({{"idle", prop("boolean", {})}, {"id", prop("string", {})}, {"text", prop("string", {})},
                                      {"time", prop("string", {})}, {"context", prop("object", {})},
                                      {"consent", enumProp({"explain", "ask", "edit"}, {})}, {"unread", prop("integer", {})}},
                                     {"idle"});
    add(tools, wait, host, [host](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        auto *chat = host->chat();
        if (!chat) { reply(failure(NoGui)); return; }
        const double seconds = a.value("wait_s").toDouble(ChatWaitDefault);
        if (!std::isfinite(seconds) || seconds < 0 || seconds > ChatWaitLimit) { reply(failure("wait_s must be 0 to 20")); return; }
        chat->wait(int(seconds * 1000), ctx.cancelled, [chat, reply](std::optional<Assist::ChatMessage> m) {
            if (!m) { reply({{{"idle", true}}, "No chat message; call chat_wait again to keep listening", {}, false}); return; }
            QJsonObject r = m->toJson();
            r.remove("author");
            r["idle"] = false;
            r["unread"] = chat->unread();
            reply({r, QString("Message %1 from the user (%2 characters, consent %3)%4").arg(m->id).arg(m->text.size())
                          .arg(r.value("consent").toString(), chat->unread() ? QString("; %1 more unread").arg(chat->unread()) : QString()),
                   {}, false});
        });
    });

    ToolSpec chatReply;
    chatReply.name = "chat_reply";
    chatReply.description = "Post markdown to the user's chat; [label](evolver-target:ID) links highlight a control and "
                            "[label](evolver-line:FILE:LINE) links open the Editor. Pass the returned reply_id with final:false parts to stream one bubble.";
    chatReply.inputSchema = objectSchema({{"text", prop("string", "Markdown, at most 16000 characters")},
                                          {"reply_id", prop("string", "Continue this open reply; omit to start a new one")},
                                          {"final", prop("boolean", "This part ends the reply (default true)")}}, {"text"});
    chatReply.outputSchema = objectSchema({{"reply_id", prop("string", {})}, {"final", prop("boolean", {})},
                                           {"listening", prop("boolean", {})}}, {"reply_id", "final", "listening"});
    add(tools, chatReply, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        auto *chat = host->chat();
        if (!chat) { reply(failure(NoGui)); return; }
        QString why;
        const bool final = a.value("final").toBool(true);
        const QString id = chat->postAgent(a.value("text").toString(), a.value("reply_id").toString(), final, &why);
        if (id.isEmpty()) { reply(failure(why)); return; }
        reply({{{"reply_id", id}, {"final", final}, {"listening", chat->agentListening()}},
               QString("Reply %1 %2").arg(id, final ? "posted" : "open; send more parts with this reply_id"), {}, false});
    });

    // D-258 Task 17: tutorial feedback (plan section 4.6).
    ToolSpec lesson;
    lesson.name = "tutorial_state";
    lesson.description = "The running lesson and its current step: kind, target, attempts, last outcome, checkpoints, the "
                         "quiz prompt and options (never the answer) and the author's agent_hints, which you should prefer. "
                         "Guide the learner; never complete the step for them.";
    lesson.readOnly = lesson.idempotent = true;
    lesson.inputSchema = objectSchema({}, {});
    lesson.outputSchema = objectSchema({{"active", prop("boolean", {})}, {"lesson", prop("object", {})}, {"state", prop("string", {})},
                                        {"steps", prop("integer", {})}, {"done", prop("integer", {})},
                                        {"reviewing", prop("boolean", {})}, {"step", prop("object", {})},
                                        {"checkpoints", prop("array", {})}}, {"active"});
    add(tools, lesson, host, [host](const QJsonObject &, ToolContext, ToolReply reply) {
        const QJsonObject r = host->tutorialState();
        if (!r.value("active").toBool()) { reply({r, "No lesson is running", {}, false}); return; }
        const QJsonObject step = r.value("step").toObject();
        reply({r, QString("%1, step %2 of %3 (%4): %5").arg(r.value("lesson").toObject().value("title").toString())
                      .arg(step.value("number").toInt()).arg(r.value("steps").toInt())
                      .arg(step.value("kind").toString(), step.value("title").toString()), {}, false});
    });

    ToolSpec note;
    note.name = "tutorial_note";
    note.description = "Record that you helped the learner on the current lesson step (kind help_used); the recap then "
                       "counts the step as done with help, as Show me does. Call it once you gave a real hint or answer.";
    note.idempotent = true;
    note.inputSchema = objectSchema({{"kind", enumProp({"help_used"}, "What happened")}}, {"kind"});
    note.outputSchema = objectSchema({{"recorded", prop("boolean", {})}, {"step", prop("string", {})}}, {"recorded", "step"});
    add(tools, note, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        QString why;
        if (!host->tutorialNote(a.value("kind").toString(), &why)) { reply(failure(why)); return; }
        const QString step = host->tutorialState().value("step").toObject().value("id").toString();
        reply({{{"recorded", true}, {"step", step}}, "Step " + step + " marked with help", {}, false});
    });
}
}
