#include "tools_assist.h"
#include "assisthost.h"
#include "schema.h"
#include "assist/chatqueue.h"
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QTimer>
#include <QUrl>
#include <QFileInfo>
#include <QFile>
#include <cmath>
#include <memory>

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
constexpr int EditorTextLimit = 60000, EditorTextDefault = 20000, OutlineLimit = 400, MarkLimit = 9;
constexpr int ProposeWaitLimit = 20, ProposeWaitDefault = 20, ReplacementLimit = 20000, ReasonLimit = 600;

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
                                          {"truncated", prop("boolean", {})},
                                          {"open_window", prop("object", "A modal dialog or popup that takes the input, with its buttons")}},
                                         {"workspace", "controls", "truncated"});
    add(tools, snapshot, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        const double limit = a.value("limit").toDouble(SnapshotLimit);
        if (limit < 1 || limit > SnapshotLimit) { reply(failure("limit must be 1 to 200")); return; }
        const QJsonObject r = host->snapshot(int(limit));
        const int n = r.value("controls").toArray().size();
        const QString open = r.value("open_window").toObject().value("object_path").toString();
        reply({r, QString("%1 visible controls in %2%3%4").arg(n).arg(r.value("workspace").toString(),
                                                                 r.value("truncated").toBool() ? " (truncated)" : "",
                                                                 open.isEmpty() ? QString() : "; " + open + " is open"), {}, false});
    });

    ToolSpec inventory;
    inventory.name="ui_inventory";
    inventory.description="Inventory visible controls by object path, including uncatalogued widgets. "
                          "In test mode, optionally record missing catalog entries.";
    inventory.readOnly=true;
    inventory.inputSchema=objectSchema({
        {"offset",prop("integer","Start row, default 0")},
        {"limit",prop("integer","Rows in one reply (1 to 200, default 200)")},
        {"record_missing",prop("boolean","Record uncatalogued controls in the test ledger")}}, {});
    inventory.outputSchema=objectSchema({{"controls",prop("array",{})},{"total",prop("integer",{})},
        {"next_offset",prop("integer",{})},{"overflow_file",prop("string",{})},{"recorded",prop("integer",{})}},
        {"controls","total"});
    add(tools,inventory,host,[host](const QJsonObject &a,ToolContext,ToolReply reply) {
        const double offset=a.value("offset").toDouble(), limit=a.value("limit").toDouble(200);
        const bool record=a.value("record_missing").toBool();
        if (offset<0 || offset>1000000 || limit<1 || limit>200 || std::floor(offset)!=offset || std::floor(limit)!=limit) {
            reply(failure("offset must be 0 to 1000000 and limit must be 1 to 200")); return;
        }
        if (record && !host->testMode()) { reply(failure("record_missing requires test mode")); return; }
        const auto r=host->inventory(int(offset),int(limit),record);
        if (r.contains("error")) { reply(failure(r.value("error").toString())); return; }
        QJsonArray links;
        const auto file=r.value("overflow_file").toString();
        if (!file.isEmpty()) links.append(QJsonObject{{"type","resource_link"},{"uri",QUrl::fromLocalFile(file).toString()},
            {"name",QFileInfo(file).fileName()},{"mimeType","application/json"}});
        reply({r,QString("%1 of %2 visible controls").arg(r.value("controls").toArray().size())
                .arg(r.value("total").toInt()),links,false});
    });

    ToolSpec capture;
    capture.name="ui_capture";
    capture.description="Capture a test window, dock or control as a bounded PNG. Optionally inspect layout and contrast.";
    capture.readOnly=true;
    capture.inputSchema=objectSchema({{"target",prop("string","window, a dock id, catalog id or inventory path")},
        {"theme",enumProp({"current","light","dark"},"Defaults to current")},
        {"checks",prop("boolean","Run layout checks, default true")},{"inline",prop("boolean","Include an inline PNG")}},{"target"});
    capture.outputSchema=objectSchema({{"path",prop("string",{})},{"device_pixel_ratio",prop("number",{})},
        {"width",prop("integer",{})},{"height",prop("integer",{})},{"findings",prop("array",{})}},
        {"path","device_pixel_ratio","width","height","findings"});
    add(tools,capture,host,[host](const QJsonObject &a,ToolContext,ToolReply reply) {
        if (!host->testMode()) { reply(failure("ui_capture requires test mode")); return; }
        const auto target=a.value("target").toString().trimmed(), theme=a.value("theme").toString("current");
        if (target.isEmpty() || !QStringList{"current","light","dark"}.contains(theme)) {
            reply(failure("capture needs a target and theme current, light or dark")); return;
        }
        const auto result=host->capture(target,theme,a.value("checks").toBool(true));
        if (result.contains("error")) { reply(failure(result.value("error").toString())); return; }
        const auto path=result.value("path").toString();
        QJsonArray content{QJsonObject{{"type","resource_link"},{"uri",QUrl::fromLocalFile(path).toString()},
                                      {"name",QFileInfo(path).fileName()},{"mimeType","image/png"}}};
        if (a.value("inline").toBool()) {
            QFile png(path);
            if (!png.open(QIODevice::ReadOnly)) { reply(failure("Cannot read captured PNG")); return; }
            content.append(QJsonObject{{"type","image"},{"mimeType","image/png"},
                                       {"data",QString::fromLatin1(png.readAll().toBase64())}});
        }
        reply({result,QString("Captured %1 with %2 findings").arg(target).arg(result.value("findings").toArray().size()),content,false});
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
    clear.description = "Remove every agent overlay ring and callout and the Editor's agent marks, now or after after_ms.";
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
    manual.description = "The section of the local manual or the desktop user guide for a keyword, a command or the manual link of a "
                         "control (ui_describe), as plain text of at most 4000 characters.";
    manual.readOnly = manual.idempotent = true;
    manual.inputSchema = objectSchema({{"query", prop("string", "Keyword, command, or page#anchor such as elements.htm#facet area or ../gui/user-guide.html#stl-export")}}, {"query"});
    manual.outputSchema = objectSchema({{"file", prop("string", {})}, {"anchor", prop("string", {})}, {"title", prop("string", {})},
                                        {"text", prop("string", {})}, {"truncated", prop("boolean", {})}, {"uri", prop("string", {})}},
                                       {"file", "anchor", "title", "text", "truncated"});
    add(tools, manual, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        const QString query = a.value("query").toString().trimmed();
        if (query.isEmpty() || query.size() > 200) { reply(failure("query must be 1 to 200 characters")); return; }
        QJsonObject r = host->manual(query, ManualLimit);
        if (r.value("file").toString().isEmpty()) { reply(failure("no manual section for \"" + query + "\"")); return; }
        // The user guide is outside doc/ and has no resource address.
        if (!r.value("file").toString().contains('/')) r["uri"] = "evolver://manual/" + r.value("file").toString();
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
                         "Guide the learner; never complete the step for them. offer is the tutorial you offered: offered, started or finished.";
    lesson.readOnly = lesson.idempotent = true;
    lesson.inputSchema = objectSchema({}, {});
    lesson.outputSchema = objectSchema({{"active", prop("boolean", {})}, {"lesson", prop("object", {})}, {"state", prop("string", {})},
                                        {"steps", prop("integer", {})}, {"done", prop("integer", {})},
                                        {"reviewing", prop("boolean", {})}, {"step", prop("object", {})},
                                        {"checkpoints", prop("array", {})}, {"offer", prop("object", "id, lesson, title, state, step, saved")}}, {"active"});
    add(tools, lesson, host, [host](const QJsonObject &, ToolContext, ToolReply reply) {
        const QJsonObject r = host->tutorialState();
        if (!r.value("active").toBool()) {
            const QJsonObject offer = r.value("offer").toObject();
            reply({r, "No lesson is running" + (offer.isEmpty() ? QString() : "; " + offer.value("id").toString() + " is "
                                                                                 + offer.value("state").toString()), {}, false});
            return;
        }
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

    // D-258 Task 18: Editor help (plan section 4.5). Lines are 1-based; path
    // names an open document (default: the current one).
    const auto pathProp = prop("string", "Open Editor document: path or file name (default: the current document)");
    ToolSpec get;
    get.name = "editor_get";
    get.description = "Text of an open Editor document (whole or lines from..to), with path, unsaved flag, selection, caret "
                      "and the open documents. Long text is cut at a line end; continue from next_from.";
    get.readOnly = get.idempotent = true;
    get.inputSchema = objectSchema({{"path", pathProp}, {"from", prop("integer", "First line (default 1)")},
                                    {"to", prop("integer", "Last line (default: the last)")},
                                    {"limit", prop("integer", "At most this many characters (1 to 60000, default 20000)")}}, {});
    get.outputSchema = objectSchema({{"path", prop("string", {})}, {"name", prop("string", {})}, {"unsaved", prop("boolean", {})},
                                     {"lines", prop("integer", {})}, {"from", prop("integer", {})}, {"to", prop("integer", {})},
                                     {"text", prop("string", {})}, {"truncated", prop("boolean", {})},
                                     {"selection", prop("object", {})}, {"caret", prop("object", {})},
                                     {"documents", prop("array", {})}},
                                    {"path", "name", "unsaved", "lines", "from", "to", "text", "truncated", "caret", "documents"});
    add(tools, get, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        const double from = a.value("from").toDouble(1), to = a.value("to").toDouble(0);
        const double limit = a.value("limit").toDouble(EditorTextDefault);
        if (from < 1 || to < 0 || (to > 0 && to < from)) { reply(failure("from must be at least 1 and to at least from")); return; }
        if (limit < 1 || limit > EditorTextLimit) { reply(failure("limit must be 1 to 60000")); return; }
        const QJsonObject r = host->editorGet(a.value("path").toString().trimmed(), int(from), int(to), int(limit));
        if (r.contains("error")) { reply(failure(r.value("error").toString())); return; }
        reply({r, QString("%1, lines %2-%3 of %4%5%6").arg(r.value("name").toString()).arg(r.value("from").toInt())
                      .arg(r.value("to").toInt()).arg(r.value("lines").toInt())
                      .arg(r.value("unsaved").toBool() ? ", unsaved" : "")
                      .arg(r.value("truncated").toBool() ? QString("; truncated, next_from %1").arg(r.value("next_from").toInt()) : QString()),
               {}, false});
    });

    ToolSpec outline;
    outline.name = "editor_outline";
    outline.description = "Outline of an open Editor document as the Outline panel shows it: declarations, element sections "
                          "with counts and errors, then read and its procedures, each with its line range.";
    outline.readOnly = outline.idempotent = true;
    outline.inputSchema = objectSchema({{"path", pathProp}, {"depth", prop("integer", "Levels to return (1 to 4, default 2)")}}, {});
    outline.outputSchema = objectSchema({{"path", prop("string", {})}, {"name", prop("string", {})}, {"shape", prop("string", {})},
                                         {"nodes", prop("array", {})}, {"truncated", prop("boolean", {})}},
                                        {"path", "name", "shape", "nodes", "truncated"});
    add(tools, outline, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        const double depth = a.value("depth").toDouble(2);
        if (depth < 1 || depth > 4) { reply(failure("depth must be 1 to 4")); return; }
        const QJsonObject r = host->editorOutline(a.value("path").toString().trimmed(), int(depth), OutlineLimit);
        if (r.contains("error")) { reply(failure(r.value("error").toString())); return; }
        reply({r, QString("%1 (%2): %3 top-level nodes%4").arg(r.value("name").toString(), r.value("shape").toString())
                      .arg(r.value("nodes").toArray().size()).arg(r.value("truncated").toBool() ? ", truncated" : ""), {}, false});
    });

    ToolSpec mark;
    mark.name = "editor_mark";
    mark.description = "Mark line ranges of an open Editor document with numbered agent tags (1 to 9) whose label shows on "
                       "hover, replacing the document's earlier marks; an empty marks array clears them. Changes no text.";
    mark.idempotent = true;
    auto marksProp = prop("array", "At most 9 marks {from, to, label}; to defaults to from, label at most 80 characters");
    marksProp["items"] = objectSchema({{"from", prop("integer", {})}, {"to", prop("integer", {})}, {"label", prop("string", {})}},
                                      {"from", "label"});
    mark.inputSchema = objectSchema({{"path", pathProp}, {"marks", marksProp}}, {"marks"});
    mark.outputSchema = objectSchema({{"path", prop("string", {})}, {"name", prop("string", {})}, {"marks", prop("array", {})}},
                                     {"path", "name", "marks"});
    add(tools, mark, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        const QJsonArray marks = a.value("marks").toArray();
        if (!a.value("marks").isArray() || marks.size() > MarkLimit) { reply(failure("marks must be an array of at most 9")); return; }
        for (const auto &v : marks) {
            const QJsonObject m = v.toObject();
            const double from = m.value("from").toDouble(0), to = m.value("to").toDouble(from);
            const QString label = m.value("label").toString();
            if (from < 1 || to < from) { reply(failure("each mark needs from at least 1 and to at least from")); return; }
            if (label.trimmed().isEmpty() || label.size() > TitleLimit) { reply(failure("each label must be 1 to 80 characters")); return; }
        }
        const QJsonObject r = host->editorMark(a.value("path").toString().trimmed(), marks);
        if (r.contains("error")) { reply(failure(r.value("error").toString())); return; }
        reply({r, marks.isEmpty() ? "Agent marks cleared in " + r.value("name").toString()
                                  : QString("%1 marks in %2").arg(marks.size()).arg(r.value("name").toString()), {}, false});
    });

    ToolSpec reveal;
    reveal.name = "editor_reveal";
    reveal.description = "Show the Editor and scroll a line of a document into view with a ring, opening the file if needed. "
                         "The caret and focus stay where the user left them.";
    reveal.idempotent = true;
    reveal.inputSchema = objectSchema({{"path", prop("string", "Document path or open file name (default: the current document)")},
                                       {"line", prop("integer", "Line")}, {"column", prop("integer", "Column (default 1)")}}, {"line"});
    reveal.outputSchema = objectSchema({{"path", prop("string", {})}, {"name", prop("string", {})}, {"line", prop("integer", {})},
                                        {"column", prop("integer", {})}, {"visible", prop("boolean", {})}},
                                       {"path", "name", "line", "column", "visible"});
    add(tools, reveal, host, [host](const QJsonObject &a, ToolContext, ToolReply reply) {
        const double line = a.value("line").toDouble(0), column = a.value("column").toDouble(1);
        if (line < 1 || column < 1) { reply(failure("line and column must be at least 1")); return; }
        const QJsonObject r = host->editorReveal(a.value("path").toString().trimmed(), int(line), int(column));
        if (r.contains("error")) { reply(failure(r.value("error").toString())); return; }
        reply({r, QString("%1 line %2 shown").arg(r.value("name").toString()).arg(int(line)), {}, false});
    });

    ToolSpec propose;
    propose.name = "editor_propose";
    propose.description = "Propose replacing lines from..to of an open Editor document as an inline diff with Accept and Reject; "
                          "text changes only when the user accepts (one undo step, then Check). Waits up to wait_s for the choice; "
                          "poll a pending one with proposal_id alone.";
    propose.inputSchema = objectSchema({{"path", pathProp}, {"from", prop("integer", "First line to replace")},
                                        {"to", prop("integer", "Last line to replace (default from)")},
                                        {"replacement", prop("string", "New text for those lines, at most 20000 characters")},
                                        {"reason", prop("string", "Why, shown above the diff, at most 600 characters")},
                                        {"proposal_id", prop("string", "Poll this earlier proposal instead of making one")},
                                        {"wait_s", prop("number", "Seconds to wait for the choice, 0 to 20 (default 20)")}}, {});
    propose.outputSchema = objectSchema({{"proposal_id", prop("string", {})},
                                         {"choice", enumProp({"pending", "accepted", "rejected", "withdrawn"}, {})},
                                         {"path", prop("string", {})}, {"from", prop("integer", {})}, {"to", prop("integer", {})},
                                         {"check", prop("object", "After Accept: {running, problems, errors} of the Editor's Check")}},
                                        {"proposal_id", "choice"});
    add(tools, propose, host, [host](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        const double seconds = a.value("wait_s").toDouble(ProposeWaitDefault);
        if (!std::isfinite(seconds) || seconds < 0 || seconds > ProposeWaitLimit) { reply(failure("wait_s must be 0 to 20")); return; }
        QString id = a.value("proposal_id").toString().trimmed();
        if (id.isEmpty()) {
            const double from = a.value("from").toDouble(0), to = a.value("to").toDouble(from);
            const QString replacement = a.value("replacement").toString(), reason = a.value("reason").toString().trimmed();
            if (from < 1 || to < from) { reply(failure("from must be at least 1 and to at least from")); return; }
            if (!a.value("replacement").isString() || replacement.size() > ReplacementLimit) {
                reply(failure("replacement must be text of at most 20000 characters"));
                return;
            }
            if (reason.size() > ReasonLimit) { reply(failure("reason must be at most 600 characters")); return; }
            const QJsonObject r = host->editorPropose(a.value("path").toString().trimmed(), int(from), int(to), replacement, reason);
            if (r.contains("error")) { reply(failure(r.value("error").toString())); return; }
            id = r.value("proposal_id").toString();
        }
        // Poll the choice, then the Check that Accept starts, until wait_s ends.
        auto clock = std::make_shared<QElapsedTimer>();
        clock->start();
        auto *timer = new QTimer;
        timer->setInterval(100);
        auto finish = [host, id, reply, clock, timer, ms = qint64(seconds * 1000), cancelled = ctx.cancelled](bool force) {
            QJsonObject r = host->editorProposal(id);
            if (r.contains("error")) { timer->stop(); timer->deleteLater(); reply(failure(r.value("error").toString())); return true; }
            const QString choice = r.value("choice").toString();
            const bool settled = choice != "pending" && !r.value("check").toObject().value("running").toBool();
            if (!settled && !force && clock->elapsed() < ms && !cancelled()) return false;
            timer->stop(); timer->deleteLater();
            QString text = QString("Proposal %1: %2").arg(id, choice);
            if (choice == "pending") text += "; call editor_propose with proposal_id to keep waiting";
            const QJsonObject check = r.value("check").toObject();
            if (!check.isEmpty())
                text += check.value("running").toBool() ? QString("; Check still running")
                                                        : QString("; Check: %1 problems, %2 errors").arg(check.value("problems").toInt())
                                                              .arg(check.value("errors").toInt());
            reply({r, text, {}, false});
            return true;
        };
        if (finish(seconds == 0)) return;
        QObject::connect(timer, &QTimer::timeout, timer, [finish] { finish(false); });
        timer->start();
    });

    // D-258 Task 20: plan cards (plan section 4.4).
    ToolSpec plan;
    plan.name = "ui_plan_propose";
    plan.description = "Show a plan card in the user's chat with numbered steps, each with the tool you will call and its resolved "
                       "command; returns approved, edited (the user's text) or cancelled. Waits up to wait_s for the choice; "
                       "poll a pending one with plan_id alone.";
    auto stepProp = prop("array", "1 to 20 steps: {text, tool, args}. Supply all arguments except plan_id. Each step runs once.");
    stepProp["items"] = objectSchema({{"text", prop("string", "What the step does, at most 300 characters")},
                                      {"tool", prop("string", "The tool you will call for it, such as ui_act")},
                                      {"command", prop("string", "Optional note. The approved call comes from args")},
                                      {"args", prop("object", "Arguments that call must have")}}, {"text", "tool"});
    plan.inputSchema = objectSchema({{"title", prop("string", "At most 80 characters")}, {"steps", stepProp},
                                     {"plan_id", prop("string", "Poll this earlier plan instead of proposing one")},
                                     {"wait_s", prop("number", "Seconds to wait for the choice, 0 to 20 (default 20)")}}, {});
    plan.outputSchema = objectSchema({{"plan_id", prop("string", {})},
                                      {"choice", enumProp({"pending", "approved", "edited", "cancelled"}, {})},
                                      {"text", prop("string", "The user's edited plan, or why Evolver cancelled it")},
                                      {"pending", prop("boolean", "No choice yet; poll with plan_id")}},
                                     {"plan_id", "choice"});
    add(tools, plan, host, [host](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        auto *chat = host->chat();
        if (!chat) { reply(failure(NoGui)); return; }
        const double seconds = a.value("wait_s").toDouble(ProposeWaitDefault);
        if (!std::isfinite(seconds) || seconds < 0 || seconds > ProposeWaitLimit) { reply(failure("wait_s must be 0 to 20")); return; }
        auto &book = chat->plans;
        QString id = a.value("plan_id").toString().trimmed();
        if (id.isEmpty()) {
            if (book.level && book.level() == "explain") {
                reply(failure("The user set Agent may to Only explain, so no plan can run. Explain the change instead; "
                              "the user can change the level in the Agent dock."));
                return;
            }
            QVector<Assist::PlanItem> items;
            QString why;
            if (!Assist::PlanBook::parse(a.value("steps").toArray(), &items, &why)) { reply(failure(why)); return; }
            id = book.propose(a.value("title").toString(), items, &why);
            if (id.isEmpty()) { reply(failure(why)); return; }
        } else if (!book.find(id)) {
            reply(failure("unknown plan_id " + id));
            return;
        }
        auto clock = std::make_shared<QElapsedTimer>();
        clock->start();
        auto *timer = new QTimer;
        timer->setInterval(100);
        auto finish = [chat, id, reply, clock, timer, ms = qint64(seconds * 1000), cancelled = ctx.cancelled](bool force) {
            const auto *p = chat->plans.find(id);
            if (!p) { timer->stop(); timer->deleteLater(); reply(failure("unknown plan_id " + id)); return true; }
            if (p->choice == "pending" && !force && clock->elapsed() < ms && !cancelled()) return false;
            timer->stop(); timer->deleteLater();
            QJsonObject r = p->toJson();
            QString text = QString("Plan %1: %2").arg(id, p->choice);
            if (p->choice == "pending") {
                r["pending"] = true;
                text += "; call ui_plan_propose with plan_id to keep waiting";
            } else if (p->choice == "edited") {
                text += "; the user's changes are in text: propose a new plan";
            } else if (p->choice == "approved") {
                text += "; pass plan_id to each step's call";
            } else if (!p->text.isEmpty()) {
                text += " (" + p->text + ")";
            }
            reply({r, text, {}, false});
            return true;
        };
        if (finish(seconds == 0)) return;
        QObject::connect(timer, &QTimer::timeout, timer, [finish] { finish(false); });
        timer->start();
    });

    // D-258 Task 21: driving (plan section 4.4).
    ToolSpec act;
    act.name = "ui_act";
    act.description = "Operate a visible control, or a command of the menu bar, after the agent pointer moves to it: trigger, set, toggle or select as its "
                      "catalog act says, go_to_workspace, or dismiss (test mode, real input: Escape to the open popup or modal); "
                      "at Ask pass the approved plan_id. A value that reads back wrong is an error: record it with issue_record.";
    act.inputSchema = objectSchema({{"target", prop("string", "A ui_snapshot id; for go_to_workspace evolve, design or editor")},
                                    {"object_path", prop("string", "A ui_inventory path (test mode with real input)")},
                                    {"action", enumProp({"trigger", "set", "toggle", "select", "go_to_workspace", "dismiss"}, {})},
                                    {"input", enumProp({"synthetic", "real"}, "Use Qt input events and hit testing (default synthetic)")},
                                    {"value", QJsonObject{{"description", "set: the new value; toggle: true or false (default: flip); "
                                                                          "select: an item's text (none for a radio button); trigger: an object of the action's inputs"}}},
                                    {"plan_id", prop("string", "The approved plan this step belongs to")}},
                                   {"action"});
    act.outputSchema = objectSchema({{"target", prop("string", {})}, {"action", prop("string", {})},
                                     {"value", QJsonObject{{"description", "The value read back after the operation"}}},
                                     {"where", prop("string", {})}, {"pointer", prop("boolean", "The agent pointer showed the step")},
                                     {"warning", prop("string", {})}, {"warnings", prop("array", {})}, {"effect", prop("object", {})},
                                     {"covered_by", prop("string", {})}, {"dismissed", prop("object", {})}},
                                    {"target", "action"});
    add(tools, act, host, [host](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        auto *chat = host->chat();
        if (!chat) { reply(failure(NoGui)); return; }
        const QString id = a.value("target").toString().trimmed(), path=a.value("object_path").toString().trimmed();
        const QString target=path.isEmpty() ? id : path, action=a.value("action").toString();
        if (action == "dismiss") {
            if (!id.isEmpty() || !path.isEmpty()) { reply(failure("dismiss takes no target or object_path")); return; }
            if (!host->testMode() || a.value("input") != "real") { reply(failure("dismiss requires test mode and real input")); return; }
        } else if (id.isEmpty()==path.isEmpty()) { reply(failure("pass exactly one of target and object_path")); return; }
        if (!path.isEmpty() && (!host->testMode() || a.value("input")!="real")) {
            reply(failure("object_path requires test mode and real input")); return;
        }
        if (a.contains("input") && a.value("input")!="synthetic" && a.value("input")!="real") {
            reply(failure("input must be synthetic or real")); return;
        }
        if (!QStringList{"trigger", "set", "toggle", "select", "go_to_workspace", "dismiss"}.contains(action)) {
            reply(failure("action must be trigger, set, toggle, select, go_to_workspace or dismiss"));
            return;
        }
        if (!ctx.admission->reserved) {
            const auto decision = chat->plans.gate.check("ui_act", a, a.value("plan_id").toString().trimmed());
            if (!decision.allowed) { reply(failure(decision.reason)); return; }
        }
        // D-246: during a lesson the agent never completes the step for the user.
        const QString guard = action == "go_to_workspace" || action == "dismiss" ? QString() : host->lessonGuard(target);
        if (!guard.isEmpty()) { reply(failure(guard)); return; }
        host->act(a, [reply, target, action](QJsonObject r) {
            if (r.contains("error")) {
                QString why = r.value("error").toString();
                if (why.contains("reads back")) why += ". Record this with issue_record.";
                if (const auto by = r.value("blocked_by").toObject(); !by.isEmpty())
                    why += ": " + by.value("object_path").toString() + " is open; operate it or dismiss it";
                reply({r, why, {}, true});
                return;
            }
            const QJsonValue v = r.value("value");
            reply({r, QString("%1 %2%3").arg(action, target,
                                              v.isUndefined() ? QString() : " = " + (v.isString() ? v.toString() : QString::fromUtf8(
                                                  QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact)).mid(1).chopped(1))),
                   {}, false});
        }, [ctx] {
            return !ctx.cancelled() && (!ctx.admission->current || ctx.admission->current());
        });
    });
}
}
