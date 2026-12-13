// D-258 Task 16: the chat end to end through a real relay attach. A scripted
// client attaches with consent, reads the user's message with chat_wait,
// replies with a target link, records one issue and posts session_summary;
// then End chat and Revoke post Evolver's own summary when the agent posted
// none. The fix ledger and the transcripts are in the route's folder (the
// repository ledger must not change). No OS input.
#include "automation.h"
#include "automationpreferences.h"
#include "engine.h"
#include "shell.h"
#include "assist/agentoverlay.h"
#include "assist/chatqueue.h"
#include "assist/fixledger.h"
#include "mcp/discovery.h"
#include "mcp/toolregistry.h"
#include "verifycapture.h"
#include <QAction>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextStream>
#include <QTimer>
#include <QtTest/QTest>

namespace {
QByteArray digest(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256) : QByteArray();
}
QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
} // namespace

int verifyAgentChat(Shell &shell, Engine &engine, const QString &directory)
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
    auto wait = [&](auto condition, int limit = 15000) {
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

    check(wait([&] { return engine.ready && !engine.busy(); }, 30000), "real engine ready");
    const QString repoLedger = QDir::current().absoluteFilePath("planning/gui/fix-ledger.md");
    const QByteArray repoBefore = digest(repoLedger);

    // Attachment enabled in the route's private settings, with the ledger in
    // the route's folder.
    const QString project = out.absoluteFilePath("project"), ledgerPath = out.absoluteFilePath("fix-ledger.md");
    QDir().mkpath(project);
    QFile::remove(ledgerPath);
    {
        QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "SurfaceEvolver", "evolver-gui");
        check(settings.fileName().startsWith(out.absolutePath()), "settings are private to the route folder");
        AutomationPreferences p;
        p.allowAttach = true;
        p.projectFolders = {project};
        p.fixLedger = ledgerPath;
        QString why;
        check(writeAutomationPreferences(settings, p, &why), why.isEmpty() ? QString("automation preferences saved") : why);
    }
    const QString discovery = out.absoluteFilePath("agents");
    shell.setProperty("automationDiscoveryDirectory", discovery);
    shell.configureAutomation();
    Assist::ChatQueue *chat = shell.chat;
    check(shell.automation && shell.automation->listening() && chat, "automation listens and the chat exists");
    if (!shell.automation || !chat) return finish();
    chat->transcriptFolder = out.filePath("chat");
    const auto records = Mcp::discoverAgents(discovery);
    check(records.size() == 1, "discovery record published");
    if (records.size() != 1) return finish();

    QTimer consent;
    consent.setInterval(20);
    QObject::connect(&consent, &QTimer::timeout, &shell, [&] {
        auto *dialog = shell.findChild<QDialog *>("agentConsent");
        if (dialog && dialog->isVisible()) dialog->findChild<QPushButton *>("agentConsentSession")->click();
    });
    consent.start();
    QLocalSocket socket;
    auto send = [&](const QJsonObject &message) {
        socket.write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
        socket.flush();
    };
    auto receive = [&] {
        wait([&] { return socket.canReadLine() || socket.state() == QLocalSocket::UnconnectedState; });
        return QJsonDocument::fromJson(socket.readLine()).object();
    };
    socket.connectToServer(records[0].pipe);
    wait([&] { return socket.state() == QLocalSocket::ConnectedState; });
    send({{"evolver_attach", 1}, {"token", records[0].token}, {"client", "chat-route"}});
    check(receive().value("accepted").toBool(), "relay client attaches with consent");
    consent.stop();
    int id = 1;
    auto rpc = [&](const QString &method, const QJsonObject &params) {
        const int request = id++;
        send({{"jsonrpc", "2.0"}, {"id", request}, {"method", method}, {"params", params}});
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 30000) {
            const auto message = receive();
            if (message.value("id") == request) return message.value("result").toObject();
            if (message.isEmpty()) break;
        }
        return QJsonObject{};
    };
    auto tool = [&](const QString &name, const QJsonObject &args) {
        return Mcp::callResultData(rpc("tools/call", {{"name", name}, {"arguments", args}}));
    };
    rpc("initialize", {{"protocolVersion", "2025-11-25"}, {"capabilities", QJsonObject{}},
                       {"clientInfo", QJsonObject{{"name", "chat-route"}, {"version", "1"}}}});
    QStringList listed;
    for (const auto &t : rpc("tools/list", {}).value("tools").toArray()) listed << t.toObject().value("name").toString();
    check(listed.contains("session_summary") && listed.contains("chat_wait") && listed.contains("chat_reply") && listed.contains("issue_record"),
          "tools/list has session_summary, chat_wait, chat_reply and issue_record");

    // The user's message through the Chat tab.
    shell.findChild<QAction *>("agent.dock")->trigger();
    auto *dock = shell.findChild<QDockWidget *>("agentDock");
    auto *tabs = shell.findChild<QTabWidget *>("agentTabs");
    auto *panel = shell.findChild<QWidget *>("agentChat");
    auto *view = shell.findChild<QTextBrowser *>("agentChatTranscript");
    auto *input = shell.findChild<QPlainTextEdit *>("agentChatInput");
    check(dock && tabs && panel && view && input, "Agent dock with the Chat tab");
    if (!dock || !tabs || !panel || !view || !input) return finish();
    tabs->setCurrentWidget(panel);
    check(wait([&] { return view->viewport()->height() >= 8*view->fontMetrics().lineSpacing(); }),
          "Chat transcript has room for eight lines");
    input->setPlainText("Where is Pause?");
    shell.findChild<QPushButton *>("agentChatSend")->click();
    auto message = tool("chat_wait", {{"wait_s", 5}});
    check(message.value("text") == "Where is Pause?" && message.value("consent") == "ask", "chat_wait returns the message with consent ask");

    // A reply with a target link; the link rings the control.
    tool("chat_reply", {{"text", "Use [Pause](evolver-target:global.agentPause) at the bottom of this dock."}});
    check(wait([&] { return view->toPlainText().contains("at the bottom of this dock"); }), "the reply shows as a bubble");
    check(view->toHtml().contains("evolver-target:global.agentPause"), "the bubble carries the target link");
    emit view->anchorClicked(QUrl("evolver-target:global.agentPause"));
    bool ringed = false;
    for (const auto &item : shell.agentOverlay->items()) ringed |= item.id == "global.agentPause";
    check(ringed, "the target link rings Pause in the agent overlay");
    shell.agentOverlay->clear();

    // One issue, then the agent's summary.
    const auto issue = tool("issue_record", {{"target", "global.agentChatSend"}, {"kind", "unusable"},
                                             {"observed", "Route entry: recorded on purpose"}, {"tried", "verify-agent-chat"}});
    check(issue.value("id") == "FIX-001" && issue.value("path") == ledgerPath, "issue_record writes FIX-001 to the route's ledger");
    const auto summary = tool("session_summary", {{"done", QJsonArray{"Pointed at Pause"}}});
    check(summary.value("posted").toBool() && summary.value("recorded").toArray() == QJsonArray{"FIX-001"}, "session_summary posts and lists FIX-001");
    const QString shown = view->toPlainText();
    check(shown.contains("Session summary") && shown.contains("Pointed at Pause") && shown.contains("Recorded for fixing")
              && shown.contains("FIX-001 global.agentChatSend: Route entry: recorded on purpose"),
          "the summary bubble lists the recorded entry");
    Verify::captureWindow(dock, out, "summary");

    // End chat after a later reply: Evolver's summary, kept on view.
    tool("chat_reply", {{"text", "Anything else?"}});
    const QString firstTranscript = chat->transcriptPath();
    shell.findChild<QPushButton *>("agentChatEnd")->click();
    const auto &kept = chat->messages();
    check(kept.size() == 1 && kept[0].summary && kept[0].text.contains("End chat") && kept[0].text.contains("None"),
          "End chat posts Evolver's summary with None and keeps it on view");
    const QByteArray transcript = readAll(firstTranscript);
    check(transcript.count("Session summary") == 2 && chat->session().isEmpty(), "both summaries are in the ended transcript");
    shell.findChild<QPushButton *>("agentChatEnd")->click();
    check(chat->messages().isEmpty(), "a second End chat posts no summary");

    // Revoke after a new issue: Evolver's summary lists it.
    input->setPlainText("Thanks");
    shell.findChild<QPushButton *>("agentChatSend")->click();
    tool("chat_wait", {{"wait_s", 5}});
    tool("chat_reply", {{"text", "You are welcome."}});
    check(tool("issue_record", {{"target", "global.agentStop"}, {"kind", "broken"}, {"observed", "Route entry: second"}}).value("id") == "FIX-002",
          "a second issue is FIX-002");
    shell.findChild<QPushButton *>("agentRevoke")->click();
    const auto &last = chat->messages().last();
    check(last.summary && last.text.contains("Revoke") && last.text.contains("FIX-002 `global.agentStop`") && !last.text.contains("FIX-001"),
          "Revoke posts Evolver's summary with only the new entry");
    check(!shell.automation->listening() && !engine.hasExited(), "Revoke stops listening and keeps the engine");
    Verify::captureWindow(dock, out, "revoke");

    // The ledgers.
    const auto entries = FixLedger(ledgerPath).entries();
    check(entries.size() == 2 && entries[0].session == "agent (chat-route)" && entries[1].target == "global.agentStop",
          "the route's ledger holds both entries for agent (chat-route)");
    check(digest(repoLedger) == repoBefore, "the repository ledger is unchanged");
    return finish();
}
