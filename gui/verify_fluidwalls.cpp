#include "shell.h"
#include "ide/programrunner.h"
#include "engine.h"
#include "viewport.h"
#include "verifycapture.h"
#include "actions.h"
#include "programs.h"
#include "authoring/validation.h"
#include "fluid/generator.h"
#include <QAbstractButton>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QGuiApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTextStream>
#include <QTreeWidget>
#include <QWindow>
#include <QJsonDocument>
#include <QtTest/QTest>
#include <cmath>

// Task 57 gate: the Film, Boundary curve and Constraint roles and the wall
// representation are driven through the production ASSIGN actions and
// Properties controls; each fixture is then generated, applied and solved
// through the Study buttons in the real engine, and a fresh CLI replay of the
// applied datafile must agree on total_energy to 1e-12.

namespace {
struct WallCase {
    QString name;
    QString fixture;
    QString feature;   // the feature whose Properties are exercised
    Fluid::Role role;
};
}

int verifyFluidWalls(Shell &shell, Engine &active, const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &what) {
        log << (ok ? "PASS " : "FAIL ") << what << '\n';
        log.flush();
        passed &= ok;
        return ok;
    };
    auto save = [&](const QString &name, const QByteArray &data) {
        QFile f(out.filePath(name));
        return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
    };
    auto capture = [&](const QString &name) {
        shell.propertiesDock->raise();
        shell.resize(1600, qMax(shell.height(), 960));
        shell.resizeDocks({shell.propertiesDock}, {700}, Qt::Horizontal);
        QTest::qWait(80);
        auto role = shell.findChild<QComboBox *>("designProperty_role");
        auto scroll = shell.propertiesDock->findChild<QScrollArea *>();
        if (role && scroll)
            scroll->ensureWidgetVisible(role);
        QTest::qWait(80);
        log << "capture " << name << " logical window " << shell.width() << 'x' << shell.height() << " DPR " << shell.devicePixelRatioF() << '\n';
        check(role && role->isVisible() && shell.childAt(role->mapTo(&shell, role->rect().center())) == role, "Properties role control exposed for capture");
        shell.viewport->navigation.cancelAnimation();
        if (auto view = shell.viewport->findChild<QAction *>("viewport.isometric"))
            view->trigger();
        QElapsedTimer clock;
        clock.start();
        while (shell.viewport->navigation.animating() && clock.elapsed() < 3000)
            QTest::qWait(20);
        shell.viewport->fit();
        QTest::qWait(150);
        const bool window = Verify::captureWindow(&shell, out, name);
        auto picture = shell.grab();
        QPainter painter(&picture);
        painter.drawImage(QRect(shell.viewport->mapTo(&shell, QPoint()), shell.viewport->size()), shell.viewport->grabFramebuffer());
        for (auto overlay : shell.viewport->parentWidget()->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
            if (overlay != shell.viewport && overlay->isVisible())
                overlay->render(&painter, overlay->mapTo(&shell, QPoint()));
        painter.end();
        check(window && picture.save(out.filePath(name + "-composited.png")), "whole-window capture " + name);
    };
    auto wait = [&](auto condition, int limit = 30000) {
        QElapsedTimer t;
        t.start();
        while (!condition() && t.elapsed() < limit)
            QTest::qWait(20);
        return condition();
    };
    auto settle = [&](Engine &e, int limit = 30000) {
        return wait([&] { return e.ready && !e.busy() && e.inputContext().isEmpty(); }, limit) && (QTest::qWait(120), e.ready && !e.busy());
    };
    auto number = [](const QJsonValue &v) { return v.isString() ? v.toString().toDouble() : v.toDouble(NAN); };
    auto compare = [&](double a, double b, double tolerance, const QString &what) {
        const double relative = std::fabs(a - b) / qMax(qMax(std::fabs(a), std::fabs(b)), 1e-30);
        log << what << " a " << QString::number(a, 'g', 17) << " b " << QString::number(b, 'g', 17)
            << " relative " << QString::number(relative, 'g', 17) << " tolerance " << QString::number(tolerance, 'g', 17) << '\n';
        check(std::isfinite(relative) && relative <= tolerance, what);
    };
    auto select = [&](const QString &text) {
        auto tree = shell.findChild<QTreeWidget *>("designTree");
        const auto items = tree ? tree->findItems(text, Qt::MatchExactly | Qt::MatchRecursive) : QList<QTreeWidgetItem *>();
        if (!check(!items.isEmpty(), "Browser item " + text))
            return false;
        tree->setCurrentItem(items.first());
        QTest::qWait(80);
        return true;
    };
    auto activate = [&](const QString &name, int index) {
        auto c = shell.findChild<QComboBox *>(name);
        if (!check(c && index >= 0 && index < c->count(), "combo " + name))
            return;
        c->setCurrentIndex(index);
        QMetaObject::invokeMethod(c, "activated", Qt::DirectConnection, Q_ARG(int, index));
        QTest::qWait(60);
    };
    auto edit = [&](const QString &name, const QString &value) {
        auto e = shell.findChild<QLineEdit *>(name);
        if (!check(e != nullptr, "field " + name))
            return;
        e->setText(value);
        QMetaObject::invokeMethod(e, "editingFinished", Qt::DirectConnection);
        QTest::qWait(60);
    };
    auto button = [&](const QString &name) {
        auto b = shell.findChild<QPushButton *>(name);
        check(b != nullptr, "Study control " + name);
        if (b)
            b->click();
        QTest::qWait(60);
    };
    check(settle(active), "active engine ready");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0,
          "real window exposed off desktop");
    check(shell.viewport->isValid(), "real hardware OpenGL");
    log << "renderer " << shell.viewport->renderer << "\nGL " << shell.viewport->version << '\n';
    const auto renderer = shell.viewport->renderer.toLower();
    check(QGuiApplication::platformName() == "windows" && !renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"), "pinned native hardware graphics");
    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR", "1");
    const double displayScale = Verify::systemScale(&shell);
    log << "scale " << scale << " display scale " << displayScale << " device pixel ratio " << shell.devicePixelRatioF() << '\n';
    check(std::fabs(shell.devicePixelRatioF() - scale.toDouble() * displayScale) < 1e-9, "device pixel ratio matches requested scale times display scale");
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))
        autosave->setChecked(false);

    const QString cliPath = QFileInfo("build-native/bin/evolver.exe").exists() ? "build-native/bin/evolver.exe" : "bin/evolver";
    const QString walls = "planning/fluid/validation/R6-walls/fix-round1/";
    const QVector<WallCase> cases = {
        {"tank-boundary", walls + "spline-tank-boundary.evfd", "Spline wall", Role::Wall},
        {"tank-levelset", walls + "spline-tank-levelset.evfd", "Spline wall", Role::Wall},
        {"catenoid", "planning/fluid/validation/R6-films/fix-round1/catenoid.evfd", "Film", Role::Film},
        {"constraint-drop", "planning/fluid/validation/R6-constraint/constraint-drop.evfd", "Plate", Role::Constraint},
    };
    if (auto mode = shell.findChild<QComboBox *>("workspaceMode"))
        mode->setCurrentIndex(2);
    for (const auto &c : cases) {
        log << "== " << c.name << '\n';
        const QString path = out.filePath(c.name + ".evfd");
        QFile::remove(path);
        check(QFile::copy(c.fixture, path), c.name + " fixture copied");
        shell.designUndo.setClean();   // the previous case ends with its edits undone by hand
        QString why;
        check(shell.openDesign(path, &why), c.name + " opened: " + why);
        const auto fixtureDesign = shell.design;
        check(select(c.feature), c.name + " feature selected");
        const auto *feature = shell.design.feature(shell.designSelection);
        if (!check(feature != nullptr, c.name + " feature exists"))
            continue;
        check(feature->role == c.role, c.name + " role shown by the fixture");
        auto roleCombo = shell.findChild<QComboBox *>("designProperty_role");
        check(roleCombo && roleCombo->currentIndex() == int(c.role), c.name + " role combo shows " + roleCombo->currentText());
        capture(c.name + "-properties");
        // Round-trip a Properties control through Design Undo entries.
        const int entries = shell.designUndo.count();
        if (c.role == Role::Wall || c.role == Role::Constraint) {
            auto representation = shell.findChild<QComboBox *>("designWallRepresentation");
            check(representation != nullptr, c.name + " wall representation control");
            if (representation) {
                const QString original = representation->currentText();
                log << c.name << " representation " << original << '\n';
                activate("designWallRepresentation", original == "Exact" ? 3 : 1);
                check(shell.designUndo.count() == entries + 1, c.name + " representation edit is one Design Undo entry");
                check(shell.design.feature(shell.designSelection)->wallSurface != fixtureDesign.feature(shell.designSelection)->wallSurface,
                      c.name + " representation edit reaches the document");
                // The edit rebuilt Properties: find the new combo, never the deleted one.
                auto rebuilt = shell.findChild<QComboBox *>("designWallRepresentation");
                const int restoreIndex = rebuilt ? rebuilt->findText(original) : -1;
                activate("designWallRepresentation", restoreIndex);
            }
        }
        if (c.role == Role::Film) {
            edit("designProperty_film_tension", "2");
            check(shell.design.feature(shell.designSelection)->dims.value("tension") == "2", c.name + " film tension edit");
            edit("designProperty_film_tension", "1");
            select("Lower ring");
            auto fixed = shell.findChild<QCheckBox *>("designBoundaryFixed");
            check(fixed != nullptr, c.name + " boundary fixed control");
            if (fixed) {
                fixed->click();
                QTest::qWait(60);
                check(shell.design.feature(shell.designSelection)->fixed != fixtureDesign.feature(shell.designSelection)->fixed,
                      c.name + " boundary fixed flag edit");
                if (auto again = shell.findChild<QCheckBox *>("designBoundaryFixed"))
                    again->click();
                QTest::qWait(60);
            }
            select(c.feature);
        }
        if (c.role == Role::Constraint) {
            edit("designProperty_e2", "x");
            check(shell.design.feature(shell.designSelection)->dims.contains("e2"), c.name + " integrand edit");
            edit("designProperty_e2", "");
            check(!shell.design.feature(shell.designSelection)->dims.contains("e2"), c.name + " empty integrand removes the key");
        }
        check(shell.design.sameDocument(fixtureDesign), c.name + " controls restore the fixture");

        // Assign roles through the ribbon actions, then restore.
        for (const auto &id : {"design.role_film", "design.role_boundary_curve", "design.role_constraint", "design.role_wall"}) {
            check(shell.runDesignAction(id), c.name + " " + id + " runs");
        }
        auto after = shell.design.feature(shell.designSelection);
        check(after && after->role == Role::Wall, c.name + " role actions apply the last role");
        shell.runDesignAction(c.role == Role::Film ? "design.role_film" : c.role == Role::Constraint ? "design.role_constraint" : "design.role_wall");
        check(shell.design.sameDocument(fixtureDesign), c.name + " role actions restore the fixture");

        check(shell.showDesignPanel("Study"), c.name + " Study panel shown");
        QTest::qWait(100);
        button("designStudy_generate");
        check(shell.studyStatus.startsWith("Generated"), c.name + " Generate: " + shell.studyStatus);
        button("designStudy_preview");
        check(wait([&] { return !shell.studyValidation; }, 120000) && shell.studyStatus.contains("accepted"), c.name + " Preview: " + shell.studyStatus);
        button("designStudy_apply");
        check(wait([&] { return !shell.studyValidation; }, 120000) && settle(active), c.name + " Apply finishes");
        check(shell.loadedDesignHash == shell.design.sha256Hex(), c.name + " applied provenance matches the design");
        const QString generated = out.filePath(c.name + ".generated.fe");
        check(QFileInfo::exists(generated), c.name + " generated datafile written");
        if (!passed)
            return 1;
        if (shell.programRunner)
            shell.programRunner->checkpointFirst = false;
        button("designStudy_solve");
        check(shell.studyStatus.startsWith("Solve submitted"), c.name + " Solve: " + shell.studyStatus);
        check(wait([&] { return active.busy(); }, 20000) || active.ready, c.name + " Solve reaches the engine");
        const bool solved = settle(active, 1200000);
        check(solved, c.name + " Solve returns to a ready boundary");
        if (!solved)
            return 1;
        const double energy = number(active.stateValues["total_energy"]);
        const auto marker = active.stdoutBytes.size();
        active.submit("printf \"WALLS_CONVERGENCE %.17g %.17g\\n\",gui_converge_steps,abs(total_energy-gui_converge_previous)");
        settle(active);
        wait([&] { return active.stdoutBytes.mid(marker).contains("WALLS_CONVERGENCE"); });
        const auto convergence = QRegularExpression("WALLS_CONVERGENCE ([-+0-9.eE]+) ([-+0-9.eE]+)").match(QString::fromUtf8(active.stdoutBytes.mid(marker)));
        log << c.name << " fluid_solve steps " << convergence.captured(1) << " last energy change " << convergence.captured(2)
            << " tolerance " << shell.design.study.tolerance << " cap 2000\n";
        log << c.name << " converged_before_cap " << (convergence.hasMatch() && convergence.captured(1).toDouble() < 2000 ? "yes" : "no") << '\n';
        check(std::isfinite(energy), c.name + " solved energy is finite");
        const QString script = "fluid_solve\nprintf \"WALLS_ENERGY %.17g\\n\", total_energy\nq\nq\n";
        save(c.name + ".replay.cmd", script.toUtf8());
        QProcess cli;
        cli.setWorkingDirectory(active.workingDirectory());
        cli.start(QFileInfo(cliPath).absoluteFilePath(), {"-p1", "-x", "-f", out.filePath(c.name + ".replay.cmd"), generated});
        const bool started = cli.waitForStarted(5000);
        const bool finished = started && wait([&] { return cli.state() == QProcess::NotRunning; }, 1200000);
        if (started && !finished) {
            cli.kill();
            cli.waitForFinished(5000);
        }
        const auto cliOut = cli.readAllStandardOutput();
        const auto cliErr = cli.readAllStandardError();
        save(c.name + ".replay.stdout.txt", cliOut);
        save(c.name + ".replay.stderr.txt", cliErr);
        check(finished && cli.exitCode() == 0 && !cliErr.contains("ERROR"), c.name + " CLI replay exits cleanly");
        const auto match = QRegularExpression("WALLS_ENERGY ([-+0-9.eE]+)").match(QString::fromUtf8(cliOut));
        compare(energy, match.hasMatch() ? match.captured(1).toDouble() : NAN, 1e-12, c.name + " engine energy against fresh CLI replay");
        save(c.name + "-state.json", QJsonDocument(active.stateValues).toJson());
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
