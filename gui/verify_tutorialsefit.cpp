// The bundled SE-FIT lesson (gui/tutorials/se-fit/lesson.json) played from Start
// in a real window with the real engine. Each card's instructions are followed
// with the learner's controls, and the values the text promises are checked.
#include "cad/planarcavitypanel.h"
#include "engine.h"
#include "appsettings.h"
#include "export/sequencepanel.h"
#include "export/stlexportpanel.h"
#include "fluid/limitsearchpanel.h"
#include "fluid/meshtargetpanel.h"
#include "modelhistory.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"
#include "tutorial/player.h"
#include "verifycapture.h"
#include "verify_workspacecommon.h"
#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSettings>
#include <QTabWidget>
#include <QTextStream>
#include <QtTest/QTest>

int verifyTutorialSeFit(Shell &shell, Engine &engine, const QString &directory)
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
    auto note = [&](const QString &text) { log << "     " << text << '\n'; log.flush(); };
    auto finish = [&] { log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n"); return passed ? 0 : 1; };
    auto wait = [&](auto condition, int limit = 30000) {
        QElapsedTimer t;
        t.start();
        while (!condition() && t.elapsed() < limit) QTest::qWait(20);
        return bool(condition());
    };
    auto settled = [&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty() && engine.haveState &&
                                !(shell.modelHistory && shell.modelHistory->settling()); };
    auto button = [&](const char *name) { return shell.findChild<QPushButton *>(name); };
    auto label = [&](const char *name) { auto l = shell.findChild<QLabel *>(name); return l ? l->text() : QString("missing"); };
    auto click = [&](const char *name) {
        auto *b = button(name);
        if (!b || !b->isEnabled()) return false;
        b->click();
        QTest::qWait(150);
        return true;
    };
    auto type = [&](const QString &name, const QString &value) {
        auto *e = shell.findChild<QLineEdit *>(name);
        if (!e) return check(false, "field " + name);
        e->setText(value);
        Q_EMIT e->textEdited(value);
        Q_EMIT e->editingFinished();
        QTest::qWait(60);
        return true;
    };
    auto pick = [&](const QString &name, const QString &value) {
        auto *b = shell.findChild<QComboBox *>(name);
        const int i = b ? b->findText(value) : -1;
        if (i < 0) return check(false, "choice " + name + " " + value);
        b->setCurrentIndex(i);
        Q_EMIT b->activated(i);
        QTest::qWait(150);
        return true;
    };
    auto tab = [&](const QString &name) {
        auto *tabs = shell.findChild<QTabWidget *>("fluidResultsTabs");
        for (int i = 0; tabs && i < tabs->count(); ++i)
            if (tabs->tabText(i) == name) { tabs->setCurrentIndex(i); QTest::qWait(200); return true; }
        return false;
    };

    const QScopedValueRollback<bool> autosave(shell.autosaveEnabled, false);
    auto *player = shell.tutorial;
    check(wait(settled), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    shell.buildEditorWorkspace();
    if (!check(player && player->card(), "tutorial player ready")) return finish();
    shell.confirmDiscard = [](const QString &) { return true; };
    player->practiceRoot = out.filePath("practice");
    QDir(player->practiceRoot).removeRecursively();
    const Tutorial::PresentationScope presentation("coach");
    appSettings().remove("tutorials/progress");
    auto *card = player->card();
    auto *primary = card->primaryButton();
    auto current = [&] { return player->session().current(); };
    auto rest = [&] {
        QTest::qWait(150);
        return wait([&] { return !player->settling() && !player->overlay()->animating() && card->isVisible(); }, 3000);
    };
    int step = 0;
    auto title = [&] { return player->session().lesson().steps.value(step).title; };
    auto arrive = [&](int workspace) {
        rest();
        if (player->hopping()) {
            QTest::mouseClick(primary, Qt::LeftButton);
            WorkspaceEvidence::settle(shell, workspace);
            rest();
        }
        if (primary->text() == "Show target") {
            QTest::mouseClick(primary, Qt::LeftButton);
            QTest::qWait(300);
            rest();
        }
        check(current() == step && !player->hopping() && primary->text() != "Show target", QString("card %1 shown at its target: %2").arg(step + 1).arg(title()));
        Verify::captureWindow(&shell, out, QString("card-%1").arg(step + 1, 2, 10, QChar('0')));
    };
    auto advance = [&] {
        rest();
        QTest::mouseClick(primary, Qt::LeftButton);
        ++step;
        return check(wait([&] { return current() == step; }, 5000), QString("moved on to card %1").arg(step + 1));
    };
    constexpr int evolve = 0, design = 1;

    // 1. Start: the design opens and the sample files sit beside it.
    check(shell.findChild<QAction *>("tutorialOpen.se-fit") != nullptr, "the main window has the lesson's action");
    if (!check(player->open(":/tutorials/se-fit/lesson.json"), "the bundled lesson opens")) return finish();
    QTest::qWait(300);
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Active; }, 10000), "Start begins the lesson");
    const QDir practice(player->practiceRoot + "/se-fit");
    int copied = 0;
    for (const auto &f : player->session().lesson().practiceFiles) copied += QFileInfo(practice.filePath(f)).size() > 0;
    check(copied == 9 && player->session().lesson().practiceFiles.size() == 9, QString("%1 sample files copied").arg(copied));
    check(QFileInfo(shell.designPath).absolutePath() == practice.absolutePath() && shell.design.features.size() == 2, "the practice design is open beside them: " + shell.designPath);
    rest();
    advance();

    // 2. Apply.
    arrive(design);
    auto *applyButton = shell.findChild<QAbstractButton *>("ribbonApplyOpenEvolve");
    if (check(applyButton && applyButton->isEnabled(), "Apply and open Evolve is enabled")) QTest::mouseClick(applyButton, Qt::LeftButton);
    check(wait([&] { return current() == step + 1 || primary->text() == "Next"; }, 60000) && wait(settled, 60000), "Apply and open Evolve completes the card");
    if (current() == step) advance(); else ++step;

    // 3. Mesh target, 4. refine, 5. compare.
    auto measure = [&](const QString &cap) {
        pick("meshTargetRule", "Max free-edge length");
        type("meshTargetValue", "0.1");
        type("meshTargetCap", cap);
        if (!wait([&] { auto *b = button("meshTargetCheck"); return settled() && b && b->isEnabled(); }, 20000)) return QJsonObject();
        click("meshTargetCheck");
        wait([&] { auto *b = button("meshTargetCheck"); return b && b->isEnabled() && b->text() == "Check mesh target"; }, 60000);
        QTest::qWait(200);
        return meshTargetRecord(shell);
    };
    arrive(design);
    QElapsedTimer clock;
    clock.start();
    auto record = measure("5000");
    check(record["outcome"] == "incomplete", QString("target 0.1 on the coarse mesh: %1 (%2 ms)").arg(label("meshTargetNotice")).arg(clock.elapsed()));
    note(QString::fromUtf8(QJsonDocument(record).toJson(QJsonDocument::Compact)).left(700));
    advance();
    arrive(evolve);
    check(shell.dispatch("r", "Verify"), "Refine sent");
    check(wait([&] { return current() == step + 1 || primary->text() == "Next"; }, 20000) && wait(settled), "Refine completes the card");
    if (current() == step) advance(); else ++step;
    arrive(design);
    check(label("meshTargetNotice") == "The model changed after this check. Check again.", "the old check is out of date: " + label("meshTargetNotice"));
    record = measure("5000");
    check(!record["stale"].toBool() && record["outcome"] == "complete", "second check: " + label("meshTargetNotice"));
    note(QString::fromUtf8(QJsonDocument(record).toJson(QJsonDocument::Compact)).left(700));
    record = measure("100");
    check(record["outcome"] == "incomplete" && record["cause"] == "facet_cap", "a cap below the facet count: " + label("meshTargetNotice"));
    advance();

    // 6. STL export.
    arrive(design);
    auto *stl = StlExportController::of(&shell);
    auto read = [&] { return wait([&] { return stl->phase() == StlExportController::Phase::Ready; }, 60000); };
    bool ok = tab("Export STL");
    wait([&] { return stl->phase() != StlExportController::Phase::Reading; }, 60000);   // the tab can start a read itself
    ok = click("stlExport_read") && read() && button("stlExport_save")->isEnabled() && ok;
    check(ok, "Read surface enables Save STL: " + label("stlExport_status"));
    if (auto *b = shell.findChild<QComboBox *>("stlExport_selection")) {
        QStringList names;
        for (int i = 0; i < b->count(); ++i) names << b->itemText(i);
        check(names.contains("Body 1"), "selections: " + names.join(", "));
    }
    if (auto *b = shell.findChild<QComboBox *>("stlExport_precision")) {
        QStringList names;
        for (int i = 0; i < b->count(); ++i) names << b->itemText(i);
        check(names.join(" ").contains("17"), "precisions: " + names.join(", "));
    }
    advance();

    // 7 and 8. Limit search.
    arrive(design);
    pick("designSweepMode", "Limit search");
    pick("limit_scope", "Single search");
    pick("limit_parameter", "Gas volume");
    for (const auto &[key, value] : QList<QPair<QString, QString>>{{"lower", "0.2"}, {"upper", "0.35"}, {"width", "0.05"}, {"plane", "0.381"}, {"tolerance", "0.0001"}})
        type("limit_" + key, value);
    pick("limit_axis", "z");
    pick("limit_extreme", "max");
    pick("limit_sense", "rising");
    pick("limit_gas", "Gas");
    Verify::captureWindow(&shell, out, "limit-form");
    clock.restart();
    check(click("limitRun"), "Run search is enabled");
    const bool ended = wait([&] { return !limitSearchEvidence(shell)["bracket"].toObject().isEmpty() && button("limitRun")->isEnabled(); }, 600000);
    const auto evidence = limitSearchEvidence(shell);
    const auto bracket = evidence["bracket"].toObject();
    note(QString("limit search took %1 s").arg(clock.elapsed() / 1000));
    note(QString::fromUtf8(QJsonDocument(bracket).toJson(QJsonDocument::Compact)).left(400));
    auto number_ = [](const QJsonValue &v) { return v.isString() ? v.toString().toDouble() : v.toDouble(); };
    const double low = number_(bracket["lower"]), high = number_(bracket["upper"]);
    check(ended && evidence["qualified"].toBool() && low >= 0.2 && high <= 0.35 && high > low && high - low <= 0.05, "a qualified bracket no wider than 0.05");
    advance();
    arrive(design);
    check(tab("Report"), "Results opens its Report tab");
    check(click("limitToggleReport"), "the probe table opens in the centre");
    QTest::qWait(400);
    auto *report = shell.findChild<QWidget *>("limitReport");
    check(report && report->isVisible(), "the search report is shown");
    Verify::captureWindow(&shell, out, "limit-results");
    check(button("limitReload") && button("limitReload")->isEnabled(), "Verify and reload evidence is available");
    advance();

    // 9. Study family form.
    arrive(design);
    pick("limit_scope", "Study family");
    QTest::qWait(200);
    Verify::captureWindow(&shell, out, "family-form");
    auto *setup = shell.findChild<QWidget *>("limitFamilySetup");
    check(setup && !setup->isHidden(), "Study family shows its fields: " + label("limitFamilyPreview"));
    type("limit_family_angles", "0, 10");
    for (const auto &[key, value] : QList<QPair<QString, QString>>{{"lower", "0"}, {"upper", "0.6"}, {"width", "0.3"}, {"plane", "0.42"}, {"tolerance", "0.0001"}})
        type("limit_" + key, value);
    pick("limit_family_traces", "Forward and reverse");
    note(label("limitFamilyPreview"));
    clock.restart();
    check(click("limitRun"), "Run family is enabled");
    check(wait([&] { return !limitFamilyRecord(shell)["running"].toBool(); }, 300000), "the family ends");
    const auto family = limitFamilyRecord(shell)["result"].toObject();
    note(QString("family took %1 s").arg(clock.elapsed() / 1000));
    int bracketed = 0;
    for (const auto &row : family["rows"].toArray()) {
        note(QString::fromUtf8(QJsonDocument(row.toObject()).toJson(QJsonDocument::Compact)).left(260));
        bracketed += !row.toObject()["lower"].isNull() && !row.toObject()["lower"].toString().isEmpty();
    }
    check(family["rows"].toArray().size() == 4 && bracketed == 2, QString("four rows, %1 with a lower bound").arg(bracketed));
    tab("Report");
    QTest::qWait(400);
    Verify::captureWindow(&shell, out, "family-results");
    check(button("limitCompareTraces") && button("limitFamilyPreviewCsv"), "Compare traces and Preview CSV are offered");
    advance();

    // 10 and 11. Saved sequences.
    auto *sequence = SequenceController::of(&shell);
    QString folder = practice.filePath("sequence");
    const QScopedValueRollback chooser(sequence->chooseFolder);
    sequence->chooseFolder = [&] { return folder; };
    arrive(design);
    check(tab("Sequence") && click("sequence_choose") && wait([&] { return sequence->listing().frames.size() == 4 && button("sequence_play")->isEnabled(); }),
          "four frames listed");
    check(sequence->listing().missing == 1 && sequence->listing().step == 15, "frame 105 is missing");
    check(wait([&] { return !sequence->reading(); }, 60000) && click("sequence_play") && wait([&] { return !sequence->playback().playing; }, 15000) && sequence->playback().current == 2,
          "Play pauses at the gap: " + label("sequence_position"));
    auto *frames = shell.findChild<QWidget *>("sequence_table");
    auto *play = button("sequence_play");
    check(frames && play && frames->mapTo(&shell, QPoint(0, frames->height())).y() <= play->mapTo(&shell, QPoint()).y(), "the Play row is below the frame list");
    Verify::captureWindow(&shell, out, "sequence");
    advance();
    arrive(design);
    folder = practice.filePath("bubble");
    check(tab("Sequence") && click("sequence_choose") && wait([&] { return QFileInfo(sequence->folder()).fileName() == "bubble" && sequence->listing().frames.size() == 4 && !sequence->reading(); }, 60000),
          "the bubble folder is read");
    check(sequence->listing().missing == 1, "bubble frame 2 is missing");
    advance();

    // 12. The workshop design.
    arrive(design);
    QString why;
    check(shell.openDesignFile(practice.filePath("se-fit-workshop.evfd"), &why) && shell.design.features.isEmpty(), "the workshop design opens " + why);
    advance();

    // 13. Tank form.
    auto answer = [&] {
        rest();
        QTest::mouseClick(primary, Qt::LeftButton);
        QTest::qWait(300);
        return player->tryPassed();
    };
    arrive(design);
    ok = !answer();
    check(ok, "Check my result refuses the empty design: " + card->feedbackText());
    check(!shell.viewport->showingExportPreview(), "the view shows the design, not the last saved frame");
    shell.runDesignAction("design.configure_tank");
    QTest::qWait(400);
    {
        auto *apply = button("tankApply");
        check(apply && !card->geometry().intersects(QRect(apply->mapTo(&shell, QPoint()), apply->size())) &&
                  !card->geometry().intersects(QRect(shell.propertiesDock->mapTo(&shell, QPoint()), shell.propertiesDock->size())),
              "the card leaves the tank form free");
    }
    type("tankField_opening_radius", "30");
    check(!button("tankApply")->isEnabled(), "opening 30 is refused: " + label("tankStatus"));
    type("tankField_opening_radius", "12");
    ok = click("tankApply");
    check(ok && shell.design.features.size() >= 3, QString("Apply makes %1 features").arg(shell.design.features.size()));
    ok = answer();
    check(ok, "the tank passes: " + card->feedbackText());
    Verify::captureWindow(&shell, out, "tank");
    advance();

    // 14 and 15. Planar cavity.
    auto import = [&](const QString &file) {
        Cad::openPlanarCavity(shell, practice.filePath(file));
        return wait([&] { return !label("cavityStatus").startsWith("Reading") && label("cavityStatus") != "missing"; }, 10000);
    };
    arrive(design);
    shell.runDesignAction("design.undo");
    check(shell.design.features.isEmpty(), "one Undo removes the tank");
    ok = import("samples/box.stl");
    check(ok && button("cavityCreate")->isEnabled() && label("cavityCapacity").startsWith("24000"),
          "box.stl: " + label("cavitySize") + ", " + label("cavityCapacity") + ", " + label("cavityShape"));
    Verify::captureWindow(&shell, out, "cavity-form");
    check(click("cavityCreate"), "Create cavity");
    QStringList names;
    for (const auto &f : shell.design.features) names << f.name;
    note(names.join(", "));
    ok = answer();
    check(ok, "the cavity passes: " + card->feedbackText());
    advance();
    arrive(design);
    const auto before = shell.design.serialize();
    ok = import("samples/leak.stl");
    check(ok && !button("cavityCreate")->isEnabled() && label("cavityStatus").contains("3 open edges"), "leak.stl: " + label("cavityStatus"));
    check(click("cavityCancel") && shell.design.serialize() == before, "Cancel leaves the design unchanged");
    advance();

    // 16 and 17. Steady spin.
    arrive(design);
    shell.runDesignAction("design.gravity");
    QTest::qWait(300);
    auto *spin = shell.findChild<QCheckBox *>("spinEnabled");
    if (check(spin != nullptr, "Steady spin is offered")) spin->click();
    check(wait([&] { return current() == step + 1 || primary->text() == "Next"; }, 5000), "turning on spin completes the card");
    if (current() == step) advance(); else ++step;
    arrive(design);
    shell.runDesignAction("design.gravity");
    QTest::qWait(200);
    type("spinSpeed", "2");
    check(shell.design.acceleration.spin.speed == "2" && label("spinNotice").startsWith("Preview only."), "speed 2: " + label("spinNotice"));
    Verify::captureWindow(&shell, out, "spin");
    if (auto *box = shell.findChild<QCheckBox *>("spinEnabled")) box->click();
    check(!shell.design.acceleration.spin.enabled, "spin turned off again");
    advance();

    // 18. Case queue, 19. recap.
    arrive(design);
    check(pick("designSweepMode", "Case queue"), "Study has the Case queue mode");
    QTest::qWait(200);
    Verify::captureWindow(&shell, out, "case-queue");
    advance();
    rest();
    check(step == player->session().lesson().steps.size() - 1, "the last card is the recap");
    Verify::captureWindow(&shell, out, "recap");
    return finish();
}
