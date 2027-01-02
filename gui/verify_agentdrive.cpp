// D-258 Task 22: route --verify-agent-drive (plan section 4.4).
//
// A fake agent client drives the real window with the real engine through
// the assist tools, called in process; no OS input and no automation attach.
//   1. Only explain refuses ui_act and ui_plan_propose with the reason and
//      changes nothing.
//   2. Design: on the tank ring template, plan "Add Vane 3" (a Plate wall,
//      40 x 38 x 2 mm, rotated 90 degrees about Z) is approved on its card
//      and driven step by step: the workspace switch, Create Plate, the
//      dialog fields, OK, role Wall, Rotate, its angle, OK and Checks. The
//      document has the plate, the plan is one Design Undo entry "Agent: Add
//      Vane 3" that undoes and redoes the whole plate, and Checks ran.
//   3. Editor: editor_propose shows a proposal; Accept changes the line and
//      the poll says accepted after Check ran.
//   4. Evolve: an approved plan runs ten iterations through the Run action;
//      History lists the command tagged [agent]; the agent pointer went to
//      the toolbar Run button (FIX-023) and the Design Checks dock stayed in
//      Design (FIX-022).
//   5. Esc in the middle of plan "Add Vane 4" ends and undoes its macro and
//      the plan's later steps are refused.
//   6. Menus and radio buttons (FIX-499, FIX-502): a command that only a menu
//      has runs, and is refused without consent, when disabled (with the
//      reason) and when its menu is hidden; an acceleration model is selected.
//   The OS cursor never moves.
#include "engine.h"
#include "commandhistory.h"
#include "shell.h"
#include "assist/agentdrive.h"
#include "assist/agentoverlay.h"
#include "assist/assisthostimpl.h"
#include "assist/chatqueue.h"
#include "assist/ghostpointer.h"
#include "assist/uiinventory.h"
#include "settings/settingrow.h"
#include "settings/settingsstore.h"
#include "settings/settingswindow.h"
#include "fluid/fluiddesign.h"
#include "fluid/templates.h"
#include "help/controlhelp.h"
#include "help/controllocator.h"
#include "actions.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "mcp/assisthost.h"
#include "mcp/tools_assist.h"
#include "verifycapture.h"
#include "verify_osinput.h"
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QJsonArray>
#include <QJsonDocument>
#include <QInputDialog>
#include <QKeyEvent>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QTextStream>
#include <QTimer>
#include <QUndoStack>
#include <QWindow>
#include <QtTest/QTest>
#include <algorithm>
#include <memory>
#include <optional>

