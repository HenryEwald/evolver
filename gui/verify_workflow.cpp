// Phase 10 acceptance run: the section-3 example journey, end to end, in the
// real GUI against the real isolated engine. Open cube.fe, run ten steps with
// a button, type `r`, see counts and the viewport update, inspect a body, edit
// its target, run again, see the residual update, save a snapshot. The saved
// snapshot is reloaded in the original CLI outside this process; this run
// records the path and the published values that comparison uses.
#include "engine.h"
#include "commandhistory.h"
#include "shell.h"
#include "numberdisplay.h"
#include "viewport.h"
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPointer>
#include <QScopedValueRollback>
#include <QOpenGLContext>
#include <QPlainTextEdit>
#include <QScreen>
#include <QSpinBox>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyWorkflow(Shell &shell, Engine &engine, const QString &directory)
{
    // Pixel evidence is compared in the phase-17 Legacy picture (viewport design VD-5).
    shell.viewport->setPresentation(ViewPresentation::legacy());
    QDir().mkpath(directory);
    QFile checks(directory + "/checks.txt");
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n'; log.flush(); passed &= ok;
    };
    auto wait = [&](auto condition) {
        QElapsedTimer timer; timer.start();
        while (!condition() && !engine.failed && timer.elapsed() < 30000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto type = [&](const QString &text) {
        shell.input->setFocus(); shell.input->setText(text);
        QTest::keyClick(shell.input, Qt::Key_Return);
    };
    auto action = [&](const char *name) { return shell.findChild<QAction *>(name); };
    auto state = [&] { return shell.stateLabel ? shell.stateLabel->text() : QString(); };
    auto value = [&](const char *key) {
        return engine.stateValues.value(QString::fromLatin1(key)).toString();
    };
    auto counts = [&](const char *key) {
        return engine.stateValues.value("counts").toObject()
                     .value(QString::fromLatin1(key)).toString().toULongLong();
    };
    auto body = [&](const char *key) {
        const auto bodies = engine.stateValues.value("bodies").toArray();
        return bodies.isEmpty() ? QString()
             : bodies.at(0).toObject().value(QString::fromLatin1(key)).toString();
    };
    auto residual = [&] {
        return body("volume").toDouble() - body("target_volume").toDouble();
    };
    auto historyText = [&](int row) {
        return shell.historyList && row < shell.historyList->count()
             ? shell.historyList->item(row)->text() : QString();
    };
    auto lastHistory = [&] {
        return shell.historyList && shell.historyList->count()
             ? shell.historyList->item(shell.historyList->count() - 1)->text() : QString();
    };
    auto snapshots = [&] { return engine.geometrySnapshots; };
    auto awaitSnapshot = [&](quint64 before) {
        return wait([&] { return engine.geometrySnapshots > before &&
                                 shell.viewport->hasSnapshot(); });
    };

    // ---- 0. a real window, a real GPU context, a real engine ---------------
    check(QGuiApplication::platformName() == "windows" && shell.windowHandle()->isExposed(),
          "real native Windows window exposed");
    check(shell.viewport->isValid() && shell.viewport->context() &&
          shell.viewport->context()->isValid() && shell.viewport->frames > 0 &&
          shell.viewport->failure.isEmpty(), "actual OpenGL widget drawing");
    log << "GL renderer " << shell.viewport->renderer
        << " version " << shell.viewport->version << '\n';
    const auto renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") &&
          !renderer.contains("llvmpipe") && !renderer.contains("gdi generic") &&
          !renderer.contains("swiftshader"), "hardware GL context, not a rasterizer");

    // The engine is launched with no model for this run, so the journey starts
    // where a user starts: at the startup file-name prompt.
    check(wait([&] { return !engine.inputContext().isEmpty() ||
                            engine.ready; }), "engine reached its first boundary");
    check(engine.inputContext() == "file_name" && engine.boundary != "READY_MAIN",
          "the session starts at the engine's file-name prompt, with no model");
    check(state() == "Ready. No model loaded", "the status bar reports a ready engine without a model");
    log << "state at the file-name prompt: " << state() << '\n';
    check(action("stepAction") && !action("stepAction")->isEnabled() &&
          action("refineAction") && !action("refineAction")->isEnabled() &&
          action("saveSnapshotAction") && !action("saveSnapshotAction")->isEnabled(),
          "model actions are held while the engine waits for a prompt answer");
    check(action("openModelAction") && action("openModelAction")->isEnabled(),
          "Open is available, because the prompt is asking for a model");

    // ---- 1. Open cube.fe ---------------------------------------------------
    const auto cube = QFileInfo("fe/cube.fe").absoluteFilePath();
    const auto spacedDirectory=QFileInfo(directory+"/model files Ω").absoluteFilePath();
    QDir().mkpath(spacedDirectory);
    const auto spacedCube=spacedDirectory+"/cube model.fe";
    QFile::remove(spacedCube);
    check(QFile::copy(cube,spacedCube),"model fixture has spaces and Unicode in its path");
    // Exercise the File/toolbar handler, including its modal dialog. The
    // non-native dialog exposes Qt controls for this automated selection.
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);
    bool selected=false;
    QTimer picker;
    QObject::connect(&picker,&QTimer::timeout,&shell,[&] {
        auto dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        if(!dialog) return;
        if(!selected) {
            dialog->setDirectory(spacedDirectory);
            dialog->selectFile(spacedCube);
            selected=true;
        } else {
            // A shown picker can clear selectFile's initial selection during
            // its asynchronous directory load. Use its production filename
            // input, as a user does, before accepting the real modal handler.
            if (auto name = dialog->findChild<QLineEdit *>("fileNameEdit"))
                name->setText(QFileInfo(spacedCube).fileName());
            QMetaObject::invokeMethod(dialog,"accept",Qt::QueuedConnection);
        }
    });
    picker.start(200);
    action("openModelAction")->trigger();
    picker.stop();
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs,false);
    check(selected && shell.lastDispatched==QDir::fromNativeSeparators(spacedCube),
          "Open dialog submits the complete selected startup path");
    check(wait([&] { return engine.ready; }), "the model loads and reaches READY_MAIN");
    check(wait([&] { return engine.haveState &&
                            engine.stateValues.value("model_present").toBool(); }),
          "the engine publishes a loaded model");
    check(state() == "Ready", "the status bar reports Ready");
    check(counts("facets") == 24 && counts("vertices") == 14 && counts("bodies") == 1,
          "the published counts are the cube's");
    check(value("total_energy") == "6", "the loaded cube's published energy is 6");
    check(awaitSnapshot(0), "the viewport shows the opened model");
    check(historyText(0).contains("cube model.fe") && historyText(0).contains("[Open"),
          "History records the Open with the command actually sent");
    const auto startup=shell.historyRecords.value(0);
    check(startup.kind==CommandHistory::Kind::Startup && startup.outcome=="ok" &&
          startup.session==engine.session && startup.boundary=="READY_MAIN" && startup.execution,
          "startup path recorded once with the engine execution and boundary");
    log << "history row 0: " << historyText(0) << '\n';
    check(shell.recentModels.contains(spacedCube), "the opened model is in the recent list");
    check(wait([&] { return shell.windowTitle() == QFileInfo(spacedCube).fileName() + " - Surface Evolver"; }),
          "the window title names the live model (" + shell.windowTitle() + ")");
    if (auto recent = shell.findChild<QMenu *>("recentModelsMenu"))
        check(!recent->actions().isEmpty() &&
              recent->actions().first()->text().contains("cube model.fe"),
              "the recent-models menu offers it");
    else check(false, "the recent-models menu exists");
    if (auto recent = shell.findChild<QMenu *>("recentModelsMenu")) {
        // A moved or deleted file is marked and is dropped, not sent.
        const auto gone = QDir(directory).absoluteFilePath("no-such-model.fe");
        QFile::remove(gone);
        const auto saved = shell.recentModels;
        shell.recentModels.prepend(gone);
        emit recent->aboutToShow();
        auto first = recent->actions().first();
        check(first->text().startsWith("&1") && first->text().endsWith("(missing)"),
              "a missing recent file is numbered and marked (" + first->text() + ")");
        const auto records = shell.historyRecords.size();
        first->trigger();
        check(!shell.recentModels.contains(gone) && shell.historyRecords.size() == records &&
              !recent->actions().first()->text().contains("no-such-model"),
              "choosing it removes it from the list and sends nothing");
        shell.recentModels = saved;
        emit recent->aboutToShow();
    }
    shell.screen()->grabWindow(shell.winId()).save(directory + "/01-opened.png");

    // ---- 2. run ten steps with a button ------------------------------------
    check(shell.runCount && shell.runCount->value() == 10, "the run count defaults to 10");
    const auto beforeEvolve = snapshots();
    const auto pixelsBefore = shell.viewport->grabFramebuffer();
    check(action("runAction") && action("runAction")->isEnabled(), "Run is enabled");
    action("runAction")->trigger();
    // Phase 11 runs this button through the shared registry, which prefers the
    // explicit `go` over the redefinable single letter `g`.
    check(lastHistory().contains("[Run]  go 10"),
          "History shows the button's actual Evolver command");
    check(wait([&] { return engine.ready; }), "the button's ten iterations complete");
    check(lastHistory().contains("Succeeded") &&
          shell.historyList->item(shell.historyList->count()-1)->toolTip().contains("ok at READY_MAIN"),
          "History records the outcome and boundary the engine reported");
    check(awaitSnapshot(beforeEvolve), "evolving republishes geometry into the viewport");
    QTest::qWait(150);
    check(pixelsBefore != shell.viewport->grabFramebuffer(),
          "the rendered image changed as the cube evolved");
    const double evolvedEnergy = value("total_energy").toDouble();
    log << "energy after the Run button: " << value("total_energy") << '\n';
    check(evolvedEnergy < 6.0 && evolvedEnergy > 0.0,
          "the published energy fell below the loaded cube's 6");
    // Critique F2: the chip reads at the display precision; exactText and the
    // tooltip carry the published decimal.
    check(shell.findChild<QLabel *>("workflowEnergy")->property("exactText").toString() ==
          "Energy " + value("total_energy") &&
          shell.findChild<QLabel *>("workflowEnergy")->text() == "Energy " + NumberDisplay::format(value("total_energy")),
          "the status bar shows the published energy at display precision, exact underneath");

    // ---- 3. type r ---------------------------------------------------------
    const auto beforeRefine = snapshots();
    const auto facetsBefore = counts("facets");
    const auto drawnBefore = quint64(shell.viewport->snapshot().facets.size());
    type("r");
    check(wait([&] { return engine.ready; }), "the typed refinement completes");
    check(counts("facets") == 4 * facetsBefore,
          "the published facet count quadrupled");
    check(shell.findChild<QLabel *>("workflowCounts")->text().contains(
              "/" + QString::number(counts("facets"))),
          "the status bar counts follow the refinement");
    check(awaitSnapshot(beforeRefine), "refinement republishes geometry");
    check(quint64(shell.viewport->snapshot().facets.size()) == 4 * drawnBefore,
          "the viewport draws the refined mesh");
    check(lastHistory().contains("[Console]  r"),
          "a typed command lands in the same History as a button");
    shell.screen()->grabWindow(shell.winId()).save(directory + "/02-refined.png");

    // ---- 4. inspect a body and edit its target -----------------------------
    auto target = shell.findChild<QLineEdit *>("bodyTarget_1");
    check(target != nullptr, "the inspector offers body 1's volume target");
    if (!target) { log << "RESULT FAIL\n"; return 1; }
    check(target->text() == body("target_volume") && target->text() == "1",
          "the target field shows the engine's published value exactly");
    log << "body 1 volume " << body("volume") << " target " << body("target_volume")
        << " residual " << QString::number(residual(), 'g', 17) << '\n';
    check(std::fabs(residual()) < 1e-6, "the constrained volume starts on target");

    target->setFocus();
    target->setText("1.2");
    QTest::keyClick(target, Qt::Key_Return);
    check(lastHistory().contains("[Inspector]  body[1].target := 1.2"),
          "the inspector edit is an ordinary engine command in History");
    check(wait([&] { return engine.ready && body("target_volume").toDouble() == 1.2; }),
          "the engine publishes the new target");
    const double editedResidual = residual();
    log << "residual after the target edit: " << QString::number(editedResidual, 'g', 17)
        << '\n';
    check(std::fabs(editedResidual + 0.2) < 1e-9,
          "the residual is the -0.2 the edit created");
    check(shell.findChild<QLabel *>("workflowResidual")->text()
              .contains("(body 1)"),
          "the status bar reports the volume residual and its body");
    log << "status residual: "
        << shell.findChild<QLabel *>("workflowResidual")->text() << '\n';

    // ---- 5. run again and watch the residual -------------------------------
    action("runAction")->trigger();
    check(wait([&] { return engine.ready; }), "the second Run completes");
    const double settledResidual = residual();
    log << "residual after the second Run: "
        << QString::number(settledResidual, 'g', 17) << '\n';
    check(std::fabs(settledResidual) < std::fabs(editedResidual),
          "evolving moved the volume toward the new target");
    check(shell.findChild<QLabel *>("workflowResidual")->text() !=
          "Volume residual " + QString::number(editedResidual, 'g', 17) + " (body 1)",
          "the status residual updated with it");
    shell.screen()->grabWindow(shell.winId()).save(directory + "/03-retargeted.png");

    // ---- 6. busy and Stop --------------------------------------------------
    type("g 1000000");
    check(wait([&] { return state() == "Running"; }), "a long run reports Running");
    check(!action("stepAction")->isEnabled() && !action("runAction")->isEnabled() &&
          !action("refineAction")->isEnabled() && !action("openModelAction")->isEnabled(),
          "model actions are held while the engine is busy");
    check(action("stopAction")->isEnabled(), "Stop is available while busy");
    action("stopAction")->trigger();
    check(wait([&] { return engine.ready; }), "Stop reaches READY_MAIN cooperatively");
    check(engine.records.join('\n').contains("\"message_type\":\"cancel_ack\"") &&
          engine.records.join('\n').contains("\"outcome\":\"cancelled\""),
          "the stop acknowledgment and the cancelled completion are distinct");
    check(state() == "Ready" && action("runAction")->isEnabled(),
          "the controls come back after Stop");

    // An input-needed state that is not the file-name prompt: the graphics
    // prompt. Model actions must not become an answer to it.
    auto *list=shell.historyList;
    auto findRow=[list](int id) -> QListWidgetItem * {
        for(int i=0;i<list->count();++i)
            if(list->item(i)->data(Shell::historyRecordRole)==QVariant(id)) return list->item(i);
        return nullptr;
    };
    const auto retryId=shell.lastAppliedRow;
    auto *retry=findRow(retryId);
    if(!retry) { check(false,"located cancelled command"); return 1; }
    list->clearSelection();
    retry->setSelected(true);
    emit list->customContextMenuRequested(list->visualItemRect(retry).center());
    QPointer<QMenu> menu=list->findChild<QMenu *>("historyContextMenu");
    QPointer<QAction> again=menu?menu->findChild<QAction *>("historyRunAgain"):nullptr;
    check(again && again->isEnabled(),"a cancelled command can be retried at Ready");
    type("s");
    check(wait([&] { return engine.inputContext() == "graphics"; }),
          "the typed s reaches the engine's graphics prompt");
    check(state() == "Input needed (graphics)",
          "the status bar names the input context");
    check(!action("runAction")->isEnabled() && !action("refineAction")->isEnabled(),
          "model actions are held at the graphics prompt");
    const auto pendingRows=shell.historyRecords.size();
    const auto promptId=engine.promptId();
    int submissions=0,replies=0;
    const auto previous=engine.controlSent;
    QScopedValueRollback restoreObserver(engine.controlSent);
    engine.controlSent=[&](const QJsonObject &frame) {
        const auto type=frame.value("message_type").toString();
        if(type=="submit_input") ++submissions;
        if(type=="prompt_reply") ++replies;
        if(previous) previous(frame);
    };
    check(again && again->isEnabled(),"the earlier Run again action survives the prompt transition");
    if(again) again->trigger();
    if(menu) menu->close();
    if(auto *item=findRow(retryId)) emit list->itemDoubleClicked(item);
    else check(false,"cancelled command remains available");
    check(!submissions && !replies && shell.historyRecords.size()==pendingRows && engine.promptId()==promptId &&
          !engine.inputContext().isEmpty(),"neither History gesture answers the graphics prompt");
    const auto graphicsPrompt=shell.currentPrompt();
    auto stale=graphicsPrompt;
    ++stale.session;
    auto wrongExecution=graphicsPrompt;
    ++wrongExecution.execution;
    auto wrongPrompt=graphicsPrompt;
    ++wrongPrompt.id;
    auto wrongContext=graphicsPrompt;
    wrongContext.context="file_name";
    check(!shell.dispatch("q","Console") && !shell.dispatchAnswer("q","test",stale) &&
          !shell.dispatchAnswer("q","test",wrongExecution) &&
          !shell.dispatchAnswer("q","test",wrongPrompt) &&
          !shell.dispatchAnswer("q","test",wrongContext) &&
          !submissions && !replies && shell.historyRecords.size()==pendingRows,
          "ordinary commands and mismatched session, execution, prompt or context send nothing");
    type("q");
    check(replies==1 && !submissions && shell.historyRecords.size()==pendingRows+1,
          "the deliberate answer sends exactly one reply and records one row");
    check(wait([&] { return engine.ready; }), "q leaves the graphics prompt");

    const auto answer=shell.historyRecords.value(shell.lastAppliedRow);
    const auto commandRow=shell.historyRecords.value(answer.group);
    check(answer.kind==CommandHistory::Kind::Reply && answer.command=="q" && answer.prompt &&
          answer.id!=answer.group && answer.execution==commandRow.execution && answer.request==commandRow.request &&
          answer.boundary=="READY_MAIN" && answer.outcome==commandRow.outcome,
          "graphics answer and opening command share request, execution and completion");
    const auto readyRows=shell.historyRecords.size();
    const auto readySubmissions=submissions;
    check(!shell.dispatchAnswer("q","test",graphicsPrompt),"an expired answer cannot become a main command");
    QListWidgetItem missing;
    missing.setData(Qt::UserRole,"print 123");
    emit list->itemDoubleClicked(&missing);
    for(int id:{answer.id,startup.id}) {
        if(auto *item=findRow(id)) emit list->itemDoubleClicked(item);
        else check(false,"located context-only row");
    }
    check(engine.ready && replies==1 && submissions==readySubmissions && shell.historyRecords.size()==readyRows,
          "History refuses missing records, stored replies and startup paths as standalone commands");
    // ---- 7. save a snapshot ------------------------------------------------
    const auto dumped = QDir(directory).absoluteFilePath("journey-cube.dmp");
    QFile::remove(dumped);
    check(shell.saveSnapshot(dumped), "Save snapshot submits a dump command");
    check(lastHistory().contains("[Save snapshot]  dump "),
          "History shows the dump command actually sent");
    check(wait([&] { return engine.ready; }), "the dump completes at a boundary");
    check(wait([&] { return QFileInfo(dumped).size() > 0; }),
          "the snapshot file exists on disk");
    log << "snapshot file: " << QDir::toNativeSeparators(dumped)
        << " bytes " << QFileInfo(dumped).size() << '\n';

    // The values the CLI reload is compared against, recorded verbatim.
    const auto energy = value("total_energy");
    QFile summary(directory + "/journey-values.txt");
    if (summary.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&summary);
        out << "snapshot " << QDir::toNativeSeparators(dumped) << '\n'
            << "total_energy " << energy << '\n'
            << "total_area " << value("total_area") << '\n'
            << "vertices " << counts("vertices") << '\n'
            << "edges " << counts("edges") << '\n'
            << "facets " << counts("facets") << '\n'
            << "bodies " << counts("bodies") << '\n'
            << "body1_volume " << body("volume") << '\n'
            << "body1_target " << body("target_volume") << '\n'
            << "body1_pressure " << body("pressure") << '\n';
    }
    log << "published energy at the snapshot: " << energy << '\n';

    // ---- 8. reopen from the recent list, this time through `load` ----------
    const auto beforeReopen = engine.stateGeneration;
    if (auto recent = shell.findChild<QMenu *>("recentModelsMenu")) {
        recent->actions().first()->trigger();
        check(wait([&] { return engine.ready && engine.stateGeneration > beforeReopen; }),
              "the recent entry reloads the model at READY_MAIN");
        check(lastHistory().contains("[Open]  load \""),
              "the READY_MAIN route is the engine's own load command");
        check(counts("facets") == 24 && value("total_energy") == "6",
              "the reopened model is the original cube again");
    }

    auto promptCase=[&](const QString &command,const QString &context,const QString &reply) {
        const auto opening=shell.historyRecords.size();
        const auto before=replies;
        type(command);
        if(!wait([&] { return engine.inputContext()==context || engine.ready; }) ||
           engine.inputContext()!=context) return false;
        const auto expected=shell.currentPrompt();
        if(shell.dispatchAnswer("q","stale",graphicsPrompt) || replies!=before ||
           shell.historyRecords.size()!=opening+1) return false;
        type(reply);
        if(!wait([&] { return engine.ready; })) return false;
        const auto row=shell.historyRecords.value(opening+1);
        return replies==before+1 && row.group==opening && row.kind==CommandHistory::Kind::Reply &&
            row.command==reply && row.prompt==expected.id && row.execution==expected.execution &&
            row.context==context && row.outcome=="ok" && shell.historyRecords.at(opening).outcome=="ok";
    };
    check(promptCase("printf \"first ","continuation","second\""),
          "continuation rejects the old graphics answer and completes the original command");
    check(promptCase("i1_prompt := { pause; print 78101 }; i1_prompt","other",""),
          "a procedure accepts a blank Console answer in its own execution");
    Shell::Receipt opening,replyReceipt;
    int deliveries=0;
    bool settled=true;
    auto observe=[&](Shell::Receipt receipt,const CommandHistory::Record &row) {
        ++deliveries;
        settled=settled && receipt.session==opening.session && receipt.request==opening.request &&
            receipt.group==opening.row && receipt.row==row.id && row.execution!=0 &&
            row.outcome=="ok" && shell.historyRecords.at(replyReceipt.row).outcome=="ok";
    };
    check(shell.dispatch("i1_prompt","Console",&opening,observe) &&
          wait([&] { return engine.inputContext()=="other"; }) &&
          shell.dispatchAnswer("","Console",shell.currentPrompt(),&replyReceipt,observe) &&
          replyReceipt.group==opening.row && replyReceipt.row==opening.row+1 &&
          wait([&] { return engine.ready && deliveries==2; }) && settled,
          "both receipts see the settled prompt group with one request and bound execution");
    Shell::Receipt refused=replyReceipt;
    check(!shell.dispatchAnswer("q","stale",graphicsPrompt,&refused,observe) &&
          refused.row==-1 && deliveries==2,"a stale reply clears its receipt without a subscription");
    check(shell.viewport->failure.isEmpty(), "no OpenGL failure during the journey");
    QTest::qWait(300);
    shell.screen()->grabWindow(shell.winId()).save(directory + "/04-window.png");
    shell.viewport->grabFramebuffer().save(directory + "/04-viewport.png");
    QFile history(directory + "/history.txt");
    if (history.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&history);
        for (int i = 0; shell.historyList && i < shell.historyList->count(); ++i)
            out << shell.historyList->item(i)->text() << '\n';
    }
    for (const auto &pair : {qMakePair("stdout.txt", engine.stdoutBytes),
                             qMakePair("stderr.txt", engine.stderrBytes)}) {
        QFile file(directory + "/" + pair.first);
        if (file.open(QIODevice::WriteOnly)) file.write(pair.second);
    }
    QFile events(directory + "/events.jsonl");
    if (events.open(QIODevice::WriteOnly))
        events.write((engine.records.join('\n') + "\n").toUtf8());

    shell.close();
    check(wait([&] { return engine.finished; }), "clean shutdown and child exit");
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
