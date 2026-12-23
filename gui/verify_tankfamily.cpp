// --verify-tank-family DIR (SE-FIT D1, Screen 09): the Tank family form in the
// real window. Failed and valid Apply, Undo, ends, baffle, gas starts, captures.
#include "shell.h"
#include "engine.h"
#include "theme.h"
#include "fluid/tankfamily.h"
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

int verifyTankFamily(Shell &shell, Engine &engine, const QString &directory)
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
    auto idle = [&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty(); };
    until(idle, 20000);
    auto field = [&](const QString &key) { return shell.findChild<QLineEdit *>("tankField_" + key); };
    auto button = [&](const char *name) { return shell.findChild<QPushButton *>(name); };
    auto status = [&] { auto l = shell.findChild<QLabel *>("tankStatus"); return l ? l->text() : QString("missing"); };
    auto capacity = [&] { auto l = shell.findChild<QLabel *>("tankCapacity"); return l ? l->text() : QString("missing"); };
    auto type = [&](const QString &key, const QString &text) {
        auto f = field(key);
        if (!f)
            return check(false, "row " + key);
        f->setText(text);
        Q_EMIT f->textEdited(text);
        QTest::qWait(60);
        return true;
    };
    auto choose = [&](const QString &key, const QString &text) {
        auto box = shell.findChild<QComboBox *>("tankField_" + key);
        if (!box || box->findText(text) < 0)
            return check(false, "choice " + key + " " + text);
        box->setCurrentText(text);
        Q_EMIT box->activated(box->currentIndex());
        QTest::qWait(150);
        return true;
    };
    auto shot = [&](const QString &name) {
        for (auto scheme : {Theme::Scheme::Light, Theme::Scheme::Dark}) {
            Theme::setOverride(scheme);
            Theme::apply(*qApp);
            shell.renderDesign();
            QTest::qWait(500);
            check(shell.screen()->grabWindow(shell.winId()).save(directory + "/" + name + (scheme == Theme::Scheme::Dark ? "-dark.png" : "-light.png")), name + " capture");
        }
    };
    auto drawn = [&](const Id &id) {
        const auto &scene = shell.viewport->designScene();
        int n = 0;
        for (const auto &t : scene.triangles)
            n += t.feature == id;
        return n;
    };

    shell.runDesignAction("design.new");   // opens Design first: the first open replaces the document
    auto d = FluidDesign::empty();
    d.name = "Baffled tank";
    d.units = Units();
    d.gravity = Gravity();
    d.gravity.enabled = false;
    d.study.refinements = 0;
    shell.applyDesignEdit(d, "Tank family fixture");
    shell.designUndo.clear();
    shell.renderDesign();
    check(shell.runDesignAction("design.configure_tank") && shell.design.units.system == "si", "Configure tank opens on the fixture");
    QTest::qWait(300);
    if (!check(field("radius") && field("high_aspect") && field("low_aspect") && field("opening_radius") && field("seed_radius") && button("tankApply") && button("tankReset"), "09 the form's rows"))
        return 1;
    check(shell.propertiesDock->isVisible() && shell.propertiesScroll->isAncestorOf(field("radius")), "09 the form is in Properties");
    check(field("radius")->text() == "20" && field("high_aspect")->text() == "0.6" && field("opening_radius")->text() == "12" && field("seed_radius")->text() == "7", "09 approved default values");
    check(status().contains("clears the walls") && status().contains("baffle by 5.5 mm") && button("tankApply")->isEnabled(), "09 clearance: " + status());
    const double expected = M_PI * 400 * 24 + 2 * M_PI * 400 * 24 / 3;
    check(std::fabs(capacity().section(' ', 0, 0).toDouble() - expected) < 1e-5 * expected, "09 capacity " + capacity());
    check(shell.design.features.isEmpty() && shell.designUndo.count() == 0 && shell.viewport->designScene().triangles.size() > 0, "09 the draft previews and changes no document");

    auto inView = [&](const QString &when) {
        int inside = 0, corners = 0;
        QRectF seen;
        const auto &scene = shell.viewport->designScene();   // drawn in metres
        for (double x : {-0.020, 0.020}) for (double y : {-0.020, 0.020}) for (double z : {scene.low[2], scene.high[2]}) {
            const double point[3] = {x, y, z};
            QPointF at;
            ++corners;
            if (shell.viewport->projectPoint(point, &at) && shell.viewport->rect().contains(at.toPoint())) {
                ++inside;
                seen |= QRectF(at, QSizeF(1, 1));
            }
        }
        check(std::fabs(scene.high[2] - 0.024) < 1e-6 && inside == corners && seen.height() > shell.viewport->height() / 3.0, QString("09 the tank is in view %1: %2 of %3 corners, %4 px high").arg(when).arg(inside).arg(corners).arg(seen.height(), 0, 'f', 0));
    };
    auto card = [&] { auto w = shell.findChild<QWidget *>("designStartCard"); return w && w->isVisible(); };
    inView("in the draft");
    check(!card(), "09 the Start card does not cover the draft");
    QTest::mouseClick(button("tankClose"), Qt::LeftButton);
    QTest::qWait(200);
    check(!field("radius") && card() && shell.viewport->designScene().triangles.isEmpty(), "09 Close ends the draft and shows the Start card again");
    shell.runDesignAction("design.configure_tank");
    QTest::qWait(300);

    const auto before = shell.design.serialize();
    auto refuse = [&](const QString &key, const QString &value, const QString &words) {
        const QString old = field(key)->text();
        type(key, value);
        check(status().contains(words) && !button("tankApply")->isEnabled(), "09 " + key + " " + value + ": " + status());
        QTest::mouseClick(button("tankApply"), Qt::LeftButton);
        check(shell.design.serialize() == before && shell.designUndo.count() == 0, "09 a refused Apply keeps the document and Undo count");
        type(key, old);
        check(button("tankApply")->isEnabled(), "09 " + key + " valid again");
    };
    refuse("seed_radius", "13", "meets the baffle");
    refuse("seed_radius", "25", "meets the tank wall");
    refuse("opening_radius", "0.4", "blocks the tank");
    refuse("opening_radius", "20", "smaller than the tank radius");
    refuse("baffle_offset", "-30", "outside the tank");
    refuse("radius", "0", "positive");
    type("seed_radius", "13");
    shot("09-collision");
    type("seed_radius", "7");

    choose("high_end", "Flat");
    choose("low_end", "Flat");
    check(!field("high_aspect") && !field("low_aspect") && button("tankApply")->isEnabled(), "09 flat ends have no aspect ratio row: " + status());
    check(std::fabs(capacity().section(' ', 0, 0).toDouble() - M_PI * 400 * 24) < 1, "09 flat capacity " + capacity());
    shot("09-flat");
    choose("template", "Sphere");
    check(!field("opening_radius") && field("length")->text() == "0" && std::fabs(capacity().section(' ', 0, 0).toDouble() - 4 * M_PI * 8000 / 3) < 1, "09 zero-length sphere " + capacity());
    QTest::mouseClick(button("tankReset"), Qt::LeftButton);
    QTest::qWait(200);
    check(field("opening_radius") && field("length")->text() == "24" && shell.designUndo.count() == 0, "09 Reset returns the form");
    for (const QString start : {"Upper bubble", "Lower bubble", "Bubble in the opening", "Interior bubble"}) {
        choose("start", start);
        check(button("tankApply")->isEnabled() && bool(field("seed_offset")) == (start == "Interior bubble"), "09 " + start + ": " + status());
    }
    shot("09");
    const auto scroll = shell.propertiesScroll;
    check(scroll->horizontalScrollBar()->maximum() == 0, "09 no horizontal scrolling");
    log << "vertical scroll range " << scroll->verticalScrollBar()->maximum() << '\n';
    for (auto w : {static_cast<QWidget *>(shell.findChild<QLabel *>("tankStatus")), static_cast<QWidget *>(button("tankApply"))}) {
        scroll->ensureWidgetVisible(w);
        QTest::qWait(50);
        check(QRegion(w->rect()).subtracted(w->visibleRegion()).isEmpty(), "09 " + w->objectName() + " is reachable and whole");
    }

    QTest::mouseClick(button("tankApply"), Qt::LeftButton);
    QTest::qWait(300);
    check(shell.designUndo.count() == 1 && shell.design.features.size() == 3, "09 a valid Apply creates one Undo entry");
    const auto applied = shell.design;
    const Id tank = tankFamilyOf(applied, shell.designSelection);
    check(!tank.isEmpty() && field("radius") && !button("tankApply")->isEnabled(), "09 the applied tank stays in the form");
    int members = 0;
    for (const auto &f : applied.features)
        members += drawn(f.id) > 0;
    check(members == 3, "09 wall, baffle and seed are drawn");
    bool clear = true;
    for (const auto &t : shell.viewport->designScene().triangles)
        clear &= t.feature != tank || t.rgba[3] < 0.5f;
    check(clear, "09 the wall does not hide the baffle and the seed");
    inView("after Apply");
    shot("09-applied");
    type("seed_radius", "6");
    QTest::mouseClick(button("tankApply"), Qt::LeftButton);
    QTest::qWait(200);
    check(shell.designUndo.count() == 2 && shell.design.features.size() == 3, "09 an edit is one more entry on the same features");
    shell.designUndo.undo();
    QTest::qWait(200);
    check(shell.design.sameDocument(applied) && field("seed_radius") && field("seed_radius")->text() == "7", "09 Undo returns the design and the form");
    if (!check(button("tankClose"), "09 the form is still open"))
        return 1;
    QTest::mouseClick(button("tankClose"), Qt::LeftButton);
    QTest::qWait(200);
    check(!field("radius") && button("designConfigureTank"), "09 Close returns to the feature's properties");
    for (const auto &f : applied.features)
        if (f.role == Role::Obstacle)
            shell.designSelection = f.id;
    shell.renderDesign();
    button("designConfigureTank")->click();
    QTest::qWait(300);
    check(field("radius") && field("opening_radius")->text() == "12", "09 the baffle's properties open its tank");

    // The applied design runs: volume and orientation in the engine.
    QString saved;
    check(shell.saveDesign(directory + "/tank.fe", &saved) && shell.runDesignAction("design.study_apply")
        && until([&] { return shell.loadedDesignHash == shell.design.sha256Hex() && shell.loadedDesignGeneration == engine.stateGeneration && idle(); }, 60000), "09 the design applies to the engine");
    Theme::setOverride(std::nullopt);
    log << (pass ? "RESULT PASS" : "RESULT FAIL") << '\n';
    return pass ? 0 : 1;
}
