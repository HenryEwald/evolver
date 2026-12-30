// D-297 Task 53: a tutorial an agent makes, through a real relay attach at Only
// explain. A scripted client searches, reads, drafts with one mistake, fixes it
// and offers it. The user starts it on the open model; the client can neither
// start it nor operate its steps. Then Save, a second offer and the end of the
// session. No OS input.
#include "appsettings.h"
#include "assist/chatqueue.h"
#include "automation.h"
#include "automationpreferences.h"
#include "engine.h"
#include "learn/learnwindow.h"
#include "learn/progress.h"
#include "mcp/discovery.h"
#include "mcp/toolregistry.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/player.h"
#include "verify_learnwalk.h"
#include "verifycapture.h"

#include <QAction>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLayout>
#include <QLocalSocket>
#include <QPushButton>
#include <QRadioButton>
#include <QTextStream>
#include <QTimer>
#include <QtTest/QTest>

int verifyLearnAgent(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    int number = 0;
    auto check = [&](bool ok, const QString &what) {
        passed &= ok;
        log << (ok ? "PASS " : "FAIL ") << ++number << ". " << what << '\n';
        log.flush();
        return ok;
    };
    auto wait = [](auto done, int limit = 20000) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(10);
        return bool(done());
    };
    auto finish = [&] {
        log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
        log.flush();
        return passed ? 0 : 1;
    };
    auto ready = [&] { return wait([&] { return engine.ready && engine.haveState && !engine.busy() && !shell.checkpointPending && !shell.restorePending; }); };
    auto &player = *shell.tutorial;
    using State = Tutorial::Session::State;
    auto at = [&](int step) { return player.session().state() == State::Active && player.session().current() == step; };

    check(ready() && shell.dispatch("g 5", "Console") && ready(), "the user's model is evolved");
    check(player.practiceRoot.startsWith(out.absolutePath()), "the route has its own tutorials folder");
    const QString project = out.absoluteFilePath("project");
    QDir().mkpath(project);
    {
        auto settings = appSettings();
        AutomationPreferences p;
        p.allowAttach = true;
        p.projectFolders = {project};
        p.fixLedger = out.absoluteFilePath("fix-ledger.md");
        QString why;
        check(settings.fileName().startsWith(out.absolutePath()) && writeAutomationPreferences(settings, p, &why), "private automation preferences " + why);
    }
    shell.setProperty("automationDiscoveryDirectory", out.absoluteFilePath("agents"));
    shell.configureAutomation();
    if (!check(shell.automation && shell.automation->listening() && shell.chat, "automation listens")) return finish();
    shell.chat->transcriptFolder = out.filePath("chat");
    const auto records = Mcp::discoverAgents(out.absoluteFilePath("agents"));
    if (!check(records.size() == 1, "discovery record published")) return finish();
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
    send({{"evolver_attach", 1}, {"token", records[0].token}, {"client", "learn-route"}});
    check(receive().value("accepted").toBool(), "the client attaches with consent");
    consent.stop();
    shell.setProperty("assistConsent", "explain");
    int request = 0;
    auto rpc = [&](const QString &method, const QJsonObject &params) {
        send({{"jsonrpc", "2.0"}, {"id", ++request}, {"method", method}, {"params", params}});
        for (;;) {
            const auto message = receive();
            if (message.isEmpty() || message.value("id") == request) return message.value("result").toObject();
        }
    };
    struct Reply { QJsonObject data; QString text; bool error; };
    auto tool = [&](const QString &name, const QJsonObject &args = {}) {
        const auto r = rpc("tools/call", {{"name", name}, {"arguments", args}});
        return Reply{Mcp::callResultData(r), QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Compact)).left(500), r.value("isError").toBool()};
    };
    auto offerState = [&] { return tool("tutorial_state").data.value("offer").toObject(); };
    auto act = [&](const QString &id, const QString &action = "trigger") { return tool("ui_act", {{"target", id}, {"action", action}}); };
    rpc("initialize", {{"protocolVersion", "2025-11-25"}, {"capabilities", QJsonObject{}}, {"clientInfo", QJsonObject{{"name", "learn-route"}, {"version", "1"}}}});

    // Search and read.
    const auto found = tool("learn_search", {{"query", "refine the mesh"}, {"kind", "tutorial"}});
    const auto first = found.data.value("matches").toArray().first().toObject();
    const auto read = rpc("resources/read", {{"uri", first.value("uri")}}).value("contents").toArray().first().toObject().value("text").toString();
    check(!first.isEmpty() && read.contains("\"library\""), "learn_search finds " + first.value("id").toString() + " and its steps can be read");

    // Draft with one mistake, fix, offer.
    auto lesson = [](const QString &title, const QString &target, const QJsonValue &practice) {
        return QJsonObject{
            {"format_version", 3}, {"kind", "evolver-tutorial"}, {"id", "agent-made"}, {"title", title}, {"level", "basic"}, {"minutes", 3},
            {"practice", practice}, {"modules", QJsonArray{"refine", "ask", "end"}},
            {"library", QJsonObject{
                {"refine", QJsonObject{{"kind", "action"}, {"workspace", "Evolve"}, {"target", target}, {"complete", "engine.refineSucceeded"},
                                       {"title", "Refine once"}, {"text", "Choose Refine. It splits every edge in two."}}},
                {"ask", QJsonObject{{"kind", "quiz"}, {"workspace", "Evolve"}, {"title", "What changed"}, {"text", "Look at the mesh."},
                                    {"quiz", QJsonObject{{"type", "single"}, {"question", "What did Refine change?"},
                                                         {"choices", QJsonArray{QJsonObject{{"text", "The number of facets"}, {"correct", true}},
                                                                                QJsonObject{{"text", "The volume"}, {"feedback", "The secret reason."}}}},
                                                         {"explanation", "Each facet became four."}}}}},
                {"end", QJsonObject{{"kind", "recap"}, {"workspace", "Evolve"}, {"title", "Done"}, {"text", "You refined your model."}, {"complete", "continue"}}}}}};
    };
    const QString title = "Refine <b>your</b> model";
    const auto faulty = lesson(title, "control:evolve.refin", "own");
    const auto draft = tool("lesson_draft", {{"lesson", faulty}});
    const auto problem = draft.data.value("problems").toArray().first().toObject();
    check(!draft.data.value("passes").toBool(true) && problem.value("step") == "refine" && problem.value("field") == "target" && !problem.value("fix").toString().isEmpty(),
          "lesson_draft names the mistake: " + problem.value("problem").toString());
    check(tool("lesson_offer", {{"lesson", faulty}}).error && offerState().isEmpty(), "a tutorial with a mistake is not offered");
    const auto fixed = lesson(title, "control:evolve.refine", "own");
    check(tool("lesson_draft", {{"lesson", fixed}}).data.value("passes").toBool(), "the corrected one passes");
    if (auto *dock = shell.findChild<QDockWidget *>("agentDock")) dock->hide();
    const auto offered = tool("lesson_offer", {{"lesson", fixed}, {"based_on", QJsonArray{first.value("id")}}, {"note", "Made for the model you have open."}});
    auto *card = shell.findChild<QWidget *>("agentLessonCard");
    if (!check(!offered.error && offered.data.value("offer_id") == "offer-1" && card && wait([&] { return card->isVisible(); }, 3000),
               "it is offered at Only explain, and its card shows: " + offered.text)) return finish();
    auto text = [&](const char *name) { auto *l = card->findChild<QLabel *>(name); return l && l->isVisible() ? l->text() : QString(); };
    auto button = [&](const char *name) { return card->findChild<QPushButton *>(name); };
    check(text("agentLessonMade") == "Made for you" && text("agentLessonTitle") == title && card->findChild<QLabel *>("agentLessonTitle")->textFormat() == Qt::PlainText
              && text("agentLessonFacts").startsWith("3 steps") && text("agentLessonFacts").contains("3 min")
              && text("agentLessonNote") == "Made for the model you have open.",
          "the card has the title as plain text, 3 steps, 3 min and the note");
    check(text("agentLessonWorksOn").contains("your open model; a checkpoint is saved first") && text("agentLessonBasedOn").contains("evolver-learn:" + first.value("id").toString()),
          "it says what it works on and links to the tutorial it is based on");
    // Every line at its full height, and the buttons inside the card.
    QString cut;   // what does not fit
    auto fits = [&] {
        cut.clear();
        QTest::qWait(700);
        for (auto *l : card->findChildren<QLabel *>())
            if (l->isVisible() && l->hasHeightForWidth() && l->height() < l->heightForWidth(l->width())) cut += QString(" %1 %2 of %3").arg(l->objectName()).arg(l->height()).arg(l->heightForWidth(l->width()));
        auto placed = [&](const char *name) {
            auto *w = card->findChild<QWidget *>(name);
            return QRect(w->mapTo(card, QPoint()), w->size());
        };
        if (auto *chips = shell.findChild<QWidget *>("agentChatContext"); chips->mapTo(&shell, QPoint()).y() < card->mapTo(&shell, QPoint(0, card->height())).y()
            || chips->height() < chips->layout()->heightForWidth(chips->width())) cut += " chips";
        const QRect details = placed("agentLessonScroll"), status = placed("agentLessonStatus"), start = placed("agentLessonStart");
        if (details.intersects(start) || (!text("agentLessonStatus").isEmpty() && (details.intersects(status) || status.intersects(start)))) cut += " overlap";
        for (const char *name : {"agentLessonStart", "agentLessonSave"}) {
            auto *b = button(name);
            if (b->height() < b->sizeHint().height() || !card->rect().contains(QRect(b->mapTo(card, QPoint()), b->size()))) cut += QString(" ") + name;
        }
        return cut.isEmpty();
    };
    const bool whole = fits();
    check(whole, "nothing on the card is cut off:" + cut);
    Verify::captureWindow(&shell, out, "offered");

    // The agent cannot start or save it, at any level.
    check(offerState().value("state") == "offered" && !tool("tutorial_state").data.value("active").toBool(), "tutorial_state says offered");
    check(act("global.agentLessonStart").error, "Only explain refuses to press Start");
    shell.setProperty("assistConsent", "edit");
    const auto start = act("global.agentLessonStart"), save = act("global.agentLessonSave"), learn = act("global.learnStart");
    check(start.error && start.text.contains("only the user starts") && save.error && save.text.contains("only the user saves") && learn.error
              && learn.text.contains("only the user starts") && !player.active() && !offerState().value("saved").toBool(),
          "nor can it press Start or Save when it may change things");

    // The user starts it on the open model.
    const QString mine = shell.loadedModelPath;
    QTest::mouseClick(button("agentLessonStart"), Qt::LeftButton);
    check(player.savingCheckpoint() && wait([&] { return at(0); }) && player.onOwnModel() && !player.ownCheckpoint().isEmpty() && shell.loadedModelPath == mine,
          "Start saves a checkpoint and shows step 1 on the open model");
    check(ready(), "the engine is ready");
    auto now = offerState();
    check(now.value("state") == "started" && now.value("step") == 1 && wait([&] { return text("agentLessonStatus") == "Step 1 of 3."; }, 3000)
              && !button("agentLessonStart")->isEnabled(), "tutorial_state and the card say step 1");
    const auto refine = act("evolve.refine"), primary = act("global.tutorialCardPrimary");
    check(refine.error && refine.text.contains("the learner operates it") && primary.error && primary.text.contains("the learner presses it") && at(0)
              && player.session().completedCount() == 0, "the agent cannot operate the step's control or go on: " + refine.text);
    check(tool("lesson_offer", {{"lesson", fixed}}).error && offerState().value("id") == "offer-1", "nor replace the tutorial while the user is in it");
    Verify::captureWindow(&shell, out, "started");
    check(!tool("tutorial_note", {{"kind", "help_used"}}).error && tool("tutorial_state").data.value("step").toObject().value("with_help").toBool(),
          "its help is counted");
    auto *refineAction = shell.findChild<QAction *>("refineAction");
    if (refineAction) refineAction->trigger();
    check(refineAction && wait([&] { return at(1) || player.session().completedCount() == 1; }) && ready(), "the user refines, which completes the step");
    if (at(0)) player.continueStep();
    check(at(1), "step 2 follows");

    // The question: the agent sees no answer and cannot check it.
    const auto state = tool("tutorial_state");
    const QByteArray seen = QJsonDocument(state.data).toJson();
    check(state.data.value("step").toObject().value("quiz").toObject().value("options").toArray().size() == 2 && !seen.contains("secret")
              && !seen.contains("became four") && !seen.contains("correct"), "the agent sees the question without its answer");
    check(act("global.tutorialQuizCheck").error && act("global.tutorialCardPrimary").error && at(1) && !player.quizPassed(), "and cannot press Check answer");
    auto *choice = player.card()->findChild<QAbstractButton *>("tutorialQuizChoice_0");
    if (choice) QTest::mouseClick(choice, Qt::LeftButton, {}, QPoint(10, choice->height() / 2));
    check(choice && player.checkQuizAnswer() && player.quizPassed() && player.continueStep() && at(2), "the user answers");
    check(player.continueStep() && wait([&] { return player.session().state() == State::Finished; }, 3000), "and finishes");
    now = offerState();
    check(now.value("state") == "finished" && !now.contains("step") && wait([&] { return text("agentLessonStatus") == "Finished."; }, 3000)
              && button("agentLessonStart")->text() == "Start again" && button("agentLessonStart")->isEnabled(), "tutorial_state and the card say finished");
    const QString id = now.value("lesson").toString();
    player.close();
    check(offerState().value("state") == "finished" && Learn::progress().state(id) == Learn::Progress::State::Finished, "also after it is closed");

    // Save puts it in the library, where the session's end leaves it.
    const QString kept = player.practiceRoot + "/library/" + id + "/lesson.json";
    check(!QFile::exists(kept), "until now it is not in the library");
    QTest::mouseClick(button("agentLessonSave"), Qt::LeftButton);
    check(QFile::exists(kept) && !button("agentLessonSave")->isEnabled() && text("agentLessonStatus").contains("My tutorials") && offerState().value("saved").toBool(),
          "Save puts it in My tutorials");
    Verify::captureWindow(&shell, out, "saved");

    // A second offer, which runs on a practice copy, takes its place.
    const auto second = lesson("Refine a cube", "control:evolve.refine", "evolve-predict");
    check(tool("lesson_offer", {{"lesson", second}}).data.value("offer_id") == "offer-2" && text("agentLessonTitle") == "Refine a cube"
              && text("agentLessonWorksOn").contains("a practice copy") && button("agentLessonStart")->text() == "Start"
              && text("agentLessonBasedOn").contains("evolver-learn:evolve-predict"), "a second offer takes its place");
    shell.chat->endSession();
    check(!card->isVisible() && offerState().isEmpty(), "End chat drops an offer that is not saved");
    check(QFile::exists(kept), "and leaves the saved tutorial");

    // Started, and then the client goes away: it can be finished and saved.
    check(tool("lesson_offer", {{"lesson", second}}).data.value("offer_id") == "offer-3", "a third offer");
    QTest::mouseClick(button("agentLessonStart"), Qt::LeftButton);
    check(wait([&] { return at(0); }) && ready() && !player.onOwnModel() && !player.practiceCopy().isEmpty() && shell.loadedModelPath != mine, "it starts on a practice copy");
    const QString third = offerState().value("lesson").toString();
    socket.disconnectFromServer();
    check(wait([&] { return shell.automation->client().isEmpty() && text("agentLessonStatus").contains("session has ended"); }, 5000) && card->isVisible() && at(0),
          "the client leaves: the tutorial goes on and its card stays");
    const bool still = fits();
    check(still, "nor with a longer status:" + cut);
    Verify::captureWindow(&shell, out, "ended");
    player.close();
    check(wait([&] { return !card->isVisible(); }, 3000) && Learn::progress().record(third).isEmpty()
              && !QFile::exists(player.practiceRoot + "/library/" + third + "/lesson.json"), "closed, the offer is gone with its record");
    shell.showLearn("mine");
    QTest::qWait(300);
    Verify::captureWindow(shell.learnWindow, out, "mine");
    shell.learnWindow->hide();
    return finish();
}
