#include "unit.h"
#include "assist/chatqueue.h"
#include "mcp/assisthost.h"
#include "mcp/jsonrpc.h"
#include "mcp/mcpserver.h"
#include "mcp/tools_assist.h"
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QSet>
#include <QTimer>

// D-258 Task 13: the chat queue, chat_wait and chat_reply over a fake host,
// and notifications/evolver/chat through a server with a fake transport.
UNIT_SUITE(chatQueue)
{
    using namespace Mcp;
    struct Fake : AssistHost {
        Assist::ChatQueue queue;
        QJsonObject snapshot(int) override { return {}; }
        QJsonObject describe(const QStringList &) override { return {}; }
        QJsonObject highlight(const QStringList &, bool, int) override { return {}; }
        QJsonObject callout(const QString &, const QString &, const QString &, const QString &, int) override { return {}; }
        void clear(int) override {}
        QJsonObject manual(const QString &, int) override { return {}; }
        Assist::ChatQueue *chat() override { return &queue; }
        // D-258 Task 21: ui_act's GUI half, recorded.
        QJsonObject lastAct;
        QString actError, guard;
        QString lessonGuard(const QString &) override { return guard; }
        void act(const QJsonObject &args, std::function<void(QJsonObject)> done, std::function<bool()> ) override
        {
            lastAct = args;
            if (!actError.isEmpty()) done({{"error", actError}});
            else done({{"target", args.value("target")}, {"action", args.value("action")}, {"value", 3}, {"where", "Design"}, {"pointer", true}});
        }
    } fake;
    struct NoChat : Fake {
        Assist::ChatQueue *chat() override { return nullptr; }
    } noChat;
    auto &q = fake.queue;

    // The queue itself.
    u.check(!q.agentListening(), "no agent is listening before a chat_wait");
    u.check(q.postUser("  ", {}).isEmpty() && q.postUser(QString(16001, 'x'), {}).isEmpty(), "blank or long user text is refused");
    Assist::ChatContext context;
    context.workspace = "editor";
    context.editorFile = "cube.fe";
    context.editorFrom = 10;
    context.editorTo = 20;
    context.fromControl = "evolve.toolbar.refine";
    context.consent = "explain";
    QStringList added;
    q.messageAdded = [&](const Assist::ChatMessage &m) { added << m.id; };
    const QString first = q.postUser("Why is this red?", context);
    const QString second = q.postUser("And this?", {});
    u.check(!first.isEmpty() && second != first && q.unread() == 2 && added == QStringList{first, second},
            "user messages queue unread and are announced");
    const auto json = q.find(first)->toJson();
    const auto ctx = json.value("context").toObject();
    u.check(ctx.value("workspace") == "editor" && ctx.value("from_control") == "evolve.toolbar.refine"
                && ctx.value("editor").toObject() == QJsonObject{{"file", "cube.fe"}, {"from", 10}, {"to", 20}}
                && !ctx.contains("lesson") && json.value("consent") == "explain",
            "context JSON carries the filled fields and the consent level");
    u.check(q.find(second)->toJson().value("consent") == "ask", "consent defaults to ask");

    QString why;
    const QString reply = q.postAgent("Part one. ", {}, false, &why);
    u.check(!reply.isEmpty() && why.isEmpty(), "an agent reply starts without a reply id");
    QStringList updated;
    q.agentPartUpdated = [&](const QString &id) { updated << id; };
    const int count = q.messages().size();
    u.check(q.postAgent("Part two.", reply, true) == reply && q.messages().size() == count
                && q.messages().last().text == "Part one. Part two." && q.messages().last().final && updated == QStringList{reply},
            "parts with the same reply id stream into one message");
    u.check(q.postAgent("More", reply, true, &why).isEmpty() && why.contains("final"), "a final reply takes no more parts");
    u.check(q.postAgent("x", "r999", true, &why).isEmpty() && why.contains("unknown"), "an unknown reply id is refused");

    // The tools.
    ToolRegistry tools, headless, missing;
    for (auto *r : {&tools, &headless, &missing}) r->setEnabledToolsets({"assist"});
    registerAssistTools(tools, &fake);
    registerAssistTools(headless, nullptr);
    registerAssistTools(missing, &noChat);
    auto run = [](ToolRegistry &r, const QString &name, const QJsonObject &args, ToolContext ctx = {}) {
        ToolResult out;
        bool replied = false;
        r.find(name)->handler(args, ctx, [&](const ToolResult &x) { out = x; replied = true; });
        if (!replied) out.summary = "<pending>";
        return out;
    };
    u.check(run(headless, "chat_wait", {}).structured.value("error") == "requires an attached GUI session"
                && run(missing, "chat_reply", {{"text", "t"}}).structured.value("error") == "requires an attached GUI session",
            "no host or no chat: requires an attached GUI session");
    u.check(tools.find("chat_wait")->readOnly && !tools.find("chat_reply")->readOnly, "read-only flags");
    u.check(run(tools, "chat_wait", {{"wait_s", 21}}).isError && run(tools, "chat_wait", {{"wait_s", -1}}).isError,
            "wait_s outside 0 to 20 is refused");

    auto got = run(tools, "chat_wait", {{"wait_s", 0}});
    u.check(!got.isError && got.structured.value("idle") == false && got.structured.value("id") == first
                && got.structured.value("text") == "Why is this red?" && got.structured.value("unread") == 1
                && got.structured.value("consent") == "explain" && !got.structured.contains("author"),
            "chat_wait returns the oldest unread message with context");
    u.check(q.agentListening(), "a chat_wait marks the agent as listening");
    got = run(tools, "chat_wait", {{"wait_s", 0}});
    u.check(got.structured.value("id") == second && got.structured.value("unread") == 0, "messages are taken in order");
    got = run(tools, "chat_wait", {{"wait_s", 0}});
    u.check(got.structured == QJsonObject{{"idle", true}} && !got.isError, "an empty queue with wait_s 0 is idle at once");

    // A pending wait takes the next message as it is posted.
    ToolResult late;
    bool lateDone = false;
    tools.find("chat_wait")->handler({{"wait_s", 20}}, {}, [&](const ToolResult &x) { late = x; lateDone = true; });
    u.check(!lateDone, "chat_wait waits while the queue is empty");
    const QString third = q.postUser("Now?", {});
    u.check(lateDone && late.structured.value("id") == third && q.unread() == 0, "a posted message wakes the waiting call");

    // A cancelled wait is skipped; a timed-out wait returns idle.
    bool cancelled = false, cancelledDone = false;
    ToolContext cancelContext;
    cancelContext.cancelled = [&] { return cancelled; };
    tools.find("chat_wait")->handler({{"wait_s", 20}}, cancelContext, [&](const ToolResult &) { cancelledDone = true; });
    cancelled = true;
    const QString fourth = q.postUser("Still there?", {});
    u.check(!cancelledDone && q.unread() == 1, "a cancelled wait never replies and leaves the message unread");
    u.check(q.takeNextUser()->id == fourth, "takeNextUser returns the skipped message");
    ToolResult timed;
    QEventLoop loop;
    tools.find("chat_wait")->handler({{"wait_s", 0.05}}, {}, [&](const ToolResult &x) { timed = x; loop.quit(); });
    QTimer::singleShot(3000, &loop, &QEventLoop::quit);
    loop.exec();
    u.check(timed.structured == QJsonObject{{"idle", true}}, "a wait that times out returns idle");

    auto posted = run(tools, "chat_reply", {{"text", "See [Refine](evolver-target:evolve.toolbar.refine)."}, {"final", false}});
    const QString rid = posted.structured.value("reply_id").toString();
    u.check(!posted.isError && !rid.isEmpty() && posted.structured.value("final") == false && posted.structured.value("listening") == true,
            "chat_reply opens a reply and reports listening");
    u.check(!run(tools, "chat_reply", {{"text", " Done."}, {"reply_id", rid}}).isError
                && q.messages().last().text.endsWith("). Done.") && q.messages().last().final,
            "a second part closes the reply (final defaults to true)");
    u.check(run(tools, "chat_reply", {{"text", ""}}).isError && run(tools, "chat_reply", {{"text", QString(16001, 'x')}}).isError,
            "empty or long reply text is refused");
    u.check(run(tools, "chat_reply", {{"text", "x"}, {"reply_id", rid}}).isError, "a part for a final reply is an error");

    // notifications/evolver/chat through the server, with a fake transport.
    struct Out : Transport {
        QVector<QByteArray> lines;
        void send(const QByteArray &line) override { lines.append(line); }
    } out;
    ResourceRegistry resources;
    PromptRegistry prompts;
    McpServer server(tools, resources, prompts, out);
    q.notifyAgent = [&](const Assist::ChatMessage &m, int unread) {
        server.notify("notifications/evolver/chat", {{"id", m.id}, {"unread", unread}});
    };
    const QString fifth = q.postUser("Hello?", {});
    const auto note = parseMessage(out.lines.value(0));
    u.check(out.lines.size() == 1 && note.kind == RpcMessage::Notification && note.method == "notifications/evolver/chat"
                && note.params.value("id") == fifth && note.params.value("unread") == 1,
            "each user message sends notifications/evolver/chat with the unread count");
    server.receive(encodeRequest(1, "tools/call", {{"name", "chat_wait"}, {"arguments", QJsonObject{{"wait_s", 0}}}}));
    const auto answer = parseMessage(out.lines.last());
    u.check(answer.id == 1 && answer.result.toObject().value("structuredContent").toObject().value("id") == fifth,
            "chat_wait over the server returns the oldest unread message");

    // D-258 Task 20: the plan book and ui_plan_propose.
    {
        using Assist::PlanBook;
        QVector<Assist::PlanItem> items;
        QString bad;
        QJsonArray tooMany;
        for (int i = 0; i < 21; ++i) tooMany.append(QJsonObject{{"text", "x"}, {"tool", "ui_act"}});
        u.check(!PlanBook::parse({}, &items, &bad) && bad.contains("1 to 20") && !PlanBook::parse(tooMany, &items, &bad)
                    && !PlanBook::parse({QJsonObject{{"tool", "ui_act"}}}, &items, &bad) && bad.contains("step 1 needs text")
                    && !PlanBook::parse({QJsonObject{{"text", "a"}}}, &items, &bad) && bad.contains("tool")
                    && !PlanBook::parse({QJsonObject{{"text", "a"}, {"tool", "t"}, {"args", 3}}}, &items, &bad)
                    && !PlanBook::parse({QJsonObject{{"text", "a"}, {"tool", "t"}, {"command", QString(2001, 'x')}}}, &items, &bad)
                    && !PlanBook::parse({"step"}, &items, &bad),
                "parse refuses no steps, 21 steps, missing text or tool, non-object args, long commands and non-objects");
        const QJsonArray steps{QJsonObject{{"text", "Open Design"}, {"tool", "ui_act"},
                                           {"args", QJsonObject{{"target", "global.workspace.design"}, {"action","trigger"}}}},
                               QJsonObject{{"text", "Run 10 steps"}, {"tool", "engine_command"}, {"command", "g 10"}, {"args",QJsonObject{{"command","g 10"}}}}};
        u.check(PlanBook::parse(steps, &items, &bad) && items.size() == 2 && items[1].command == "g 10"
                    && items[0].call.args.value("target") == "global.workspace.design",
                "parse keeps text, command, tool and args");

        int redraws = 0;
        q.plans.changed = [&] { ++redraws; };
        auto p1 = run(tools, "ui_plan_propose", {{"title", "Add a vane"}, {"steps", steps}, {"wait_s", 0}});
        const QString id1 = p1.structured.value("plan_id").toString();
        u.check(!p1.isError && id1 == "plan-1" && p1.structured.value("choice") == "pending" && p1.structured.value("pending") == true
                    && p1.summary.contains("keep waiting") && redraws == 1 && q.plans.current()->id == id1,
                "ui_plan_propose shows a pending plan and returns at once with wait_s 0");
        u.check(!tools.find("ui_plan_propose")->readOnly && run(tools, "ui_plan_propose", {{"title", "x"}, {"steps", steps}, {"wait_s", 21}}).isError
                    && run(tools, "ui_plan_propose", {{"title", ""}, {"steps", steps}, {"wait_s", 0}}).summary.contains("title")
                    && run(tools, "ui_plan_propose", {{"title", QString(81, 'x')}, {"steps", steps}, {"wait_s", 0}}).isError
                    && run(tools, "ui_plan_propose", {{"title", "x"}, {"wait_s", 0}}).summary.contains("steps")
                    && run(tools, "ui_plan_propose", {{"plan_id", "plan-99"}}).summary.contains("unknown plan_id"),
                "bad waits, titles, steps and plan ids are refused; the tool changes state");
        u.check(q.plans.current()->id == id1 && q.plans.current()->choice == "pending", "a refused proposal leaves the card");

        // A later poll sees the user's choice; approval goes to the gate.
        ToolResult waited;
        bool waitedDone = false;
        QEventLoop planLoop;
        tools.find("ui_plan_propose")->handler({{"plan_id", id1}, {"wait_s", 5}}, {}, [&](const ToolResult &x) {
            waited = x; waitedDone = true; planLoop.quit();
        });
        u.check(!waitedDone, "a poll with wait_s waits for the choice");
        QTimer::singleShot(150, &planLoop, [&] { q.plans.decide(id1, "approved"); });
        QTimer::singleShot(5000, &planLoop, &QEventLoop::quit);
        planLoop.exec();
        u.check(waitedDone && waited.structured.value("choice") == "approved" && !waited.structured.contains("pending")
                    && q.plans.gate.hasPlan(id1) && !q.plans.decide(id1, "cancelled"),
                "Approve answers the waiting poll, stores the plan in the gate and is final");
        q.plans.level = [] { return QString("ask"); };
        u.check(q.plans.gate.check("ui_act", {{"target", "global.workspace.design"}, {"action", "trigger"}}, id1).allowed
                    && !q.plans.gate.check("ui_act", {{"target", "design.other"}}, id1).allowed
                    && q.plans.gate.check("engine_command", {{"command", "g 10"}}, id1).allowed
                    && !q.plans.gate.check("design_edit", {}, id1).allowed,
                "the gate allows only calls an approved step covers");

        const QString id2 = run(tools, "ui_plan_propose", {{"title", "B"}, {"steps", steps}, {"wait_s", 0}}).structured.value("plan_id").toString();
        const QString id3 = run(tools, "ui_plan_propose", {{"title", "C"}, {"steps", steps}, {"wait_s", 0}}).structured.value("plan_id").toString();
        const auto old = run(tools, "ui_plan_propose", {{"plan_id", id2}, {"wait_s", 0}});
        u.check(old.structured.value("choice") == "cancelled" && old.structured.value("text") == "replaced by " + id3
                    && q.plans.current()->id == id3,
                "a newer plan cancels the pending one and takes the card");
        u.check(!q.plans.decide(id3, "edited", "  ") && q.plans.decide(id3, "edited", "Use 30 mm instead")
                    && run(tools, "ui_plan_propose", {{"plan_id", id3}, {"wait_s", 0}}).structured
                           == QJsonObject{{"plan_id", id3}, {"choice", "edited"}, {"text", "Use 30 mm instead"}}
                    && !q.plans.gate.hasPlan(id3),
                "Edit plan needs text, returns it to the agent and approves nothing");
        const QString id4 = run(tools, "ui_plan_propose", {{"title", "D"}, {"steps", steps}, {"wait_s", 0}}).structured.value("plan_id").toString();
        u.check(PlanBook::planText(*q.plans.find(id4)) == "D\n1. Open Design\n2. Run 10 steps\n   g 10\n", "the plan as numbered text");
        q.plans.endChat();
        u.check(q.plans.find(id4)->choice == "cancelled" && q.plans.find(id4)->text == "the user ended the chat"
                    && !q.plans.gate.hasPlan(id1),
                "End chat cancels a pending plan and forgets approvals");
        q.plans.level = [] { return QString("explain"); };
        u.check(run(tools, "ui_plan_propose", {{"title", "E"}, {"steps", steps}, {"wait_s", 0}}).summary.contains("Only explain"),
                "Only explain refuses a plan with the reason");
        q.plans.level = nullptr;
        q.plans.changed = nullptr;
    }

    // D-258 Task 21: ui_act checks its arguments, the consent gate and the
    // lesson guard before the host operates anything.
    {
        auto acts = [&](const QJsonObject &args) { fake.lastAct = {}; return run(tools, "ui_act", args); };
        u.check(!tools.find("ui_act")->readOnly && acts({{"action", "set"}}).summary.contains("target")
                    && acts({{"target", "a"}, {"action", "press"}}).summary.contains("action must") && fake.lastAct.isEmpty(),
                "ui_act needs a target and a known action");
        q.plans.level = [] { return QString("ask"); };
        const auto noPlan = acts({{"target", "design.x"}, {"action", "set"}, {"value", 3}});
        u.check(noPlan.isError && noPlan.summary.contains("ui_plan_propose") && fake.lastAct.isEmpty(),
                "at Ask a step without a plan is refused with how to get one");
        QVector<Assist::PlanItem> items;
        QString why;
        Assist::PlanBook::parse({QJsonObject{{"text", "Set it"}, {"tool", "ui_act"},
                                             {"args", QJsonObject{{"target", "design.x"}, {"action", "set"}, {"value",3}}}}},
                                &items, &why);
        const QString pid = q.plans.propose("Drive", items, &why);
        u.check(acts({{"target", "design.x"}, {"action", "set"}, {"value", 3}, {"plan_id", pid}}).summary.contains("not approved"),
                "a pending plan approves nothing");
        q.plans.decide(pid, "approved");
        const auto ok = acts({{"target", "design.x"}, {"action", "set"}, {"value", 3}, {"plan_id", pid}});
        u.check(!ok.isError && fake.lastAct.value("plan_id") == pid && ok.structured.value("value") == 3 && ok.summary == "set design.x = 3",
                "an approved step reaches the host and returns the value read back");
        u.check(acts({{"target", "design.y"}, {"action", "set"}, {"plan_id", pid}}).summary.contains("no approved step")
                    && fake.lastAct.isEmpty(),
                "a step the plan does not cover is refused");
        q.plans.level = [] { return QString("edit"); };
        fake.guard = "Continue belongs to you during a lesson.";
        u.check(acts({{"target", "design.x"}, {"action", "set"}, {"plan_id", pid}}).summary == fake.guard && fake.lastAct.isEmpty(),
                "the lesson guard refuses before anything is operated");
        fake.guard.clear();
        fake.actError = "design.x reads back 2, not 3";
        u.check(acts({{"target", "design.x"}, {"action", "set"}, {"value", 3}, {"plan_id", pid}}).summary.contains("issue_record"),
                "a read-back mismatch tells the agent to record it");
        fake.actError.clear();
        q.plans.level = [] { return QString("edit"); };
        u.check(!acts({{"target", "design.z"}, {"action", "toggle"}}).isError, "at Edit a step needs no plan");
        fake.guard = "Continue belongs to you during a lesson.";
        u.check(!acts({{"target", "design"}, {"action", "go_to_workspace"}}).isError && acts({{"target", "design.z"}, {"action", "toggle"}}).isError,
                "the workspace switch skips the lesson guard");
        fake.guard.clear();
        q.plans.level = [] { return QString("explain"); };
        u.check(acts({{"target", "design.x"}, {"action", "set"}, {"plan_id", pid}}).summary.contains("Only explain") && fake.lastAct.isEmpty(),
                "at Explain every step is refused with the reason");
        q.plans.level = nullptr;
        q.plans.endChat();
    }

    // Task 14: the transcript, one JSON line per message or reply part.
    QTemporaryDir folder;
    Assist::ChatQueue t;
    u.check(t.session().isEmpty() && t.transcriptPath().isEmpty(), "no session before the first message");
    t.transcriptFolder = folder.filePath("chat");
    t.postUser("Hi", context);
    const QString session = t.session(), path = t.transcriptPath();
    const QString part = t.postAgent("One ", {}, false);
    t.postAgent("two", part, true);
    QFile file(path);
    QList<QByteArray> rows;
    if (file.open(QIODevice::ReadOnly)) rows = file.readAll().split('\n');
    file.close();
    if (!rows.isEmpty() && rows.last().isEmpty()) rows.removeLast();
    const auto row = [&](int i) { return QJsonDocument::fromJson(rows.value(i)).object(); };
    u.check(session.startsWith("chat-") && path.endsWith(session + ".jsonl") && rows.size() == 3, "three transcript lines in <session>.jsonl");
    u.check(row(0).value("author") == "user" && row(0).value("context").toObject().value("workspace") == "editor"
                && row(1).value("text") == "One " && row(2).value("text") == "two" && row(2).value("final") == true
                && row(2).value("reply_id") == part,
            "the transcript holds the user's context and each reply part");
    t.postUser("unread", {});
    t.endSession();
    u.check(t.messages().isEmpty() && t.unread() == 0 && t.session().isEmpty(), "End chat clears the messages and unread queue");
    t.postUser("again", {});
    u.check(!t.session().isEmpty() && t.transcriptPath() != path, "the next message starts a new transcript");

    // FIX-196: many chats start within one millisecond, in one window or two.
    Assist::ChatQueue other;
    other.transcriptFolder = t.transcriptFolder;
    QSet<QString> sessions, files;
    for (int i = 0; i < 200; ++i)
        for (auto *queue : {&t, &other}) {
            queue->endSession();
            queue->postUser("start", {});
            sessions.insert(queue->session());
            files.insert(queue->transcriptPath());
        }
    int single = 0;
    for (const auto &name : files) {
        QFile transcript(name);
        single += transcript.open(QIODevice::ReadOnly) && transcript.readAll().count('\n') == 1;
    }
    u.check(sessions.size() == 400 && files.size() == 400 && single == 400, "each of 400 quick chats has its own ID and transcript");
}