int verifyAgentDrive(Shell &shell, Engine &engine, const QString &directory)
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
        return ok;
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
        shell.setProperty("assistConsent", QVariant());
        log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
        log.flush();
        return passed ? 0 : 1;
    };

    check(wait([&] { return engine.ready && !engine.busy() && engine.haveState; }), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    Assist::ChatQueue *chat = shell.chat;
    if (!check(chat && shell.agentOverlay, "Shell owns the chat and the agent overlay")) return finish();
    chat->transcriptFolder = out.filePath("chat");
    // FIX-029: count synthesized mouse input instead of comparing two desktop
    // cursor samples, which the user's own mouse also changes.
    VerifyOsInput::Watch osInput;

    // The fake client: the assist tools over the real GUI host. A call waits
    // for its reply with the event loop running.
    auto host = Assist::makeAssistHost(shell);
    Mcp::ToolRegistry tools;
    tools.setEnabledToolsets({"assist"});
    Mcp::registerAssistTools(tools, host.get());
    auto call = [&](const QString &name, const QJsonObject &args) {
        auto reply = std::make_shared<std::optional<Mcp::ToolResult>>();
        const auto *tool = tools.find(name);
        if (!tool) return Mcp::ToolResult{{{"error", "no tool " + name}}, "no tool " + name, {}, true};
        tool->handler(args, Mcp::ToolContext{}, [reply](const Mcp::ToolResult &r) { *reply = r; });
        wait([&] { return reply->has_value(); }, 25000);
        return reply->has_value() ? **reply : Mcp::ToolResult{{{"error", "no reply"}}, "no reply", {}, true};
    };
    auto error = [](const Mcp::ToolResult &r) { return r.structured.value("error").toString(); };
    auto approveButton = [&] { return shell.findChild<QPushButton *>("agentPlanApprove"); };
    // Proposes a plan, presses Approve and watch on its card, and returns its id.
    auto approvedPlan = [&](const QString &title, const QJsonArray &steps) {
        const auto proposed = call("ui_plan_propose", {{"title", title}, {"steps", steps}, {"wait_s", 0}});
        const QString id = proposed.structured.value("plan_id").toString();
        auto *card = shell.findChild<QFrame *>("agentPlanCard");
        const bool shown = wait([&] { return card && card->isVisible() && approveButton() && approveButton()->isVisible(); }, 3000);
        if (approveButton()) approveButton()->click();
        QTest::qWait(100);
        const auto polled = call("ui_plan_propose", {{"plan_id", id}, {"wait_s", 0}});
        check(!proposed.isError && shown && polled.structured.value("choice") == "approved" && chat->plans.gate.hasPlan(id),
              QString("plan \"%1\" shows its card with %2 steps and Approve and watch approves it (%3)").arg(title).arg(steps.size()).arg(id));
        return id;
    };
    auto step = [](const QString &text, const QJsonObject &args) {
        return QJsonObject{{"text", text}, {"tool", "ui_act"}, {"args", args}};
    };
    // Runs a plan's ui_act steps in order; stops at the first refusal.
    auto drive = [&](const QJsonArray &steps, const QString &planId, int count) {
        QStringList failures;
        for (int i = 0; i < count && i < steps.size(); ++i) {
            QJsonObject args = steps[i].toObject().value("args").toObject();
            args["plan_id"] = planId;
            const auto r = call("ui_act", args);
            note(QString("step %1 %2 %3: %4").arg(i + 1).arg(args.value("action").toString(), args.value("target").toString(),
                                                     r.isError ? "refused " + error(r) : r.summary));
            if (r.isError) {
                failures << QString("%1: %2").arg(i + 1).arg(error(r));
                break;
            }
            QTest::qWait(150);
        }
        return failures;
    };

    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(200);

    // 1. Only explain refuses with the reason.
    shell.setProperty("assistConsent", "explain");
    const auto explainAct = call("ui_act", {{"target", "design"}, {"action", "go_to_workspace"}});
    const auto explainPlan = call("ui_plan_propose", {{"title", "No"}, {"steps", QJsonArray{step("Open Design", {{"target", "design"}, {"action", "go_to_workspace"}})}}, {"wait_s", 0}});
    check(explainAct.isError && error(explainAct).contains("Only explain") && explainPlan.isError
              && error(explainPlan).contains("Only explain") && shell.workspace() == Shell::Workspace::Evolve,
          "Only explain refuses ui_act and ui_plan_propose with the reason and the workspace stays Evolve");
    note(error(explainAct));
    shell.setProperty("assistConsent", "ask");

    // D-275 Task 30: Settings rows in the inventory, and a settings change at
    // Ask without an approved plan is refused with the consent prompt.
    {
        shell.openSettingsLink("evolver-settings:theme");
        auto *window = shell.settingsWindow;
        auto *row = window ? dynamic_cast<SettingRow *>(window->findChild<QFrame *>("settingRow_theme")) : nullptr;
        wait([&] { return row && row->isVisible(); }, 3000);
        QJsonObject theme;
        int total = 0;
        for (int offset = 0; offset < 2000; offset += 200) {
            const auto inventory = call("ui_inventory", {{"offset", offset}, {"limit", 200}});
            total = inventory.structured.value("total").toInt();
            for (const auto &control : inventory.structured.value("controls").toArray())
                if (control.toObject().value("setting").toObject().value("key") == "theme") theme = control.toObject().value("setting").toObject();
            if (!inventory.structured.contains("next_offset")) break;
        }
        check(theme.value("agent_writable").toBool() && theme.value("scope") == "application" && theme.value("title") == "Theme"
                  && theme.contains("value"),
              "ui_inventory names the theme row: key, title, scope, value and agent_writable (total "
                  + QString::number(total) + ", window " + QString(row && row->isVisible() ? "shown" : "hidden") + ")");
        const QString before = shell.settingsStore->value("theme").toString();
        const QString panelBefore = shell.settingsStore->value("tutorials/presentation").toString();
        const auto askAct = call("ui_act", {{"target", "global.tutorialPanelAction"}, {"action", "toggle"}});
        check(askAct.isError && error(askAct).contains("Ask before each change") && shell.settingsStore->value("theme").toString() == before
                  && shell.settingsStore->value("tutorials/presentation").toString() == panelBefore,
              "at Ask a settings change without an approved plan is refused with the consent prompt: " + error(askAct));
        if (window) window->hide();
    }

    // 2. Design: plan "Add Vane 3" on the tank ring template.
    QString templateResource;
    for (const auto &t : Fluid::templateLibrary())
        if (QFileInfo(t.resource).completeBaseName() == "09-tank-ring") templateResource = t.resource;
    QString why;
    if (!check(!templateResource.isEmpty() && shell.newDesignFromTemplate(templateResource, &why),
               "the tank ring template opens as a new design " + why))
        return finish();
    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(300);
    const Fluid::FluidDesign templateDesign = shell.design;
    const int undoBase = shell.designUndo.count();
    check(std::any_of(templateDesign.features.cbegin(), templateDesign.features.cend(),
                      [](const Fluid::Feature &f) { return f.kind == Fluid::FeatureKind::CylinderTank; })
              && undoBase == 0,
          "the template has a cylindrical tank and an empty Design Undo");

    const QJsonArray vane3{
        step("Open the Design workspace", {{"target", "design"}, {"action", "go_to_workspace"}}),
        step("Create a Plate; a Plate is always a wall", {{"target", "design.create_4"}, {"action", "trigger"}}),
        step("Width 40 mm", {{"target", "design.commandField_width"}, {"action", "set"}, {"value", "40"}}),
        step("Depth 38 mm", {{"target", "design.commandField_depth"}, {"action", "set"}, {"value", "38"}}),
        step("Thickness 2 mm", {{"target", "design.commandField_thickness"}, {"action", "set"}, {"value", "2"}}),
        step("OK", {{"target", "design.commandDialogOk"}, {"action", "trigger"}}),
        step("Role Wall", {{"target", "design.role_wall"}, {"action", "trigger"}}),
        step("Rotate the plate", {{"target", "design.rotate"}, {"action", "trigger"}}),
        step("90 degrees about Z", {{"target", "design.commandField_degrees"}, {"action", "set"}, {"value", "90"}}),
        step("OK", {{"target", "design.commandDialogOk"}, {"action", "trigger"}}),
        step("Run Checks", {{"target", "design.checks"}, {"action", "trigger"}})};
    const QString plan3 = approvedPlan("Add Vane 3", vane3);
    Verify::captureWindow(&shell, out, "plan-add-vane-3");
    const QStringList failures3 = drive(vane3, plan3, vane3.size());
    check(failures3.isEmpty(), "all eleven steps of \"Add Vane 3\" ran and read back" + (failures3.isEmpty() ? QString() : ": " + failures3.join("; ")));

    const Fluid::Feature *vane = nullptr;
    for (const auto &f : shell.design.features)
        if (f.kind == Fluid::FeatureKind::Plate && !templateDesign.feature(f.id)) vane = &f;
    if (vane)
        note(QString("plate %1: width %2 depth %3 thickness %4 rotation %5 about (%6, %7, %8)")
                 .arg(vane->name, vane->dims.value("width"), vane->dims.value("depth"), vane->dims.value("thickness"),
                      vane->rotationDegrees, vane->rotationAxis.x, vane->rotationAxis.y, vane->rotationAxis.z));
    check(vane && shell.design.features.size() == templateDesign.features.size() + 1 && vane->role == Fluid::Role::Wall
              && vane->dims.value("width") == "40" && vane->dims.value("depth") == "38" && vane->dims.value("thickness") == "2"
              && vane->rotationDegrees.toDouble() == 90 && vane->rotationAxis.z.toDouble() == 1,
          "the document has one new Plate wall, 40 x 38 x 2 mm, rotated 90 degrees about Z");
    check(shell.workspace() == Shell::Workspace::Design && !Assist::agentRunActive(shell) && Assist::ghostPointer(shell),
          "the plan ended in Design, its macro is closed and the agent pointer was used");
    check(shell.designUndo.count() == undoBase + 1 && shell.designUndo.undoText() == "Agent: Add Vane 3",
          "the plan is one Design Undo entry: " + shell.designUndo.undoText());
    auto *checksDock = shell.findChild<QDockWidget *>("designChecksDock");
    auto *checksPanel = shell.findChild<QWidget *>("designChecksPanel");
    auto *checksChip = shell.findChild<QPushButton *>("designChecksChip");
    check(checksDock && checksDock->isVisible() && checksPanel && !checksPanel->children().isEmpty() && checksChip
              && !checksChip->text().isEmpty(),
          "Checks ran: the Checks panel is open and the chip reads " + (checksChip ? checksChip->text() : QString()));
    Verify::captureWindow(&shell, out, "vane-3-added");
    const QString withVane = shell.design.sha256Hex();
    shell.designUndo.undo();
    QTest::qWait(150);
    const bool undone = shell.design.sha256Hex() == templateDesign.sha256Hex();
    shell.designUndo.redo();
    QTest::qWait(150);
    check(undone && shell.design.sha256Hex() == withVane, "one Undo restores the template exactly and Redo brings the plate back");

    // 3. Editor: editor_propose accepted.
    shell.buildEditorWorkspace();
    auto *ws = shell.editorWorkspace;
    const QString copy = out.filePath("mound.fe");
    QFile::remove(copy);
    QFile::copy(QDir::current().filePath("fe/mound.fe"), copy);
    QFile::setPermissions(copy, QFile::ReadOwner | QFile::WriteOwner);
    if (!check(ws && ws->openFile(copy, &why) && ws->currentEditor(), "the Editor opens a copy of fe/mound.fe " + why)) return finish();
    shell.selectWorkspace(Shell::Workspace::Editor);
    QTest::qWait(300);
    auto *e = ws->currentEditor();
    const QString original = e->text();
    const auto proposed = call("editor_propose", {{"from", 7}, {"to", 7}, {"replacement", "gravity_constant 0.5  // the agent turns gravity on\n"},
                                                  {"reason", "Turn gravity on so the drop sags."}, {"wait_s", 0}});
    const QString proposal = proposed.structured.value("proposal_id").toString();
    auto accept = [&] {
        auto *panel = e->viewport()->findChild<QFrame *>("editorProposal");
        return panel ? panel->findChild<QPushButton *>("editorProposalAccept") : nullptr;
    };
    check(!proposed.isError && proposed.structured.value("choice") == "pending" && e->text() == original
              && wait([&] { return accept() && accept()->isVisible(); }, 3000),
          "editor_propose shows a pending proposal with Accept and changes no text");
    Verify::captureWindow(&shell, out, "editor-proposal");
    if (accept()) accept()->click();
    const auto accepted = call("editor_propose", {{"proposal_id", proposal}, {"wait_s", 20}});
    check(accepted.structured.value("choice") == "accepted" && e->text(6).startsWith("gravity_constant 0.5")
              && accepted.structured.value("check").toObject().value("errors").toInt() == 0,
          "Accept replaces line 7 and the poll says accepted after Check ran: " + accepted.summary);
    e->undo();

    // 4. Evolve: an approved plan runs ten iterations, tagged agent in History.
    auto *history = shell.findChild<QListWidget *>("historyList");
    const int rowsBefore = history ? history->count() : 0;
    const QJsonArray run{
        step("Open the Evolve workspace", {{"target", "evolve"}, {"action", "go_to_workspace"}}),
        QJsonObject{{"text", "Run ten iterations"}, {"tool", "ui_act"}, {"command", "go 10"},
                    {"args", QJsonObject{{"target", "evolve.ribbon.run"}, {"action", "trigger"}, {"value", QJsonObject{{"count", 10}}}}}}};
    auto runArgs = run.last().toObject().value("args").toObject();
    auto partial = runArgs;
    partial.remove("value");
    runArgs["plan_id"] = approvedPlan("Run without a count", {step("Run", partial)});
    const auto beforeRun = shell.historyRecords.size();
    const auto extra = call("ui_act", runArgs);
    check(extra.isError && error(extra).contains("no approved step") && shell.historyRecords.size() == beforeRun,
          "a partial approval cannot authorize an added iteration count: " + error(extra));
    const QString planRun = approvedPlan("Run ten iterations", run);
    const QStringList failuresRun = drive(run, planRun, run.size());
    wait([&] { return !engine.busy(); }, 60000);
    QTest::qWait(300);
    QString agentRow;
    runArgs["plan_id"] = planRun;
    const auto replay = call("ui_act", runArgs);
    check(replay.isError && error(replay).contains("no approved step") && shell.historyRecords.size() == beforeRun + 1,
          "the consumed Run step cannot dispatch a second command: " + error(replay));
    for (int i = rowsBefore; history && i < history->count(); ++i)
        if (history->item(i)->data(Qt::UserRole).toString() == "go 10" && history->item(i)->text().contains("[agent]"))
            agentRow = history->item(i)->text();
    check(failuresRun.isEmpty() && shell.workspace() == Shell::Workspace::Evolve && !agentRow.isEmpty(),
          "the approved plan sends go 10 through the Run action and History lists it tagged [agent]: " + agentRow);
    // FIX-023: the pointer went to the toolbar Run button.
    const auto runTarget = shell.agentOverlay->resolve("evolve.ribbon.run");
    auto *ghost = Assist::ghostPointer(shell);
    check(runTarget.visible && runTarget.widget && runTarget.widget->objectName() != "evolve.go" && ghost
              && runTarget.rect.contains(ghost->tip()),
          "evolve.ribbon.run resolves to the visible toolbar Run button and the agent pointer tip is on it");
    // FIX-022: the Design Checks dock does not follow into Evolve.
    check(checksDock && !checksDock->isVisible(), "the Design Checks dock is hidden in the Evolve workspace");
    Verify::captureWindow(&shell, out, "history-agent");

    // 5. Esc in the middle of plan "Add Vane 4".
    const QJsonArray vane4{
        step("Open the Design workspace", {{"target", "design"}, {"action", "go_to_workspace"}}),
        step("Create a Plate", {{"target", "design.create_4"}, {"action", "trigger"}}),
        step("Width 30 mm", {{"target", "design.commandField_width"}, {"action", "set"}, {"value", "30"}}),
        step("OK", {{"target", "design.commandDialogOk"}, {"action", "trigger"}}),
        step("Role Wall", {{"target", "design.role_wall"}, {"action", "trigger"}}),
        step("Run Checks", {{"target", "design.checks"}, {"action", "trigger"}})};
    const QString plan4 = approvedPlan("Add Vane 4", vane4);
    const int undoIndex = shell.designUndo.index();
    const QStringList failures4 = drive(vane4, plan4, 4);
    const int platesMid = int(std::count_if(shell.design.features.cbegin(), shell.design.features.cend(),
                                            [](const Fluid::Feature &f) { return f.kind == Fluid::FeatureKind::Plate; }));
    check(failures4.isEmpty() && Assist::agentRunActive(shell) && shell.design.sha256Hex() != withVane,
          "four steps of \"Add Vane 4\" ran; the plate is in the document and the plan's macro is open");
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(qApp, &esc);
    QTest::qWait(200);
    const int platesAfter = int(std::count_if(shell.design.features.cbegin(), shell.design.features.cend(),
                                              [](const Fluid::Feature &f) { return f.kind == Fluid::FeatureKind::Plate; }));
    note(QString("plates %1 before Esc, %2 after").arg(platesMid).arg(platesAfter));
    check(!Assist::agentRunActive(shell) && shell.design.sha256Hex() == withVane && shell.designUndo.index() == undoIndex
              && shell.designUndo.undoText() == "Agent: Add Vane 3",
          "Esc ends and undoes the macro: the document is as after \"Add Vane 3\"");
    QJsonObject next = vane4[4].toObject().value("args").toObject();
    next["plan_id"] = plan4;
    const auto refused = call("ui_act", next);
    check(refused.isError && error(refused) == "The user stopped plan " + plan4 + ".", "the plan's next step is refused: " + error(refused));
    Verify::captureWindow(&shell, out, "after-esc");

    // 6. Commands that only a menu has (FIX-499).
    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(300);
    QStringList menuOnly;
    for (const auto &entry : Help::catalog()) {
        if ((entry.act != "trigger" && entry.act != "toggle") || Actions::find(entry.object)) continue;
        const auto at = Help::locate(&shell, QString(), entry.id);
        if (at.visible && qobject_cast<QAbstractButton *>(at.widget)) continue;
        if (auto *item = Help::menuAction(&shell, entry))
            menuOnly << QString("%1 (%2, %3%4)").arg(entry.id, entry.act, Help::menuPathOf(item), Help::menuBlock(item) ? ", not now" : "");
    }
    note(QString("%1 commands without a button on screen: %2").arg(menuOnly.size()).arg(menuOnly.join("; ")));
    const QString animateId = "evolve.animateViewAction";
    const QJsonObject animateArgs{{"target", animateId}, {"action", "trigger"}};
    auto *animate = shell.findChild<QAction *>("animateViewAction");
    if (!check(animate && animate->isEnabled(), "Animate view changes is in the View menu")) return finish();
    const bool animateBefore = animate->isChecked();
    const auto askMenu = call("ui_act", animateArgs);
    shell.setProperty("assistConsent", "explain");
    const auto explainMenu = call("ui_act", animateArgs);
    check(askMenu.isError && error(askMenu).contains("Ask before each change") && explainMenu.isError
              && error(explainMenu).contains("Only explain") && animate->isChecked() == animateBefore,
          "a menu command is refused at Ask without a plan and at Only explain");
    shell.setProperty("assistConsent", "edit");
    const auto menuRun = call("ui_act", animateArgs);
    note(menuRun.isError ? error(menuRun) : QString::fromUtf8(QJsonDocument(menuRun.structured).toJson(QJsonDocument::Compact)));
    check(!menuRun.isError && animate->isChecked() != animateBefore
              && menuRun.structured.value("where") == "View menu > Camera > Animate view changes" && menuRun.structured.value("pointer").toBool(),
          "ui_act runs Animate view changes from the View menu and the pointer shows the menu");
    call("ui_act", animateArgs);
    check(animate->isChecked() == animateBefore, "a second step sets it back");
    animate->setToolTip("The fixture turned it off");
    animate->setEnabled(false);
    const auto offMenu = call("ui_act", animateArgs);
    animate->setEnabled(true);
    animate->setToolTip(QString());
    check(offMenu.isError && error(offMenu).contains("cannot be used now: it is disabled: The fixture turned it off") && animate->isChecked() == animateBefore,
          "a disabled menu command reports why: " + error(offMenu));
    auto *viewMenu = Help::menuChain(animate).value(0);
    const bool menuShown = viewMenu && viewMenu->isVisible();
    if (viewMenu) viewMenu->setVisible(false);
    const auto hiddenMenu = call("ui_act", animateArgs);
    if (viewMenu) viewMenu->setVisible(menuShown);
    check(menuShown && hiddenMenu.isError && error(hiddenMenu).contains("View menu is hidden") && animate->isChecked() == animateBefore,
          "a command of a hidden menu is refused: " + error(hiddenMenu));
    bool dialogSeen = false;
    QTimer closeDialog;
    QObject::connect(&closeDialog, &QTimer::timeout, &shell, [&] {
        if (auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
            dialogSeen = dialog->windowTitle() == "Save view";
            dialog->reject();
        }
    });
    closeDialog.start(50);
    const auto saveView = call("ui_act", {{"target", "evolve.saveNamedViewAction"}, {"action", "trigger"}});
    closeDialog.stop();
    check(!saveView.isError && dialogSeen, "Save view opens its dialog " + error(saveView));
    // The same refusal for a command of the action registry.
    auto *runButton = shell.agentOverlay->resolve("evolve.ribbon.run").widget.data();
    const auto records = shell.historyRecords.size();
    if (runButton) runButton->setEnabled(false);
    const auto offButton = call("ui_act", {{"target", "evolve.ribbon.run"}, {"action", "trigger"}});
    if (runButton) runButton->setEnabled(true);
    check(runButton && offButton.isError && error(offButton).contains("cannot be used now: it is disabled") && shell.historyRecords.size() == records,
          "a disabled toolbar command reports why too: " + error(offButton));

    // FIX-502: the acceleration model is a group of radio buttons.
    shell.selectWorkspace(Shell::Workspace::Design);
    shell.runDesignAction("design.gravity");
    QTest::qWait(300);
    const QJsonObject gradientArgs{{"target", "design.accelerationModel_gradient"}, {"action", "select"}};
    auto radio = [&](const QString &model) { return shell.findChild<QRadioButton *>("accelerationModel_" + model); };
    const int modelUndo = shell.designUndo.index();
    auto wrongArgs = gradientArgs;
    wrongArgs["value"] = "Off";
    const auto wrongName = call("ui_act", wrongArgs);
    check(wrongName.isError && error(wrongName).contains("not \"Off\"") && shell.designUndo.index() == modelUndo,
          "a radio button refuses the name of another choice: " + error(wrongName));
    if (radio("gradient")) radio("gradient")->setEnabled(false);
    const auto offRadio = call("ui_act", gradientArgs);
    if (radio("gradient")) radio("gradient")->setEnabled(true);
    check(offRadio.isError && error(offRadio).contains("it is disabled") && shell.designUndo.index() == modelUndo,
          "a disabled radio button is refused: " + error(offRadio));
    const auto gradient = call("ui_act", gradientArgs);
    QTest::qWait(150);
    check(!gradient.isError && gradient.structured.value("value") == "Orbital gravity gradient" && shell.design.acceleration.model == "gradient"
              && radio("gradient") && radio("gradient")->isChecked() && shell.designUndo.index() == modelUndo + 1,
          "ui_act selects Orbital gravity gradient as one Design Undo step: " + (gradient.isError ? error(gradient) : gradient.summary));
    auto againArgs = gradientArgs;
    againArgs["value"] = "orbital gravity gradient";
    const auto again = call("ui_act", againArgs);
    check(!again.isError && shell.designUndo.index() == modelUndo + 1, "selecting the chosen model again changes nothing " + error(again));
    shell.setProperty("assistConsent", "ask");

    QString osDetail;
    const bool untouched = osInput.untouched(&osDetail);
    note("OS mouse during the route: " + osDetail);
    check(untouched, "no synthesized mouse input and the OS cursor did not move except by hardware");
    return finish();
}
