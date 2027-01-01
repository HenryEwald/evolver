// D-258 Task 12: the assist tools against the real agent overlay in a real
// window with the real engine. The tools are called through an in-process
// McpServer (JSON-RPC lines, as a relay client sends them); no OS input and
// no automation attach.
//
//   1. Without a GUI host every assist tool answers "requires an attached GUI
//      session".
//   2. ui_snapshot lists at most 200 exposed catalog controls of the current
//      workspace, each with a nine-region position; limit truncates; a
//      disabled control carries a reason.
//   3. ui_describe returns catalog entries with where they are; unknown ids
//      are listed.
//   4. ui_highlight draws numbered rings and tags on the targets; one target
//      is the primary ring; a target in another workspace resolves to where
//      it lives and draws nothing; an unknown id is refused and leaves the
//      overlay as it was.
//   5. ui_callout adds a note with the highlight's number; ui_clear clears
//      after after_ms and at once.
//   6. The dynamic forms evolve.inspector:KEY and editor.range:FROM-TO
//      resolve; a workspace switch clears the overlay.
//   7. manual_lookup returns a doc/*.htm section of at most 4000 characters.
//   8. Task 14: the Agent dock's Chat tab. Ask agent opens it with the
//      control as a chip; Send queues the message with its context;
//      chat_wait takes it; chat_reply parts stream into one bubble; a target
//      link rings the control; End chat clears the chat and leaves the
//      transcript (in the route's folder).
//   9. Task 18: editor_get reads lines, caret and open documents and pages
//      long text; editor_outline lists the outline; editor_mark tags lines
//      with numbered agent marks whose label shows on hover; editor_reveal
//      scrolls a line into view and leaves the caret; ui_clear removes marks.
//  10. Task 20: ui_plan_propose shows a plan card in the Chat tab; Edit plan
//      returns the user's text, Cancel cancels, Approve and watch stores the
//      steps in the consent gate; Only explain refuses; End chat hides it.
//  11. Task 21: ui_act switches the workspace, selects a tab and toggles the
//      grid after the agent pointer moves there and reads the value back; it
//      refuses an unknown tab, a wrong act, an unknown target, Ask without a
//      plan and Only explain; the OS cursor never moves.
#include "engine.h"
#include "shell.h"
#include "assist/agentdrive.h"
#include "assist/agentoverlay.h"
#include "assist/ghostpointer.h"
#include "assist/assisthostimpl.h"
#include "assist/chatqueue.h"
#include "help/controlhelp.h"
#include "help/helpfilter.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "mcp/assisthost.h"
#include "mcp/jsonrpc.h"
#include "mcp/mcpserver.h"
#include "mcp/tools_assist.h"
#include "tutorial/coach.h"
#include "verifycapture.h"
#include "verify_osinput.h"
#include <QApplication>
#include <QAbstractButton>
#include <QCursor>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QJsonArray>
#include <QDockWidget>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextStream>
#include <QToolButton>
#include <QToolTip>
#include <QWindow>
#include <QtTest/QTest>

namespace {
struct Lines : Mcp::Transport {
    QVector<QByteArray> lines;
    void send(const QByteArray &line) override { lines.append(line); }
};
} // namespace

