// --verify-planar-cavity DIR (SE-FIT D2, Screen 10): the Planar cavity form in
// the real window. Preview without edits, table selection, refusals, Create,
// Undo, save, Apply to the engine, captures.
#include "shell.h"
#include "engine.h"
#include "theme.h"
#include "cad/cadshell.h"
#include "cad/planarcavitypanel.h"
#include "cad/refcache.h"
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
#include <QTreeWidget>
#include <QUndoStack>
#include <QtTest/QTest>
#include <array>
#include <cmath>

int verifyPlanarCavity(Shell &shell, Engine &engine, const QString &directory)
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

    // ASCII STL fixtures: a 40 x 30 x 20 mm box and four broken ones.
    using Tri = std::array<int, 3>;
    const QVector<Vec3> corners{{-20, -15, 0}, {20, -15, 0}, {20, 15, 0}, {-20, 15, 0}, {-20, -15, 20}, {20, -15, 20}, {20, 15, 20}, {-20, 15, 20}, {0, 0, 14}, {0, 0, 30}};
    const QVector<Tri> box{{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4}, {1, 2, 6}, {1, 6, 5}, {2, 3, 7}, {2, 7, 6}, {3, 0, 4}, {3, 4, 7}};
    auto write = [&](const QString &name, const QVector<Tri> &triangles) {
        QFile f(directory + "/" + name);
        QByteArray text = "solid cavity\n";
        for (const auto &t : triangles) {
            text += "facet normal 0 0 0\nouter loop\n";
            for (int k : t)
                text += QString("vertex %1 %2 %3\n").arg(corners[k].x).arg(corners[k].y).arg(corners[k].z).toLatin1();
            text += "endloop\nendfacet\n";
        }
        check(f.open(QIODevice::WriteOnly) && f.write(text + "endsolid cavity\n") > 0, "fixture " + name);
        return f.fileName();
    };
    auto leak = box, turned = box, fin = box, recess = box;
    leak.removeAt(2);
    std::swap(turned[5][1], turned[5][2]);
    fin.append({4, 6, 9});
    recess.remove(2, 2);
    recess += QVector<Tri>{{4, 5, 8}, {5, 6, 8}, {6, 7, 8}, {7, 4, 8}};
    const QString good = write("box.stl", box);

    auto label = [&](const char *name) { auto l = shell.findChild<QLabel *>(name); return l ? l->text() : QString("missing"); };
    auto status = [&] { return label("cavityStatus"); };
    auto button = [&](const char *name) { return shell.findChild<QPushButton *>(name); };
    auto choose = [&](const char *name, const QString &text) {
        auto b = shell.findChild<QComboBox *>(name);
        if (!b || b->findText(text) < 0)
            return check(false, QString("choice ") + name + " " + text);
        b->setCurrentText(text);
        Q_EMIT b->activated(b->currentIndex());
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
    auto open = [&](const QString &path) {
        Cad::openPlanarCavity(shell, path);
        return until([&] { return !status().startsWith("Reading") && status() != "missing"; }, 10000);
    };
    auto card = [&] { auto w = shell.findChild<QWidget *>("designStartCard"); return w && w->isVisible(); };

    shell.runDesignAction("design.new");
    auto d = FluidDesign::empty();
    d.name = "Box cavity";
    d.units = Units();
    d.gravity = Gravity();
    d.study.refinements = 0;
    shell.applyDesignEdit(d, "Planar cavity fixture");
    shell.designUndo.clear();
    shell.renderDesign();
    const auto before = shell.design.serialize();
    auto untouched = [&] { return shell.design.serialize() == before && shell.designUndo.count() == 0 && !QDir(Cad::cacheFolder(shell)).exists("*.evref") && QDir(Cad::cacheFolder(shell)).entryList({"*.evref"}).isEmpty(); };

    // Refusals: one reason each, no preview, no edit.
    struct Case { const char *name; QVector<Tri> triangles; const char *words, *shape, *normals; };
    for (const auto &c : {Case{"leak.stl", leak, "The shell leaks: 3 open edges", "No / not checked", "-"},
                          Case{"inverted.stl", turned, "Inconsistent normals: 1 of 12", "Yes / not checked", "Inconsistent"},
                          Case{"nonmanifold.stl", fin, "Nonmanifold: 1 edge", "No / not checked", "-"},
                          Case{"recess.stl", recess, "Not convex: the walls fold inward", "Yes / No", "-"}}) {
        const QString path = write(c.name, c.triangles);
        check(open(path) && status().contains(c.words) && status().contains("design is unchanged"), QString("10 ") + c.name + ": " + status());
        check(label("cavityShape") == c.shape && label("cavityNormals") == c.normals, QString("10 ") + c.name + " rows: " + label("cavityShape") + ", " + label("cavityNormals"));
        QTest::mouseClick(button("cavityCreate"), Qt::LeftButton);
        QTest::qWait(100);
        check(!button("cavityCreate")->isEnabled() && untouched() && shell.viewport->designScene().triangles.isEmpty(), QString("10 ") + c.name + " changes nothing and draws nothing");
        if (QString(c.name) == "recess.stl")
            shot("10-recess");
    }
    check(open(directory + "/absent.stl") && !button("cavityCreate")->isEnabled() && untouched(), "10 a missing file: " + status());

    // The box.
    check(open(good), "10 the box is read");
    auto table = [&] { return shell.findChild<QTreeWidget *>("cavityGroups"); };
    if (!check(table() && button("cavityCreate") && shell.propertiesDock->isVisible() && shell.propertiesScroll->isAncestorOf(table()), "10 the form is in Properties"))
        return 1;
    check(label("cavityInput") == QString("12 triangles ") + QChar(0x2192) + " 6 planes" && label("cavityShape") == "Yes / Yes" && label("cavityNormals") == "Inward", "10 " + label("cavityInput") + ", " + label("cavityShape") + ", " + label("cavityNormals"));
    check(label("cavityCapacity").startsWith("24000 mm") && label("cavitySize").startsWith("40 "), "10 " + label("cavitySize") + ", " + label("cavityCapacity"));
    check(shell.findChild<QComboBox *>("cavityUnit")->currentText() == "Millimetres" && shell.findChild<QLineEdit *>("cavityTolerance")->text() == "0.001", "10 approved unit and tolerance");
    auto row = [&](int i) { auto t = table()->topLevelItem(i); return t ? t->text(0) + "|" + t->text(1) + "|" + t->text(2) : QString(); };
    check(table()->topLevelItemCount() == 3 && row(0) == "Floor|2|+Z" && row(1) == QString("Lid|2|") + QChar(0x2212) + "Z"
        && row(2) == QString("Sides|8|") + QChar(0x00b1) + "X, " + QChar(0x00b1) + "Y", "10 groups " + row(0) + " " + row(1) + " " + row(2));
    check(untouched() && !shell.viewport->designScene().triangles.isEmpty() && !card(), "10 the preview draws and changes no document");
    check(status().contains("radius 5 mm") && status().contains("toward the wall Lid"), "10 seed and potential: " + status());
    const auto &scene = shell.viewport->designScene();
    check(std::fabs(scene.high[0] - 0.020) < 1e-6 && std::fabs(scene.high[2] - 0.020) < 1e-6 && std::fabs(scene.low[1] + 0.015) < 1e-6, "10 drawn at its size");
    int inside = 0;
    double low = 1e9, high = -1e9;
    for (double x : {-0.02, 0.02}) for (double y : {-0.015, 0.015}) for (double z : {0., 0.02}) {
        const double p[3] = {x, y, z};
        QPointF at;
        if (shell.viewport->projectPoint(p, &at) && shell.viewport->rect().contains(at.toPoint())) {
            ++inside;
            low = std::min(low, at.y());
            high = std::max(high, at.y());
        }
    }
    check(inside == 8 && high - low > shell.viewport->height() / 3.0, QString("10 the box is in view, %1 px high").arg(high - low, 0, 'f', 0));
    // The small windows: nothing is cut off sideways and Create can be reached.
    for (const QSize &window : {QSize(1280, 800), QSize(1000, 768)}) {
        shell.setFixedSize(window);
        shell.renderDesign();
        QTest::qWait(400);
        const QString at = QString("%1 x %2").arg(window.width()).arg(window.height());
        auto area = shell.propertiesScroll->viewport();
        QStringList cut;
        for (const char *name : {"cavitySource", "cavityUnit", "cavityTolerance", "cavityInput", "cavitySize", "cavityShape", "cavityNormals", "cavityCapacity",
                                 "cavityGroups", "cavitySeed", "cavityPotential", "cavityStatus", "cavityNote", "cavityCancel", "cavityCreate"}) {
            auto w = shell.findChild<QWidget *>(name);
            if (!w) {
                cut.append(QString(name) + " missing");
                continue;
            }
            shell.propertiesScroll->ensureWidgetVisible(w, 0, 0);
            const QRect r(w->mapTo(area, QPoint(0, 0)), w->size());
            if (!w->isVisible() || !area->rect().contains(r) || w->width() < std::min(w->minimumSizeHint().width(), area->width()))
                cut.append(name);
        }
        check(shell.size() == window && cut.isEmpty(), "10 every row fits at " + at + (cut.isEmpty() ? QString() : ": " + cut.join(", ")));
        shot(QString("10-%1").arg(window.width()));
    }
    shell.setFixedSize(1440, 900);
    shell.renderDesign();
    QTest::qWait(400);
    // Selection comes from the table, not from picks in the view.
    auto highlighted = [&] {
        const auto &t = Theme::tokens(Theme::current());
        QSet<Id> ids;
        for (const auto &x : shell.viewport->designScene().triangles)
            if (std::fabs(x.rgba[0] - t.selection.redF()) < 1e-3 && std::fabs(x.rgba[2] - t.selection.blueF()) < 1e-3)
                ids.insert(x.feature);
        return int(ids.size());
    };
    table()->setCurrentItem(table()->topLevelItem(1));
    QTest::qWait(100);
    check(highlighted() == 1, "10 selecting Lid marks one wall");
    shot("10-lid");
    check(highlighted() == 1 && table()->selectedItems().size() == 1, "10 the selection survives a redraw");
    table()->setCurrentItem(table()->topLevelItem(2));
    QTest::qWait(100);
    check(highlighted() == 4, "10 selecting Sides marks four walls");
    table()->topLevelItem(2)->setExpanded(true);
    table()->setCurrentItem(table()->topLevelItem(2)->child(1));
    QTest::qWait(100);
    check(highlighted() == 1 && table()->topLevelItem(2)->childCount() == 4, "10 one side marks one wall");
    check(untouched(), "10 selecting changes no document");
    // Potential, seed, unit and tolerance.
    choose("cavityPotential", "Zero gravity");
    check(status().contains("No gravity"), "10 zero gravity: " + status());
    choose("cavityPotential", "Uniform gravity");
    auto seed = shell.findChild<QCheckBox *>("cavitySeed");
    const auto count = shell.viewport->designScene().triangles.size();
    QTest::mouseClick(seed, Qt::LeftButton, {}, QPoint(8, seed->height() / 2));
    check(!seed->isChecked() && shell.viewport->designScene().triangles.size() < count, "10 the seed can be left out");
    QTest::mouseClick(seed, Qt::LeftButton, {}, QPoint(8, seed->height() / 2));
    choose("cavityUnit", "Feet");
    check(label("cavityCapacity").startsWith("6.79") && button("cavityCreate")->isEnabled(), "10 feet: " + label("cavitySize") + ", " + label("cavityCapacity"));
    choose("cavityUnit", "Metres");
    check(label("cavityCapacity").startsWith("2.4e+13"), "10 metres: " + label("cavityCapacity"));
    choose("cavityUnit", "Millimetres");
    auto type = [&](const QString &text) { auto e = shell.findChild<QLineEdit *>("cavityTolerance"); e->setText(text); Q_EMIT e->textEdited(text); QTest::qWait(50); };
    type("1");
    check(status().contains("too thin") && !button("cavityCreate")->isEnabled() && shell.viewport->designScene().triangles.isEmpty(), "10 tolerance 1: " + status());
    type("oops");
    check(status().contains("Group tolerance") && !button("cavityCreate")->isEnabled(), "10 tolerance oops: " + status());
    type("0.001");
    check(button("cavityCreate")->isEnabled() && untouched(), "10 valid again and still no edit");
    table()->clearSelection();
    table()->topLevelItem(2)->setExpanded(false);
    QTest::qWait(100);
    shot("10");
    auto scroll = shell.propertiesScroll;
    check(scroll->horizontalScrollBar()->maximum() == 0, "10 no horizontal scrolling");
    log << "vertical scroll range " << scroll->verticalScrollBar()->maximum() << '\n';
    for (auto w : {static_cast<QWidget *>(shell.findChild<QLabel *>("cavityStatus")), static_cast<QWidget *>(button("cavityCreate"))}) {
        scroll->ensureWidgetVisible(w);
        QTest::qWait(50);
        check(QRegion(w->rect()).subtracted(w->visibleRegion()).isEmpty(), "10 " + w->objectName() + " is reachable and whole");
    }
    // Cancel, then Create.
    QTest::mouseClick(button("cavityCancel"), Qt::LeftButton);
    QTest::qWait(200);
    check(!table() && untouched() && shell.viewport->designScene().triangles.isEmpty() && card(), "10 Cancel leaves the design as it was");
    open(good);
    QTest::mouseClick(button("cavityCreate"), Qt::LeftButton);
    QTest::qWait(400);
    check(shell.designUndo.count() == 1 && shell.design.features.size() == 7 && shell.design.references.size() == 1 && !table(), "10 Create is one Undo step with six walls and a bubble");
    if (shell.design.references.isEmpty())
        return 1;
    const auto applied = shell.design;
    const auto source = applied.references[0];
    const auto data = Cad::referenceData(shell, source);
    check(source.hidden && source.name == "box.stl" && source.source.units == "mm" && source.source.sha256.size() == 64 && data && data->faces.size() == 6, "10 the source, its hash and its groups are kept");
    int linked = 0;
    for (const auto &f : applied.features)
        if (f.role == Role::Wall && f.link.reference == source.id && data)
            for (const auto &face : data->faces)
                linked += f.link.face.toInt() == face.index && f.link.key.toUtf8() == face.fingerprint;
    check(linked == 6, "10 each wall links to its own source group");
    shot("10-applied");
    shell.designUndo.undo();
    QTest::qWait(200);
    check(shell.design.serialize() == before, "10 Undo returns the design");
    shell.designUndo.redo();
    QTest::qWait(200);
    QString saved;
    check(shell.saveDesign(directory + "/cavity.fe", &saved) && shell.runDesignAction("design.study_apply")
        && until([&] { return shell.loadedDesignHash == shell.design.sha256Hex() && shell.loadedDesignGeneration == engine.stateGeneration && idle(); }, 60000), "10 the design saves and applies to the engine");
    // A new, dimensionless design takes the file's unit.
    shell.designUndo.setClean();
    shell.runDesignAction("design.new");
    QTest::qWait(200);
    if (check(shell.design.units.system == "dimensionless" && open(good), "10 a new dimensionless design")) {
        check(status().contains("dimensionless to millimetres") && label("cavityCapacity").startsWith("24000 mm") && shell.design.units.system == "dimensionless", "10 " + status());
        choose("cavityUnit", "Design lengths");
        check(label("cavityCapacity") == "24000" && button("cavityCreate")->isEnabled() && !status().contains("changes from"), "10 design lengths: " + label("cavityCapacity") + " " + status());
    }
    Cad::closePlanarCavity(shell);
    Theme::setOverride(std::nullopt);
    log << (pass ? "RESULT PASS" : "RESULT FAIL") << '\n';
    return pass ? 0 : 1;
}
