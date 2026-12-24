// --verify-steady-spin DIR (SE-FIT D3, Screen 11): the Steady spin part of the
// Acceleration form in the real window: edits, refusals, overlay, the refused
// solve, the review datafile, captures.
#include "shell.h"
#include "engine.h"
#include "theme.h"
#include "fluid/spin.h"
#include "fluid/spinpanel.h"
#include "fluid/tankvolume.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextStream>
#include <QUndoStack>
#include <QtTest/QTest>
#include <cmath>

int verifySteadySpin(Shell &shell, Engine &engine, const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    QFile file(directory + "/checks.txt");
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    bool pass = true;
    auto check = [&](bool ok, const QString &text) { log << (ok ? "PASS " : "FAIL ") << text << '\n'; log.flush(); pass &= ok; return ok; };
    QScopedValueRollback<bool> autosave(shell.autosaveEnabled, false);
    if (!check(QGuiApplication::platformName() == "windows" && shell.viewport->isValid() && !shell.viewport->renderer.toLower().contains("software"), "native hardware OpenGL"))
        return 1;
    shell.setFixedSize(1440, 900);
    log << "renderer " << shell.viewport->renderer << " DPR " << shell.devicePixelRatioF() << " Qt " << qVersion() << '\n';
    auto until = [&](auto ready, int limit) { QElapsedTimer clock; clock.start(); while (!ready() && clock.elapsed() < limit) QTest::qWait(50); return ready(); };
    until([&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty(); }, 20000);

    auto d = FluidDesign::empty();
    d.name = "Spinning tank";
    d.units = Units();
    d.gravity = Gravity();
    d.gravity.enabled = false;
    Feature tank;
    tank.id = "tank";
    tank.name = "Tank";
    tank.kind = FeatureKind::DomedTank;
    tank.role = Role::Wall;
    tank.dims = {{"radius", "20"}, {"length", "30"}, {"low_aspect", "0.7"}, {"high_aspect", "0.7"}, {"wall", "1"}};
    d.features = {tank};
    d.mesh.targetLength = "4";
    d.study.refinements = 0;
    QString why;
    const auto liquid = tankFill(d, tank.id, d.fluids[1].id, "0.3", true, &why);
    if (!check(liquid.has_value(), "fixture " + why))
        return 1;
    d.features.append(*liquid);
    shell.runDesignAction("design.new");
    shell.applyDesignEdit(d, "Steady spin fixture");
    shell.designUndo.clear();
    check(shell.saveDesign(directory + "/spin.fe", &why), "the fixture saves " + why);
    shell.runDesignAction("design.gravity");
    QTest::qWait(300);

    auto scroll = qobject_cast<QScrollArea *>(shell.designFluidDock->widget());
    auto line = [&](const char *name) { return shell.findChild<QLineEdit *>(name); };
    auto text = [&](const char *name) { auto l = shell.findChild<QLabel *>(name); return l && !l->isHidden() ? l->text() : QString(); };
    auto spin = [&]() -> const SteadySpin & { return shell.design.acceleration.spin; };
    auto edit = [&](const char *name, const QString &value) {
        if (auto e = line(name)) { e->setText(value); Q_EMIT e->editingFinished(); }
        QTest::qWait(80);
    };
    auto choose = [&](const char *name, const QString &value) {
        if (auto b = shell.findChild<QComboBox *>(name)) { b->setCurrentText(value); Q_EMIT b->activated(b->currentIndex()); }
        QTest::qWait(80);
    };
    auto painted = [&] { shell.viewport->setProperty("spinPainted", false); shell.viewport->update(); QTest::qWait(120); return shell.viewport->property("spinPainted").toBool(); };
    auto image = [&] { shell.viewport->update(); QTest::qWait(200); return shell.viewport->grabFramebuffer(); };
    auto shot = [&](const QString &name) {
        for (auto scheme : {Theme::Scheme::Light, Theme::Scheme::Dark}) {
            Theme::setOverride(scheme);
            Theme::apply(*qApp);
            shell.renderDesign();
            shell.runDesignAction("design.gravity");
            QTest::qWait(600);
            check(shell.screen()->grabWindow(shell.winId()).save(directory + "/" + name + (scheme == Theme::Scheme::Dark ? "-dark.png" : "-light.png")), name + " capture");
        }
    };

    const auto plain = shell.design.serialize();
    check(!line("spinSpeed") && !painted(), "11 off by default, no spin rows and no axis");
    const auto still = image();
    shell.findChild<QCheckBox *>("spinEnabled")->click();
    QTest::qWait(100);
    check(spin().enabled && line("spinSpeed") && shell.designUndo.index() == 1 && text("spinStatus").contains("speed is zero"), "11 turning it on is one Undo step: " + text("spinStatus"));
    check(!shell.findChild<QPushButton *>("spinReview")->isEnabled(), "11 no review file for a zero speed");
    check(!line("spinAxisX")->isVisibleTo(line("spinAxisX")->parentWidget()), "11 a model axis hides its components");
    edit("spinSpeed", "2.0");
    check(spin().speed == "2.0" && shell.designUndo.index() == 2 && text("spinStatus").isEmpty() && painted(), "11 the speed is one Undo step and draws the axis");
    check(text("spinNotice") == "Preview only. The centrifugal potential requires scientific validation before solving.", "11 the qualification warning");
    check(text("spinTides") == "Off", "11 orbital tides are off");
    shell.viewport->fit();
    const auto forward = image();
    edit("spinSpeed", "-2.0");
    const auto reverse = image();
    check(spin().speed == "-2.0" && forward != reverse && forward != still, "11 a reversed speed keeps its sign and turns the arrow");
    edit("spinSpeed", "2.0");
    edit("spinOriginX", "8");
    const auto moved = image();
    check(spin().origin.x == "8" && moved != forward && std::abs(spinField(shell.design).origin.x - 0.008) < 1e-15, "11 a moved origin moves the axis");
    choose("spinAxis", "Model Y");
    check(spin().axis.y == "1" && spin().axis.z == "0" && image() != moved, "11 the axis turns to model Y");
    // Refusals keep the design.
    choose("spinAxis", "Custom");
    check(line("spinAxisY")->isVisibleTo(line("spinAxisY")->parentWidget()), "11 a custom axis shows its components");
    auto kept = shell.design.serialize();
    const int index = shell.designUndo.index();
    auto refused = [&](const char *name, const QString &value, const QString &reason) {
        const auto old = line(name)->text();
        edit(name, value);
        check(text("spinStatus").contains(reason) && text("spinStatus").contains("unchanged") && shell.design.serialize() == kept && shell.designUndo.index() == index, "11 refused " + value + ": " + text("spinStatus"));
        edit(name, old);
        check(text("spinStatus").isEmpty() && shell.design.serialize() == kept, "11 the old value clears the reason");
    };
    refused("spinAxisY", "0", "axis is zero");
    refused("spinSpeed", "1/0", "angular speed must be a finite number");
    refused("spinSpeed", "1e200", "angular speed must be a finite number");
    refused("spinOriginZ", "here", "origin must have three finite lengths");
    edit("spinAxisX", "1");
    check(spin().axis.x == "1" && spin().axis.y == "1", "11 a tilted axis");
    choose("spinUnit", "rpm");
    check(spin().unit == "rpm" && std::abs(spinField(shell.design).omega - 2 * M_PI / 30) < 1e-15, "11 the unit changes the rate");
    choose("spinUnit", "rad/s");
    // Tides are another field.
    auto tides = shell.design;
    tides.acceleration.model = "gradient";
    shell.applyDesignEdit(tides, "Tides");
    QTest::qWait(100);
    check(text("spinTides").startsWith("On") && spin().enabled && painted(), "11 tides on: " + text("spinTides"));
    shell.designUndo.undo();
    QTest::qWait(100);
    // A solve is refused; the review file is written.
    choose("spinAxis", "Model Z");
    edit("spinOriginX", "0");
    kept = shell.design.serialize();
    const auto loaded = shell.loadedDesignHash;
    shell.runDesignAction("design.study_apply");
    until([&] { return shell.studyStatus.contains("Preview only"); }, 20000);
    check(shell.studyStatus.contains("Preview only") && shell.loadedDesignHash == loaded && shell.loadedDesignHash != shell.design.sha256Hex(), "11 Apply is refused: " + shell.studyStatus.left(160));
    shell.runDesignAction("design.gravity");
    QTest::qWait(200);
    shell.setProperty("spinReviewPath", directory + "/review.fe");
    shell.findChild<QPushButton *>("spinReview")->click();
    QFile review(directory + "/review.fe");
    const auto bytes = review.open(QIODevice::ReadOnly) ? review.readAll() : QByteArray();
    check(bytes.contains("// UNQUALIFIED:") && bytes.contains("omega 2 rad/s") && bytes.contains("spinbond_") && text("spinStatus").startsWith("Saved") && shell.design.serialize() == kept, "11 the review datafile: " + text("spinStatus"));
    shell.setProperty("spinReviewPath", {});
    check(shell.saveDesign(directory + "/spin.fe", &why), "11 the design with spin saves " + why);
    // Layout.
    shot("11");
    auto whole = [&](const QString &size) {
        check(scroll->horizontalScrollBar()->maximum() == 0, size + " no horizontal scrolling");
        for (const char *name : {"spinEnabled", "spinAxis", "spinOriginX", "spinSpeed", "spinUnit", "spinAxisShown", "spinTides", "spinNotice", "spinReview", "spinHint"}) {
            auto w = shell.findChild<QWidget *>(name);
            scroll->ensureWidgetVisible(w);
            QTest::qWait(30);
            const auto l = qobject_cast<QLabel *>(w);
            check(QRegion(w->rect()).subtracted(w->visibleRegion()).isEmpty() && (!l || !l->wordWrap() || l->height() >= l->heightForWidth(l->width())), size + " " + name + " is whole");
        }
    };
    whole("1440 x 900");
    shell.setFixedSize(1000, 768);
    shell.runDesignAction("design.gravity");
    QTest::qWait(400);
    whole("1000 x 768");
    shell.setFixedSize(1440, 900);
    QTest::qWait(200);
    auto shown = shell.findChild<QCheckBox *>("spinAxisShown");
    shown->click();
    check(!painted() && shell.design.serialize() == kept, "11 the axis can be hidden without an edit");
    shown->click();
    check(painted(), "11 and shown again");
    shell.setDesignMode(false);
    check(!painted(), "11 no axis outside Design");
    shell.setDesignMode(true);
    while (shell.designUndo.index() > 0)
        shell.designUndo.undo();
    QTest::qWait(100);
    check(shell.design.serialize() == plain && !painted(), "11 Undo returns the design without spin");
    Theme::setOverride(std::nullopt);
    log << (pass ? "RESULT PASS" : "RESULT FAIL") << '\n';
    return pass ? 0 : 1;
}