int verifyAgentOverlay(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    int number = 0;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << ++number << ". " << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto note = [&](const QString &text) {
        log << "     " << text << '\n';
        log.flush();
    };
    auto wait = [&](auto condition, int limit = 30000) {
        QElapsedTimer t;
        t.start();
        while (!condition() && t.elapsed() < limit) QTest::qWait(20);
        return condition();
    };
    auto finish = [&] {
        log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
        log.flush();
        return passed ? 0 : 1;
    };

    check(wait([&] { return engine.ready && !engine.busy() && engine.haveState; }), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    Assist::AgentOverlay *overlay = shell.agentOverlay;
    check(overlay != nullptr, "Shell owns the agent overlay");
    if (!overlay) return finish();
    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(300);

    const QStringList names{"ui_snapshot", "ui_describe", "ui_highlight", "ui_callout", "ui_clear", "manual_lookup"};

    // 1. The headless host: no AssistHost.
    {
        Mcp::ToolRegistry headless;
        headless.setEnabledToolsets({"assist"});
        Mcp::registerAssistTools(headless, nullptr);
        bool all = true;
        for (const auto &name : names) {
            const auto *t = headless.find(name);
            Mcp::ToolResult r;
            if (t) t->handler({}, Mcp::ToolContext{}, [&](const Mcp::ToolResult &x) { r = x; });
            all &= t && r.isError && r.structured.value("error") == "requires an attached GUI session";
        }
        check(all, "without a GUI host each of the six tools answers \"requires an attached GUI session\"");
    }

    // The in-process server over the real GUI host.
    auto host = Assist::makeAssistHost(shell);
    Mcp::ToolRegistry tools;
    Mcp::ResourceRegistry resources;
    Mcp::PromptRegistry prompts;
    tools.setEnabledToolsets({"assist"});
    Mcp::registerAssistTools(tools, host.get());
    Lines lines;
    Mcp::McpServer server(tools, resources, prompts, lines);
    int id = 1;
    auto rpc = [&](const QString &method, const QJsonObject &params) {
        server.receive(Mcp::encodeRequest(id++, method, params));
        return lines.lines.isEmpty() ? QJsonObject() : Mcp::parseMessage(lines.lines.last()).result.toObject();
    };
    auto call = [&](const QString &name, const QJsonObject &args) {
        return rpc("tools/call", {{"name", name}, {"arguments", args}});
    };
    auto structured = [](const QJsonObject &r) { return Mcp::callResultData(r); };
    rpc("initialize", {{"protocolVersion", "2025-11-25"}, {"clientInfo", QJsonObject{{"name", "overlay-route"}, {"version", "1"}}}});
    QStringList listed;
    for (const auto &t : rpc("tools/list", {}).value("tools").toArray()) listed << t.toObject().value("name").toString();
    // Task 13 adds chat_wait and chat_reply; --verify-agent-chat checks them.
    // Task 17 adds tutorial_state and tutorial_note; --verify-tutorial-coach checks them.
    // Task 18 adds the Editor tools; section 9 checks them. Task 19 adds
    // editor_propose; --verify-editor-assist checks it. Task 20 adds
    // ui_plan_propose; section 10 checks it. Task 21 adds ui_act; section 11
    // checks it.
    auto expectedTools=names;
    expectedTools.insert(1,"ui_inventory");
    expectedTools.insert(2,"ui_capture");
    check(listed == expectedTools + QStringList{"chat_wait", "chat_reply", "tutorial_state", "tutorial_note",
                                        "editor_get", "editor_outline", "editor_mark", "editor_reveal", "editor_propose",
                                        "ui_plan_propose", "ui_act"},
          "tools/list has the assist tools: " + listed.join(", "));

    // 2. ui_snapshot.
    QElapsedTimer clock;
    clock.start();
    auto snap = call("ui_snapshot", {});
    const qint64 snapMs = clock.elapsed();
    const QJsonObject s = structured(snap);
    const QJsonArray controls = s.value("controls").toArray();
    note(QString("snapshot: %1 controls in %2 ms, truncated %3").arg(controls.size()).arg(snapMs).arg(s.value("truncated").toBool()));
    check(!snap.value("isError").toBool() && s.value("workspace") == "evolve" && controls.size() >= 10 && controls.size() <= 200,
          QString("ui_snapshot lists %1 Evolve controls (10 to 200)").arg(controls.size()));
    check(snapMs < 3000, QString("ui_snapshot answers in %1 ms (under 3000)").arg(snapMs));
    const QStringList regions{"top-left", "top-center", "top-right", "middle-left", "center", "middle-right",
                              "bottom-left", "bottom-center", "bottom-right"};
    bool fields = true, known = true, inWorkspace = true, reasons = true;
    int disabled = 0;
    QSet<QString> seenRegions, seenIds;
    QStringList visibleIds;
    for (const auto &v : controls) {
        const QJsonObject c = v.toObject();
        const QString cid = c.value("id").toString();
        fields &= !cid.isEmpty() && !c.value("label").toString().isEmpty() && c.value("enabled").isBool()
                  && regions.contains(c.value("region").toString()) && !seenIds.contains(cid);
        seenIds.insert(cid);
        seenRegions.insert(c.value("region").toString());
        const auto *e = Help::find(cid);
        known &= e && e->title == c.value("label").toString();
        inWorkspace &= e && (e->workspace == "evolve" || e->workspace == "global");
        if (!c.value("enabled").toBool()) {
            ++disabled;
            reasons &= !c.value("disabled_reason").toString().isEmpty();
        }
        if (e && overlay->resolve(cid).visible) visibleIds << cid;
    }
    check(fields, "each control has a unique id, label, enabled flag and one of the nine regions");
    check(known && inWorkspace, "each id is a catalog id of the Evolve or global workspace, labelled with its title");
    check(seenRegions.size() >= 3, QString("controls lie in %1 different regions").arg(seenRegions.size()));
    note(QString("%1 disabled controls").arg(disabled));
    check(reasons, "every disabled control carries a disabled_reason");
    check(visibleIds.size() == controls.size(), "every listed control resolves as visible");
    bool values = false;
    for (const auto &v : controls)
        if (v.toObject().contains("value")) values = true;
    check(values, "controls with a state report a value");
    const QJsonObject five = structured(call("ui_snapshot", {{"limit", 5}}));
    check(five.value("controls").toArray().size() == 5 && five.value("truncated").toBool(), "limit 5 returns 5 controls, truncated");
    check(call("ui_snapshot", {{"limit", 201}}).value("isError").toBool(), "limit 201 is refused");
    // D-297 Task 52: what lesson_draft asks the app.
    const auto lessonApp = host->lessonApp();
    check(lessonApp.found && lessonApp.found("control:evolve.refine") && lessonApp.found("evolve.refine") && !lessonApp.found("control:no.such.control"),
          "a tutorial's check finds the Refine control and not an unknown one");
    check(lessonApp.published && lessonApp.published("total_energy") && !lessonApp.published("no_such_value"),
          "and sees that total_energy is published");

    // 3. ui_describe.
    const QStringList three = visibleIds.mid(0, 3);
    auto described = structured(call("ui_describe", {{"ids", QJsonArray::fromStringList(three + QStringList{"no.such.control"})}}));
    const QJsonArray entries = described.value("entries").toArray();
    bool describedOk = entries.size() == three.size();
    for (int i = 0; describedOk && i < entries.size(); ++i) {
        const QJsonObject e = entries[i].toObject();
        describedOk = e.value("id") == three[i] && e.value("title") == Help::find(three[i])->title
                      && !e.value("what").toString().isEmpty() && e.value("visible").toBool() && e.value("where").toString().startsWith("Evolve");
    }
    check(three.size() == 3 && describedOk, "ui_describe returns the entries in order with what, where and visible");
    check(described.value("unknown").toArray() == QJsonArray{"no.such.control"}, "an unknown id is listed in unknown");

    // 4. ui_highlight.
    auto *window = static_cast<QWidget *>(&shell);
    auto hl = call("ui_highlight", {{"ids", QJsonArray::fromStringList(three)}, {"numbered", true}});
    auto *layer = overlay->layer(window);
    QList<int> ringNumbers, noteNumbers;
    if (layer)
        for (const auto &r : layer->rings()) ringNumbers << r.number;
    if (layer)
        for (const auto &n : layer->notes()) noteNumbers << n.number;
    check(!hl.value("isError").toBool() && layer && layer->isVisible() && layer->objectName() == "agentOverlay",
          "ui_highlight shows the agent overlay layer");
    check(ringNumbers == QList<int>{1, 2, 3} && noteNumbers == QList<int>{1, 2, 3},
          "three numbered rings 1, 2, 3 with tags");
    bool ringsMatch = layer && layer->rings().size() == 3;
    for (int i = 0; ringsMatch && i < 3; ++i) ringsMatch = layer->rings()[i].rect == overlay->resolve(three[i]).rect && !layer->rings()[i].primary;
    check(ringsMatch, "each ring lies on its control's rectangle; none is primary");
    bool tagged = layer && layer->notes().size() == 3;
    for (int i = 0; tagged && i < 3; ++i) tagged = layer->notes()[i].label == Help::find(three[i])->title;
    check(tagged, "each tag carries the control's catalog title");
    bool separated=layer && layer->placements().size()==3;
    QList<QRect> markers;
    if(layer) for(const auto &placement:layer->placements()) {
        const QRect box(placement.marker-QPoint(8,8),QSize(16,16));
        separated &= layer->rect().contains(box);
        for(const auto &other:markers) separated &= !box.intersects(other);
        markers<<box;
    }
    check(separated,"number markers stay in the window and apart");
    Verify::captureWindow(window, out, "highlight-numbered");
    call("ui_highlight", {{"ids", QJsonArray{three[0]}}});
    check(layer && layer->rings().size() == 1 && layer->rings()[0].primary && layer->notes().isEmpty(),
          "a single unnumbered highlight is the primary ring");

    // A target that lives in another workspace: one whose control exists
    // (where names its panel) when there is one, else any Design entry.
    QString hidden;
    for (const auto &e : Help::catalog()) {
        if (e.workspace != "design" || overlay->resolve(e.id).visible) continue;
        if (hidden.isEmpty()) hidden = e.id;
        if (overlay->resolve(e.id).widget) {
            hidden = e.id;
            break;
        }
    }
    const QJsonArray targets = structured(call("ui_highlight", {{"ids", QJsonArray{three[0], hidden}}, {"numbered", true}}))
                                   .value("targets").toArray();
    const QJsonObject hiddenTarget = targets.size() == 2 ? targets[1].toObject() : QJsonObject();
    note("hidden target " + hidden + " where \"" + hiddenTarget.value("where").toString() + "\"");
    check(!hidden.isEmpty() && !hiddenTarget.value("visible").toBool() && hiddenTarget.value("where").toString().startsWith("Design"),
          "a Design control seen from Evolve is not visible and says it lives in Design");
    check(layer && layer->rings().size() == 1 && layer->rings()[0].number == 1 && overlay->items().size() == 2,
          "only the visible target is drawn; both stay in the overlay");
    const auto itemsBefore = overlay->items().size();
    auto refused = call("ui_highlight", {{"ids", QJsonArray{three[1], "no.such.control"}}});
    check(refused.value("isError").toBool() && structured(refused).value("unknown").toArray() == QJsonArray{"no.such.control"}
              && overlay->items().size() == itemsBefore && overlay->items()[0].id == three[0],
          "an unknown id is refused and the overlay stays as it was");
    check(call("ui_highlight", {{"ids", QJsonArray{}}}).value("isError").toBool(), "an empty id list is refused");

    // 5. ui_callout and ui_clear.
    call("ui_highlight", {{"ids", QJsonArray::fromStringList(three)}, {"numbered", true}});
    const QJsonObject co = structured(call("ui_callout", {{"id", three[1]}, {"title", "Step two"}, {"text", "Press this next."}, {"placement", "below"}}));
    bool noteShown = false;
    if (layer)
        for (const auto &n : layer->notes())
            if (n.text == "Press this next." && n.label == "Step two" && n.number == 2 && n.placement == "below") noteShown = true;
    check(co.value("number") == 2 && co.value("visible").toBool() && noteShown, "ui_callout adds a note numbered as its highlight (2)");
    const QJsonObject loose = structured(call("ui_callout", {{"id", visibleIds.value(3)}, {"text", "Also here."}}));
    check(loose.value("number") == 4, "a callout on an unhighlighted control takes the next free number (4)");
    check(call("ui_callout", {{"id", three[0]}, {"text", QString(601, 'x')}}).value("isError").toBool(),
          "callout text over 600 characters is refused");
    Verify::captureWindow(window, out, "callout");
    call("ui_highlight", {{"ids", QJsonArray{three[2]}}});
    check(overlay->items().size() == 3, "a new highlight replaces the rings and keeps both callouts");
    auto delayed = call("ui_clear", {{"after_ms", 300}});
    check(!delayed.value("isError").toBool() && overlay->clearPending() && !overlay->items().isEmpty(), "ui_clear after_ms 300 is pending");
    check(wait([&] { return overlay->items().isEmpty(); }, 3000) && layer && !layer->isVisible(), "the overlay clears after the delay");
    call("ui_highlight", {{"ids", QJsonArray{three[0]}}, {"after_ms", 300}});
    check(overlay->clearPending() && wait([&] { return overlay->items().isEmpty(); }, 3000), "ui_highlight after_ms clears later");
    call("ui_highlight", {{"ids", QJsonArray{three[0]}}});
    call("ui_clear", {});
    check(overlay->items().isEmpty() && layer && !layer->isVisible(), "ui_clear clears at once");
    check(call("ui_clear", {{"after_ms", 600001}}).value("isError").toBool(), "after_ms over 600000 is refused");

    // 6. Dynamic forms and the workspace switch.
    const auto inspector = structured(call("ui_highlight", {{"ids", QJsonArray{"evolve.inspector:Total energy"}}})).value("targets").toArray();
    const QJsonObject energy = inspector.isEmpty() ? QJsonObject() : inspector.at(0).toObject();
    note("evolve.inspector:Total energy where \"" + energy.value("where").toString() + "\" visible " + (energy.value("visible").toBool() ? "yes" : "no"));
    check(energy.value("where").toString().startsWith("Evolve"), "evolve.inspector:Total energy resolves in Evolve");
    shell.selectWorkspace(Shell::Workspace::Design);
    QTest::qWait(300);
    check(overlay->items().isEmpty(), "switching to Design clears the overlay");
    const QJsonObject designSnap = structured(call("ui_snapshot", {}));
    bool designIds = designSnap.value("controls").toArray().size() > 0;
    for (const auto &v : designSnap.value("controls").toArray()) {
        const auto *e = Help::find(v.toObject().value("id").toString());
        designIds &= e && (e->workspace == "design" || e->workspace == "global");
    }
    check(designSnap.value("workspace") == "design" && designIds,
          QString("ui_snapshot in Design lists %1 Design and global controls").arg(designSnap.value("controls").toArray().size()));
    shell.selectWorkspace(Shell::Workspace::Editor);
    QTest::qWait(300);
    const QJsonObject range = structured(call("ui_highlight", {{"ids", QJsonArray{"editor.range:1-3"}}})).value("targets").toArray().first().toObject();
    check(range.value("where") == "Editor", "editor.range:1-3 resolves to the Editor");
    call("ui_clear", {});
    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(300);

    // 7. manual_lookup.
    const QJsonObject refine = structured(call("manual_lookup", {{"query", "refine"}}));
    note("refine: " + refine.value("file").toString() + "#" + refine.value("anchor").toString() + ", "
         + QString::number(refine.value("text").toString().size()) + " characters");
    check(refine.value("file").toString().endsWith(".htm") && refine.value("text").toString().size() > 40
              && refine.value("text").toString().size() <= 4000 && !refine.value("text").toString().contains('<')
              && refine.value("uri").toString().startsWith("evolver://manual/"),
          "manual_lookup refine returns a plain-text section of at most 4000 characters");
    const QJsonObject anchored = structured(call("manual_lookup", {{"query", "elements.htm#facet area"}}));
    check(anchored.value("file") == "elements.htm" && anchored.value("anchor").toString().compare("facet area", Qt::CaseInsensitive) == 0,
          "manual_lookup accepts page#anchor");
    // FIX-496: the manual link of a control can lead to the user guide.
    const Help::Entry *stl = Help::find("design.stlExport_save");
    const QJsonObject guide = structured(call("manual_lookup", {{"query", stl ? stl->manual : QString()}}));
    const QJsonObject word = structured(call("manual_lookup", {{"query", "stl"}}));
    check(guide.value("anchor") == "stl-export" && guide.value("text").toString().startsWith("Export STL") && !guide.contains("uri")
              && word.value("anchor") == "stl-export",
          "manual_lookup finds the user guide section that control help names");
    bool sawTruncated = false;
    for (const QString q : {"quantities", "toggle", "commands", "datafile", "constraints", "named quantities"}) {
        const QJsonObject r = structured(call("manual_lookup", {{"query", q}}));
        if (r.value("truncated").toBool()) {
            sawTruncated = r.value("text").toString().size() == 4000;
            note("truncated section: " + q);
            break;
        }
    }
    check(sawTruncated, "a long section is cut to exactly 4000 characters and marked truncated");
    check(call("manual_lookup", {{"query", "zzqqxxnotakeyword"}}).value("isError").toBool(), "an unknown keyword is an error");

    // 8. The Chat tab (Task 14).
    Assist::ChatQueue *chat = shell.chat;
    auto *tabs = shell.findChild<QTabWidget *>("agentTabs");
    check(chat && tabs && tabs->count() == 4 && tabs->tabText(0) == "Chat" && tabs->tabText(1) == "Activity"
              && tabs->tabText(2) == "Questions" && tabs->tabText(3) == "Budget",
          "the Agent dock has Chat, Activity, Questions and Budget tabs");
    if (!chat || !tabs) return finish();
    chat->transcriptFolder = out.filePath("chat");
    const QString askId = structured(call("ui_snapshot", {})).value("controls").toArray().first().toObject().value("id").toString();
    shell.controlHelp->onAskAgent(askId);
    QTest::qWait(700);
    auto *dock = shell.findChild<QDockWidget *>("agentDock");
    auto *panel = shell.findChild<QWidget *>("agentChat");
    auto *controlChip = shell.findChild<QToolButton *>("agentChatChip_control");
    auto *banner = shell.findChild<QLabel *>("agentChatBanner");
    check(dock && dock->isVisible() && tabs->currentWidget() == panel && controlChip && controlChip->isVisible()
              && banner && banner->isVisible(),
          "Ask agent on " + askId + " opens the Chat tab with a Control chip; the banner says the agent is not listening");
    auto *input = shell.findChild<QPlainTextEdit *>("agentChatInput");
    auto *sendButton = shell.findChild<QPushButton *>("agentChatSend");
    auto *endButton = shell.findChild<QPushButton *>("agentChatEnd");
    if (!input || !sendButton || !endButton) { check(false, "chat input, Send and End chat exist"); return finish(); }
    input->setPlainText("What does this control do?");
    sendButton->click();
    QTest::qWait(100);
    const auto *sent = chat->messages().isEmpty() ? nullptr : &chat->messages().last();
    check(sent && sent->author == "user" && sent->context.fromControl == askId && sent->context.workspace == "evolve"
              && input->toPlainText().isEmpty() && chat->unread() == 1,
          "Send queues the message with the workspace and control context and clears the box");
    const QJsonObject taken = structured(call("chat_wait", {{"wait_s", 0}}));
    check(taken.value("text") == "What does this control do?"
              && taken.value("context").toObject().value("from_control") == askId,
          "chat_wait returns the message with from_control");
    const QJsonObject part = structured(call("chat_reply", {{"text", "It is [this control](evolver-target:" + askId + "). "}, {"final", false}}));
    call("chat_reply", {{"text", "Press it to **run** it.\n\n- one\n- two"}, {"reply_id", part.value("reply_id")}});
    QTest::qWait(700);
    auto *view = shell.findChild<QTextBrowser *>("agentChatTranscript");
    const QString shown = view ? view->toPlainText() : QString();
    check(chat->messages().size() == 2 && shown.contains("What does this control do?") && shown.contains("It is this control. Press it to run it.")
              && !shown.contains("**") && banner->isHidden(),
          "both reply parts render as one markdown bubble and the banner hides while the agent listens");
    Verify::captureWindow(window, out, "chat");
    if (view) emit view->anchorClicked(QUrl("evolver-target:" + askId));
    QTest::qWait(300);
    check(!overlay->items().isEmpty() && overlay->items().first().id == askId, "a target link rings the control in the agent overlay");
    call("ui_clear", {});
    const QString transcript = chat->transcriptPath();
    endButton->click();
    QTest::qWait(100);
    QFile saved(transcript);
    const int savedLines = saved.open(QIODevice::ReadOnly) ? saved.readAll().count('\n') : 0;
    check(chat->messages().isEmpty() && view && view->toPlainText().trimmed().isEmpty() && savedLines == 3
              && transcript.startsWith(out.filePath("chat")),
          QString("End chat clears the chat; the transcript keeps %1 lines in the route folder").arg(savedLines));

    // 9. Task 18: editor_get, editor_outline, editor_mark and editor_reveal on
    // a copy of fe/mound.fe.
    auto *ws = shell.editorWorkspace;
    const QString copy = out.filePath("mound.fe");
    QFile::remove(copy);
    QFile::copy(QDir::current().filePath("fe/mound.fe"), copy);
    QFile::setPermissions(copy, QFile::ReadOwner | QFile::WriteOwner);
    QString why;
    check(ws && ws->openFile(copy, &why), "the Editor opens a copy of fe/mound.fe " + why);
    if (!ws || !ws->currentEditor()) return finish();
    shell.selectWorkspace(Shell::Workspace::Editor);
    QTest::qWait(400);
    auto *e = ws->currentEditor();
    using SB = QsciScintillaBase;
    e->setCursorPosition(4, 2);
    const QJsonObject got = structured(call("editor_get", {{"from", 2}, {"to", 6}}));
    QString expected;
    for (int line = 1; line <= 5; ++line) expected += e->text(line);
    const QJsonObject caret = got.value("caret").toObject();
    check(got.value("name") == "mound.fe" && got.value("from") == 2 && got.value("to") == 6 && got.value("text") == expected
              && !got.value("unsaved").toBool() && got.value("lines") == e->lines() && caret.value("line") == 5
              && caret.value("column") == 3 && got.value("documents").toArray().contains("mound.fe"),
          "editor_get returns lines 2-6, the line count, the caret and the open documents");
    const QJsonObject cut = structured(call("editor_get", {{"limit", 200}}));
    check(cut.value("truncated").toBool() && cut.value("text").toString().size() <= 200
              && cut.value("next_from").toInt() == cut.value("to").toInt() + 1,
          QString("editor_get cuts at a line end within 200 characters and names next_from %1").arg(cut.value("next_from").toInt()));
    const QJsonObject missing = call("editor_get", {{"path", "nothing.fe"}});
    check(missing.value("isError").toBool() && structured(missing).value("error").toString().contains("open: ")
              && structured(missing).value("error").toString().contains("mound.fe"),
          "a document that is not open is refused with the open names: " + structured(missing).value("error").toString());
    const QJsonObject outline = structured(call("editor_outline", {}));
    QStringList top;
    bool lined = true;
    for (const auto &v : outline.value("nodes").toArray()) {
        top << v.toObject().value("name").toString();
        lined &= v.toObject().value("line").toInt() >= 1 && v.toObject().value("end_line").toInt() <= e->lines() + 1;
    }
    note("outline: " + outline.value("shape").toString() + " | " + top.join(", "));
    check(!top.isEmpty() && lined && !outline.value("shape").toString().isEmpty() && !outline.value("truncated").toBool(),
          "editor_outline lists the top-level nodes with 1-based line ranges and the model shape");

    const QJsonObject marked = structured(call("editor_mark", {{"marks", QJsonArray{
        QJsonObject{{"from", 3}, {"to", 4}, {"label", "Parameters"}}, QJsonObject{{"from", 10}, {"label", "Vertices"}}}}}));
    const long line3 = e->SendScintilla(SB::SCI_POSITIONFROMLINE, 2UL);
    check(marked.value("marks").toArray().size() == 2 && (e->markersAtLine(2) & (1 << 9)) && (e->markersAtLine(9) & (1 << 10))
              && e->SendScintilla(SB::SCI_INDICATORVALUEAT, 24UL, line3) != 0 && !e->isModified(),
          "editor_mark tags lines 3 and 10 with markers 1 and 2 and the agent indicator; the text is unchanged");
    e->SendScintilla(SB::SCI_SETFIRSTVISIBLELINE, 0UL);
    QTest::qWait(200);
    const int y = int(e->SendScintilla(SB::SCI_POINTYFROMPOSITION, 0UL, line3)) + 3;
    QHelpEvent tip(QEvent::ToolTip, QPoint(8, y), e->viewport()->mapToGlobal(QPoint(8, y)));
    QApplication::sendEvent(e->viewport(), &tip);
    QTest::qWait(300);
    check(tip.isAccepted() && QToolTip::text() == "1. Parameters", "hovering tag 1 shows \"1. Parameters\": " + QToolTip::text());
    Verify::captureWindow(window, out, "editor-marks");
    QToolTip::hideText();

    int caretLine = 0, caretIndex = 0;
    e->getCursorPosition(&caretLine, &caretIndex);
    const int lastLine = e->lines() - 1;
    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(300);
    const QJsonObject revealed = structured(call("editor_reveal", {{"path", copy}, {"line", lastLine}}));
    QTest::qWait(300);
    int afterLine = -1, afterIndex = -1;
    e->getCursorPosition(&afterLine, &afterIndex);
    check(shell.workspace() == Shell::Workspace::Editor && revealed.value("visible").toBool() && afterLine == caretLine
              && afterIndex == caretIndex && !overlay->items().isEmpty()
              && overlay->items().first().id == QString("editor.range:%1-%1").arg(lastLine),
          QString("editor_reveal shows the Editor, scrolls line %1 into view with a ring and leaves the caret").arg(lastLine));
    Verify::captureWindow(window, out, "editor-reveal");

    call("ui_clear", {});
    check(e->markersAtLine(2) == 0 && e->SendScintilla(SB::SCI_INDICATORVALUEAT, 24UL, line3) == 0 && overlay->items().isEmpty(),
          "ui_clear removes the agent marks with the overlay");
    call("editor_mark", {{"marks", QJsonArray{QJsonObject{{"from", 3}, {"label", "a"}}}}});
    call("ui_clear", {{"after_ms", 200}});
    call("editor_mark", {{"marks", QJsonArray{QJsonObject{{"from", 5}, {"label", "b"}}}}});
    QTest::qWait(500);
    check((e->markersAtLine(4) & (1 << 9)) && !(e->markersAtLine(2) & (1 << 9)),
          "a later editor_mark replaces the marks and cancels a delayed ui_clear");
    call("editor_mark", {{"marks", QJsonArray{}}});
    check(e->markersAtLine(4) == 0, "an empty marks array clears the marks");

    // 10. Task 20: ui_plan_propose shows a plan card in the Chat tab.
    const QJsonArray planSteps{
        QJsonObject{{"text", "Open the Design workspace"}, {"tool", "ui_act"},
                    {"args", QJsonObject{{"target", "global.workspace.design"}, {"action", "go_to_workspace"}}}},
        QJsonObject{{"text", "Run ten iterations <now>"}, {"tool", "engine_command"}, {"command", "g 10"}, {"args",QJsonObject{{"session","gui"},{"command","g 10"}}}}};
    auto propose = [&](const QString &title) {
        return structured(call("ui_plan_propose", {{"title", title}, {"steps", planSteps}, {"wait_s", 0}}));
    };
    auto poll = [&](const QString &planId) { return structured(call("ui_plan_propose", {{"plan_id", planId}, {"wait_s", 0}})); };
    auto planButton = [&](const char *name) { return shell.findChild<QPushButton *>(name); };
    auto *planCard = shell.findChild<QFrame *>("agentPlanCard");
    auto *planTitle = shell.findChild<QLabel *>("agentPlanTitle");
    auto *planList = shell.findChild<QLabel *>("agentPlanSteps");
    auto *planEditor = shell.findChild<QPlainTextEdit *>("agentPlanEditor");
    auto *planStatus = shell.findChild<QLabel *>("agentPlanStatus");
    if (!planCard || !planTitle || !planList || !planEditor || !planStatus || !planButton("agentPlanApprove")
        || !planButton("agentPlanEdit") || !planButton("agentPlanCancel") || !planButton("agentPlanSend")) {
        check(false, "the Chat tab has the plan card and its buttons");
        return finish();
    }
    check(!planCard->isVisible(), "no plan card before a plan");
    tabs->setCurrentIndex(1);
    const QJsonObject first = propose("Add Vane 3");
    const QString plan1 = first.value("plan_id").toString();
    QTest::qWait(300);
    check(first.value("choice") == "pending" && first.value("pending") == true && planCard->isVisible()
              && tabs->currentWidget() == panel && planTitle->text() == "Plan: Add Vane 3"
              && planList->text().contains("Run ten iterations &lt;now&gt;") && planList->text().contains("engine_command") && planList->text().contains("&quot;g 10&quot;")
              && planButton("agentPlanApprove")->isVisible() && planButton("agentPlanEdit")->isVisible()
              && planButton("agentPlanCancel")->isVisible() && !planButton("agentPlanSend")->isVisible(),
          "ui_plan_propose shows the card in the Chat tab: title, numbered steps, escaped text, the command as code and three buttons");
    Verify::captureWindow(window, out, "plan-card");

    planButton("agentPlanEdit")->click();
    QTest::qWait(100);
    check(planEditor->isVisible() && planEditor->toPlainText().startsWith("Add Vane 3\n1. Open the Design workspace")
              && planButton("agentPlanSend")->isVisible() && !planButton("agentPlanApprove")->isVisible()
              && poll(plan1).value("choice") == "pending",
          "Edit plan opens the plan as text and the plan stays pending");
    planEditor->setPlainText("Add Vane 3 at 45 degrees instead.");
    planButton("agentPlanSend")->click();
    QTest::qWait(100);
    const QJsonObject edited = poll(plan1);
    check(edited.value("choice") == "edited" && edited.value("text") == "Add Vane 3 at 45 degrees instead."
              && !planEditor->isVisible() && !planButton("agentPlanSend")->isVisible() && planStatus->text().contains("went to the agent")
              && !chat->plans.gate.hasPlan(plan1),
          "Send to agent returns edited with the user's text and approves nothing");

    const QString plan2 = propose("Cancelled plan").value("plan_id").toString();
    QTest::qWait(100);
    planButton("agentPlanCancel")->click();
    QTest::qWait(100);
    check(poll(plan2).value("choice") == "cancelled" && planStatus->text() == "Cancelled." && !planButton("agentPlanApprove")->isVisible(),
          "Cancel returns cancelled and the card keeps only its status");

    const QString plan3 = propose("Add Vane 3").value("plan_id").toString();
    QTest::qWait(100);
    check(planButton("agentPlanApprove")->isVisible() && planStatus->text().isEmpty(), "a new plan replaces the decided card");
    planButton("agentPlanApprove")->click();
    QTest::qWait(100);
    check(poll(plan3).value("choice") == "approved" && chat->plans.gate.hasPlan(plan3)
              && chat->plans.gate.check("ui_act", {{"target", "global.workspace.design"}, {"action", "go_to_workspace"}}, plan3).allowed
              && !chat->plans.gate.check("ui_act", {{"target", "global.workspace.editor"}}, plan3).allowed,
          "Approve and watch returns approved and the consent gate allows only the plan's steps");
    Verify::captureWindow(window, out, "plan-approved");

    shell.setProperty("assistConsent", "explain");
    const QJsonObject planRefused = call("ui_plan_propose", {{"title", "No"}, {"steps", planSteps}, {"wait_s", 0}});
    shell.setProperty("assistConsent", QVariant());
    check(planRefused.value("isError").toBool() && structured(planRefused).value("error").toString().contains("Only explain")
              && chat->plans.current()->id == plan3,
          "Only explain refuses ui_plan_propose with the reason and shows no card");
    chat->postUser("Thanks", {});   // End chat is enabled only with messages
    QTest::qWait(700);
    endButton->click();
    QTest::qWait(100);
    check(!planCard->isVisible() && !chat->plans.gate.hasPlan(plan3), "End chat hides the card and forgets the approval");

    // 11. Task 21: ui_act moves the agent pointer to a control and operates it
    // through its own path; the OS cursor never moves.
    // FIX-029: count synthesized mouse input instead of comparing two desktop
    // cursor samples, which the user's own mouse also changes.
    VerifyOsInput::Watch osInput;
    shell.setProperty("assistConsent", "edit");
    const QJsonObject toEvolve = call("ui_act", {{"target", "evolve"}, {"action", "go_to_workspace"}});
    QTest::qWait(200);
    auto *pointer = Assist::ghostPointer(shell);
    const QRect evolveButton = overlay->resolve("workspace.evolve").rect;
    check(!toEvolve.value("isError").toBool() && shell.workspace() == Shell::Workspace::Evolve && pointer && pointer->isVisible()
              && pointer->parentWidget() == window && structured(toEvolve).value("value") == "evolve"
              && (pointer->pos() - evolveButton.center()).manhattanLength() <= 2,
          "ui_act go_to_workspace switches to Evolve with the agent pointer tip on the workspace button");

    // select: the Agent dock's tabs (a QTabWidget with act select).
    tabs->setCurrentIndex(0);
    const QJsonObject selected = call("ui_act", {{"target", "global.agentTabs"}, {"action", "select"}, {"value", "Activity"}});
    QTest::qWait(200);
    const QRect tabsAt = overlay->resolve("global.agentTabs").rect;
    check(!selected.value("isError").toBool() && tabs->tabText(tabs->currentIndex()) == "Activity"
              && structured(selected).value("value") == "Activity" && structured(selected).value("pointer").toBool()
              && tabsAt.contains(pointer->pos()) && pointer->pos().y() < tabsAt.top() + 40,
          "ui_act select shows the Activity tab, reads it back, and the pointer tip is on the tab");
    Verify::captureWindow(window, out, "agent-pointer");
    const QJsonObject noTab = call("ui_act", {{"target", "global.agentTabs"}, {"action", "select"}, {"value", "Nowhere"}});
    check(noTab.value("isError").toBool() && structured(noTab).value("error").toString().contains("has no tab")
              && tabs->tabText(tabs->currentIndex()) == "Activity",
          "a tab that does not exist is refused and nothing changes");
    call("ui_act", {{"target", "global.agentTabs"}, {"action", "select"}, {"value", "chat"}});
    check(tabs->currentIndex() == 0, "select matches the tab text without case");

    // toggle: the viewport grid (a checkable tool button), on and back.
    auto *grid = qobject_cast<QAbstractButton *>(overlay->resolve("evolve.hud_viewport.grid").widget.data());
    if (grid) {
        const bool was = grid->isChecked();
        const QJsonObject flipped = call("ui_act", {{"target", "evolve.hud_viewport.grid"}, {"action", "toggle"}});
        check(!flipped.value("isError").toBool() && grid->isChecked() != was && structured(flipped).value("value") == !was,
              "ui_act toggle flips the grid button and reads the new state back");
        const QJsonObject same = call("ui_act", {{"target", "evolve.hud_viewport.grid"}, {"action", "toggle"}, {"value", !was}});
        check(!same.value("isError").toBool() && grid->isChecked() != was, "toggle to the state it already has changes nothing");
        call("ui_act", {{"target", "evolve.hud_viewport.grid"}, {"action", "toggle"}, {"value", was}});
        check(grid->isChecked() == was, "toggle with a value restores the grid");
    } else {
        check(false, "the viewport grid button resolves");
    }

    const QJsonObject wrongAct = call("ui_act", {{"target", "global.agentTabs"}, {"action", "trigger"}});
    check(wrongAct.value("isError").toBool() && structured(wrongAct).value("error").toString().contains("takes act select"),
          "an action other than the catalog act binding is refused");
    const QJsonObject unknownTarget = call("ui_act", {{"target", "no.such.control"}, {"action", "trigger"}});
    check(unknownTarget.value("isError").toBool() && structured(unknownTarget).value("error").toString().contains("unknown target"),
          "an unknown target is refused");
    const QJsonObject elsewhere = call("ui_act", {{"target", "workspace.design"}, {"action", "toggle"}, {"value", true}});
    shell.setProperty("assistConsent", "ask");
    const QJsonObject askNoPlan = call("ui_act", {{"target", "editor"}, {"action", "go_to_workspace"}});
    shell.setProperty("assistConsent", "explain");
    const QJsonObject explainRefused = call("ui_act", {{"target", "editor"}, {"action", "go_to_workspace"}});
    shell.setProperty("assistConsent", QVariant());
    check(!elsewhere.value("isError").toBool() && shell.workspace() == Shell::Workspace::Design,
          "toggling the Design workspace button switches through the button itself");
    shell.selectWorkspace(Shell::Workspace::Evolve);
    check(askNoPlan.value("isError").toBool() && structured(askNoPlan).value("error").toString().contains("ui_plan_propose")
              && explainRefused.value("isError").toBool() && structured(explainRefused).value("error").toString().contains("Only explain"),
          "Ask without a plan and Only explain refuse ui_act with the reason");
    QString osDetail;
    const bool untouched = osInput.untouched(&osDetail);
    note("OS mouse during ui_act: " + osDetail);
    check(untouched, "no synthesized mouse input and the OS cursor did not move except by hardware");

    return finish();
}
