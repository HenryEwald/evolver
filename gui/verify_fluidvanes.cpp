// --verify-fluid-vanes DIR (Task 15, ZV2): the zero-thickness vane Design
// workflow through the production controls in an exposed off-desktop window.
// The homework vane and Gas annulus are sketched with the line tool, the vane
// becomes a Zero (vane) obstacle in Properties, the Gas annulus is extruded
// with the Liquid fill fraction extent, and the starting shape is chosen with
// the presets, the seed map and the variant table. The document starts from a
// base holding only units, fluids, gravity, the DomedTank and its contact
// angle. Pixel probes pin Dark and Legacy and compose expected colours from the
// sampled background. The parent run applies the generated model through the
// production Apply and compares an independent typed engine and a fresh CLI at
// one identical schedule; children at QT_SCALE_FACTOR 1.5 and 2 repeat the
// Design and capture steps only (Task 9 owns the reference numerics).
#include "shell.h"
#include "engine.h"
#include "ribbon.h"
#include "theme.h"
#include "viewport.h"
#include "verifycapture.h"
#include "verify_sync.h"
#include "authoring/validation.h"
#include "fluid/commanddialog.h"
#include "fluid/seedmap.h"
#include "fluid/sketchsnap.h"
#include "fluid/zerovanegen.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTabBar>
#include <QTableWidget>
#include <QTextStream>
#include <QToolButton>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

namespace {
const char *childVariable = "EVOLVER_FLUID_VANES_CHILD";

// Units, fluids, gravity, the tank and its contact angle: the parts of the
// homework fixture the vane workflow does not create (zerovanefixture.h values).
Fluid::FluidDesign baseDocument(Fluid::Id *tankId)
{
    using namespace Fluid;
    auto d = FluidDesign::empty();
    d.name = "Zero-vane homework tank";
    d.units.system = "dimensionless";
    d.fluids[0].name = "Liquid";
    d.fluids[0].density = "1";
    d.fluids[1].name = "Gas";
    d.fluids[1].density = "0";
    d.fluids[1].tension = "1";
    d.gravity.enabled = true;
    d.gravity.bond = "0";
    d.gravity.direction = {"0", "1", "0"};
    Feature tank;
    tank.id = Authoring::newAuthorId();
    tank.name = "Tank";
    tank.kind = FeatureKind::DomedTank;
    tank.role = Role::Wall;
    tank.dims = {{"radius", "1"}, {"length", "1.2"}, {"low_aspect", "0.5"}, {"high_aspect", "0.5"}, {"wall", "0.05"}};
    d.features = {tank};
    d.angles = {{d.fluids[1].id, tank.id, "0"}};
    *tankId = tank.id;
    return d;
}
QColor composite(const QColor &fg, double alpha, const QColor &bg)
{
    return QColor::fromRgbF(fg.redF() * alpha + bg.redF() * (1 - alpha), fg.greenF() * alpha + bg.greenF() * (1 - alpha),
                            fg.blueF() * alpha + bg.blueF() * (1 - alpha));
}
bool within(const QColor &a, const QColor &b, int tolerance = 12)
{
    return std::abs(a.red() - b.red()) <= tolerance && std::abs(a.green() - b.green()) <= tolerance && std::abs(a.blue() - b.blue()) <= tolerance;
}
}

int verifyFluidVanes(Shell &shell, Engine &engine, const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    log.setRealNumberPrecision(17);
    bool passed = true;
    auto check = [&](bool ok, const QString &text) {
        log << (ok ? "PASS " : "FAIL ") << text << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto predicate, int limit = 30000) {
        QElapsedTimer clock;
        clock.start();
        while (!predicate() && clock.elapsed() < limit)
            QTest::qWait(20);
        return predicate();
    };
    auto settle = [&] { return wait([&] { return engine.failed || engine.finished || (engine.ready && !engine.busy()); }, 120000) && !engine.failed && !engine.finished; };
    const bool child = qEnvironmentVariableIsSet(childVariable);
    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR", "1");
    check(settle(), "real engine ready");
    const QString renderer = shell.viewport->renderer.toLower();
    log << "platform " << QGuiApplication::platformName() << " renderer " << shell.viewport->renderer << " GL " << shell.viewport->version << '\n';
    check(QGuiApplication::platformName() == "windows" && shell.isVisible() && shell.windowHandle()->isExposed()
          && shell.frameGeometry().right() < 0 && shell.frameGeometry().bottom() < 0, "real window exposed off desktop");
    check(shell.viewport->isValid() && !renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe")
          && !renderer.contains("gdi generic"), "real hardware OpenGL");
    const double displayScale = Verify::systemScale(&shell);
    const double dpr = shell.devicePixelRatioF();
    log << "requested QT_SCALE_FACTOR " << scale << " display scale " << displayScale << " actual DPR " << dpr << '\n';
    check(std::fabs(dpr - scale.toDouble() * displayScale) < 1e-9, "actual DPR equals requested factor times display scale");
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))
        autosave->setChecked(false);
    // Pin Dark and Legacy so pixel evidence is comparable (VD-5).
    Theme::setOverride(Theme::Scheme::Dark);
    if (auto app = qobject_cast<QApplication *>(QCoreApplication::instance()))
        Theme::apply(*app);
    shell.viewport->setPresentation(ViewPresentation::legacy());
    shell.setMinimumSize(1600, 960);
    shell.resize(1600, 960);
    const auto &tokens = Theme::tokens(Theme::Scheme::Dark);
    const int engineHistory = shell.historyRecords.size();
    const auto revisionBefore = engine.stateRevision;
    const auto generationBefore = engine.stateGeneration;
    const auto energyBefore = engine.stateValues.value("total_energy").toVariant().toString();
    auto mode = shell.findChild<QComboBox *>("workspaceMode");
    check(mode != nullptr, "workspace switch exists");
    if (!mode)
        return 1;
    mode->setCurrentIndex(2);
    QTest::qWait(200);
    Id tank;
    shell.applyDesignEdit(baseDocument(&tank), "Fluid vanes route base");
    shell.designUndo.clear();
    QTest::qWait(200);
    auto &v = *shell.viewport;

    auto windowClick = [&](QWidget *w, QPoint at) {
        QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, w->mapTo(&shell, at));
        QTest::qWait(60);
    };
    auto tab = [&](const QString &name) {
        auto tabs = shell.findChild<QTabBar *>("designRibbonTabs");
        int index = -1;
        for (int i = 0; tabs && i < tabs->count(); ++i)
            if (tabs->tabText(i) == name)
                index = i;
        check(tabs && index >= 0, "ribbon tab " + name);
        if (tabs && index >= 0 && tabs->currentIndex() != index)
            windowClick(tabs, tabs->tabRect(index).center());
        QTest::qWait(100);
    };
    auto ribbonClick = [&](const QString &id) {
        auto control = shell.ribbon ? shell.ribbon->button(id) : nullptr;
        const bool shown = control && control->isVisible() && control->isEnabled();
        check(shown, "visible enabled ribbon action " + id);
        if (shown)
            windowClick(control, control->rect().center());
        QTest::qWait(100);
        return shown;
    };
    auto view = [&](const QString &name) {
        if (auto a = v.findChild<QAction *>("viewport." + name))
            a->trigger();
        wait([&] { return !v.navigation.animating(); });
        QTest::qWait(80);
    };
    auto browserItem = [&](const Id &id) -> QTreeWidgetItem * {
        auto tree = shell.findChild<QTreeWidget *>("designTree");
        QTreeWidgetItem *found = nullptr;
        for (QTreeWidgetItemIterator it(tree); tree && *it; ++it)
            if ((*it)->data(0, Qt::UserRole).toString() == id)
                found = *it;
        return found;
    };
    auto browserClick = [&](const Id &id) {
        auto found = browserItem(id);
        check(found != nullptr, "Browser lists " + id);
        if (!found)
            return;
        auto tree = found->treeWidget();
        tree->scrollToItem(found);
        windowClick(tree->viewport(), tree->visualItemRect(found).center());
        check(shell.designSelection == id, "Browser click selects " + id);
    };
    auto visible = [&](const Id &id, bool on) {
        if (auto item = browserItem(id))
            item->setCheckState(0, on ? Qt::Checked : Qt::Unchecked);
        QTest::qWait(150);
        check(shell.designHidden.contains(id) != on, QString("Browser visibility ") + (on ? "shows " : "hides ") + id);
    };
    auto capture = [&](const QString &name) {
        QTest::qWait(150);
        const bool window = Verify::captureWindow(&shell, out, name);
        auto picture = shell.grab();
        QPainter painter(&picture);
        painter.drawImage(QRect(v.mapTo(&shell, QPoint()), v.size()), v.grabFramebuffer());
        painter.end();
        const bool composited = picture.save(out.filePath(name + "-composited.png"));
        log << "capture " << name << " logical " << shell.width() << 'x' << shell.height() << " physical " << picture.width() << 'x' << picture.height()
            << " DPR " << picture.devicePixelRatio() << '\n';
        check(window && composited, "whole-window capture " + name + " at scale " + scale);
    };
    auto crop = [&](QWidget *w, const QString &name) {
        if (!w) {
            check(false, "crop " + name + " widget exists");
            return QImage();
        }
        const auto image = w->grab().toImage();
        image.save(out.filePath(name + ".png"));
        log << "crop " << name << " logical " << w->width() << 'x' << w->height() << " physical " << image.width() << 'x' << image.height()
            << " DPR " << image.devicePixelRatio() << '\n';
        return image;
    };
    // The framebuffer is premultiplied and translucent triangles lower its alpha
    // (the blend also applies to alpha), so compare the premultiplied colour that
    // the GL blend produced; pixelColor alone would un-premultiply it.
    auto fbPixel = [&](const QImage &fb, QPointF logical) {
        const QPoint p = (logical * dpr).toPoint();
        if (!fb.rect().contains(p))
            return QColor();
        const QColor c = fb.pixelColor(p);
        log << "framebuffer " << p.x() << ',' << p.y() << " stored " << c.name(QColor::HexArgb) << '\n';
        return QColor::fromRgbF(c.redF() * c.alphaF(), c.greenF() * c.alphaF(), c.blueF() * c.alphaF());
    };
    auto imagePixel = [&](const QImage &image, QPointF logical) {
        const QPoint p = (logical * image.devicePixelRatio()).toPoint();
        return image.rect().contains(p) ? image.pixelColor(p) : QColor();
    };
    auto probe = [&](const QString &name, QPointF logical, const QColor &actual, const QColor &expected, int tolerance = 12) {
        log << "probe " << name << " logical " << logical.x() << ',' << logical.y() << " physical " << (logical * dpr).x() << ','
            << (logical * dpr).y() << " actual " << actual.name() << " expected " << expected.name() << '\n';
        check(actual.isValid() && within(actual, expected, tolerance), "pixel " + name + " within " + QString::number(tolerance) + "/channel");
    };

    // Sketch with the production line tool, on the adaptive 0.05 grid.
    auto sketchChain = [&](const QVector<QPointF> &points) {
        tab("SKETCH");
        ribbonClick("design.sketch_tool_line");
        for (const auto &p : points + QVector<QPointF>{points.first()}) {
            const QPoint pixel = v.sketchPixel(p).toPoint();
            const bool onIt = v.rect().contains(pixel) && shell.childAt(v.mapTo(&shell, pixel)) == &v;
            if (!onIt)
                log << "sketch point " << p.x() << ',' << p.y() << " pixel " << pixel.x() << ',' << pixel.y() << " not on the viewport\n";
            QTest::mouseMove(shell.windowHandle(), v.mapTo(&shell, pixel));
            QTest::qWait(30);
            QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, v.mapTo(&shell, pixel));
            QTest::qWait(50);
        }
        ribbonClick("design.sketch_tool_select");
    };
    auto drawSketch = [&](SketchPlane plane, const QString &name, const QVector<QVector<QPointF>> &chains) -> Id {
        check(shell.newSketch(plane, "0"), "new sketch " + name);
        QTest::qWait(300);
        v.zoomBy(200 / v.sketchPixelsPerUnit());
        QTest::qWait(300);
        log << "sketch " << name << " pixels per unit " << v.sketchPixelsPerUnit() << " grid " << adaptiveGridStep(v.sketchPixelsPerUnit()) << '\n';
        for (const auto &chain : chains)
            sketchChain(chain);
        const Sketch drawn = shell.design.sketches.last();
        // Every fixture corner is exactly one used sketch point (the grid lands on the
        // decimal value), joined in closed loops; the sketch's own origin point is unused.
        QSet<int> used;
        for (const auto &e : drawn.entities)
            used << e.a << e.b;
        int matched = 0;
        int corners = 0;
        for (const auto &chain : chains)
            for (const auto &p : chain) {
                ++corners;
                for (const auto &q : drawn.points)
                    if (used.contains(q.id) && q.x == p.x() && q.y == p.y()) {
                        ++matched;
                        break;
                    }
            }
        check(matched == corners && used.size() == corners && drawn.entities.size() == corners,
              QString("%1 drawn with %2/%3 corners exactly (%4 used points, %5 lines)").arg(name).arg(matched).arg(corners)
                  .arg(used.size()).arg(drawn.entities.size()));
        tab("SKETCH");
        ribbonClick("design.sketch_finish");
        QTest::qWait(200);
        check(!shell.sketchController, name + " finished");
        return drawn.id;
    };
    tab("DESIGN");
    const Id vaneSketch = drawSketch(SketchPlane::XZ, "Vane outline",
        {{{0, -1.3}, {1.3, -1.3}, {1.3, -0.6}, {0.15, -0.6}, {0.15, 0.95}, {1.3, 0.95}, {1.3, 1.3}, {0, 1.3}}});
    const Id gasSketch = drawSketch(SketchPlane::XY, "Gas annulus",
        {{{0.9, 0}, {0, 0.9}, {-0.9, 0}, {0, -0.9}}, {{0.3, 0}, {0, 0.3}, {-0.3, 0}, {0, -0.3}}});

    // Obstacle, Zero (vane), four copies through Properties.
    tab("DESIGN");
    browserClick(vaneSketch);
    int undo = shell.designUndo.index();
    ribbonClick("design.role_obstacle");
    Id vanes;
    for (const auto &f : shell.design.features)
        if (f.role == Role::Obstacle)
            vanes = f.id;
    check(!vanes.isEmpty() && shell.designUndo.index() == undo + 1, "closed vane sketch becomes an obstacle with one Undo");
    if (shell.propertiesDock) {
        shell.propertiesDock->show();
        shell.propertiesDock->raise();
    }
    browserClick(vanes);
    auto thickness = shell.findChild<QComboBox *>("designObstacleThickness");
    check(thickness && thickness->currentText() == "Finite" && thickness->minimumWidth() >= 160 && thickness->height() >= 28, "Thickness starts Finite, 160x28");
    undo = shell.designUndo.index();
    if (thickness) {
        thickness->setFocus();
        QTest::keyClick(thickness, Qt::Key_Down);
        QTest::qWait(200);
    }
    check(shell.design.feature(vanes)->dims.value("thickness") == "zero" && shell.designUndo.index() == undo + 1, "Zero (vane) is one Undo");
    auto half = shell.findChild<QLineEdit *>("designObstacleHalfThickness");
    check(half && !half->isVisible(), "Zero hides Half thickness");
    auto copies = shell.findChild<QSpinBox *>("designObstacleCopies");
    undo = shell.designUndo.index();
    if (copies) {
        copies->setFocus();
        QTest::keyClick(copies, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClicks(copies, "4");
        QTest::keyClick(copies, Qt::Key_Return);
        QTest::qWait(200);
    }
    check(shell.design.feature(vanes)->dims.value("copies") == "4" && shell.designUndo.index() == undo + 1, "Copies 4 is one Undo");

    // Gas annulus: Extrude with Role Gas and the Liquid fill fraction extent.
    browserClick(gasSketch);
    tab("DESIGN");
    ribbonClick("design.create_9");
    check(wait([&] { return !shell.commandDialog.isNull(); }, 2000), "Extrude dialog opens");
    auto field = [&](const QString &key) { return shell.commandDialog ? shell.commandDialog->findChild<QWidget *>("commandField_" + key) : nullptr; };
    auto choose = [&](const QString &key, const QString &text) {
        for (int step = 0; step < 4; ++step) {
            auto box = qobject_cast<QComboBox *>(field(key));
            if (!box || box->currentText() == text)
                break;
            box->setFocus();
            QTest::keyClick(box, Qt::Key_Down);
            QTest::qWait(150);
        }
        auto box = qobject_cast<QComboBox *>(field(key));
        check(box && box->currentText() == text, "dialog " + key + " is " + text);
    };
    auto type = [&](const QString &key, const QString &text) {
        auto input = qobject_cast<QLineEdit *>(field(key));
        if (input) {
            input->setFocus();
            QTest::keyClick(input, Qt::Key_A, Qt::ControlModifier);
            QTest::keyClicks(input, text);
            QTest::qWait(150);
        }
        check(input && input->text() == text, "typed " + text + " into " + key);
    };
    const int previewUndo = shell.designUndo.index();
    const auto previewBytes = shell.design.serialize();
    choose("role", "Gas");
    choose("extent", "Liquid fill fraction");
    type("distance", "0.8");
    if (auto symmetric = qobject_cast<QCheckBox *>(field("symmetric")))
        if (!symmetric->isChecked())
            QTest::mouseClick(symmetric, Qt::LeftButton, Qt::NoModifier, QPoint(8, symmetric->height() / 2));
    QTest::qWait(150);
    auto extent = qobject_cast<QComboBox *>(field("extent"));
    check(extent && extent->height() >= 28 && extent->minimumWidth() >= 160, "Extent row at least 28 high and 160 wide");
    auto derivedDistance = shell.commandDialog ? shell.commandDialog->findChild<QLabel *>("commandExtentDistance") : nullptr;
    check(derivedDistance && derivedDistance->isVisible() && derivedDistance->text().startsWith("Computed distance: ")
          && derivedDistance->text().contains("Liquid fraction; gas volume = (1-fill) x tank volume"),
          "fill readout " + (derivedDistance ? derivedDistance->text().replace('\n', " | ") : QString()));
    check(shell.design.serialize() == previewBytes && shell.designUndo.index() == previewUndo, "Extrude preview leaves the document unchanged");
    v.fit();
    wait([&] { return !v.navigation.animating(); });
    view("isometric");
    capture("extrude-fill");
    crop(shell.commandDialog, "extrude-fill-dialog");
    if (auto ok = shell.commandDialog ? shell.commandDialog->findChild<QPushButton *>("commandDialogOk") : nullptr)
        ok->click();
    QTest::qWait(300);
    Id gas;
    for (const auto &f : shell.design.features)
        if (f.role == Role::Gas)
            gas = f.id;
    const Feature *gasFeature = shell.design.feature(gas);
    check(gasFeature && gasFeature->dims.value("extent") == "fill" && gasFeature->dims.value("extent_value") == "0.8" && gasFeature->symmetric
          && shell.designUndo.index() == previewUndo + 1, "Gas Extrude saved with fill 0.8, symmetric, one Undo");

    // Derived constraints of the Zero obstacle.
    browserClick(vanes);
    auto window = shell.findChild<QLabel *>("designVaneWindow");
    auto sectors = shell.findChild<QLabel *>("designVaneSectorCount");
    auto tree = shell.findChild<QTreeWidget *>("designVaneConstraintList");
    check(window && window->text() == "r = 0.15 .. 1; z = -0.6 .. 0.95 (model units)" && sectors && sectors->text() == "4",
          "derived window and four sectors: " + (window ? window->text() : QString()));
    QStringList groups;
    for (int i = 0; tree && i < tree->topLevelItemCount(); ++i)
        groups << tree->topLevelItem(i)->text(0);
    check(groups.filter("Vane ").join(",") == "Vane +x,Vane +y,Vane -x,Vane -y" && tree->editTriggers() == QAbstractItemView::NoEditTriggers,
          "derived constraints grouped +x/+y/-x/-y, read only");
    auto layout = zeroVaneLayout(shell.design);
    check(layout.errors.isEmpty() && layout.set.count == 4, "complete zero-vane layout: " + layout.errors.join("; "));
    QStringList planes;
    for (const auto &c : layout.constraints.list)
        if (c.name.startsWith("zv_plane_"))
            planes << c.name + ": " + c.expression;
    log << "derived planes " << planes.join(" | ") << '\n';
    check(planes.size() == 2 && planes.contains("zv_plane_1: y") && planes.contains("zv_plane_2: x"), "two seam planes y = 0 and x = 0");
    v.fit();
    wait([&] { return !v.navigation.animating(); });
    view("isometric");
    capture("derived");
    crop(shell.propertiesDock, "derived-properties");
    if (shell.propertiesDock)
        check(shell.propertiesDock->width() >= 320 && shell.propertiesDock->width() <= 420, QString("Properties width %1 within 320..420").arg(shell.propertiesDock->width()));

    // Scene: orientation, clipped vanes, windows, seed caps.
    auto sceneCounts = [&](int *vaneTriangles, int *caps, int *seed) {
        *vaneTriangles = *caps = *seed = 0;
        for (const auto &t : v.designScene().triangles) {
            *vaneTriangles += t.feature == vanes;
            *seed += t.feature == gas;
            *caps += t.feature == gas && t.face == -2;
        }
    };
    int vaneTriangles = 0, caps = 0, seedTriangles = 0;
    sceneCounts(&vaneTriangles, &caps, &seedTriangles);
    double signedVolume = 0;
    bool oriented = true;
    for (const auto &t : v.designScene().triangles) {
        if (t.feature != gas)
            continue;
        const Vec3 a{t.p[0][0], t.p[0][1], t.p[0][2]}, b{t.p[1][0], t.p[1][1], t.p[1][2]}, c{t.p[2][0], t.p[2][1], t.p[2][2]};
        const Vec3 n{t.n[0], t.n[1], t.n[2]};
        oriented &= dot(cross(b - a, c - a), n) > 0;
        signedVolume += dot(a, cross(b, c)) / 6;
    }
    log << "scene vane triangles " << vaneTriangles << " seed " << seedTriangles << " caps " << caps << " window lines " << v.designScene().windowLines.size()
        << " seam lines " << v.designScene().contactLines.size() << " seed volume " << signedVolume << " target " << layout.seed.volume << '\n';
    check(oriented && seedTriangles == layout.seed.mesh.triangles.size() && std::fabs(signedVolume - layout.seed.volume) <= 1e-5 * layout.seed.volume,
          "every seed triangle is counter-clockwise about its outward normal and encloses the seed volume");
    check(vaneTriangles > 0 && !v.designScene().windowLines.isEmpty() && !v.designScene().contactLines.isEmpty() && caps == 0,
          "W4: clipped orange vanes, teal windows and seams, no amber caps");

    // Starting shape: presets, the map and the variant table.
    browserClick(gas);
    auto extentRow = shell.findChild<QLabel *>("designExtrudeExtent");
    check(extentRow && extentRow->text().startsWith("Liquid fill fraction 0.8") && !shell.findChild<QLineEdit *>("designProperty_distance")
          && !shell.findChild<QLineEdit *>("designProperty_dim_extent") && !shell.findChild<QLineEdit *>("designProperty_dim_extent_value"),
          "Gas Properties show the fill extent read-only, with no unused Distance or raw extent rows");
    auto map = static_cast<SeedMap *>(shell.findChild<QWidget *>("designSeedMap"));
    auto preset = shell.findChild<QComboBox *>("designSeedPreset");
    check(map && map->width() >= 240 && map->height() >= 240 && map->accessibleName() == "Starting shape seed map", "seed map at least 240x240");
    check(preset && preset->currentText() == "W4 ring" && preset->height() >= 28, "preset W4 ring, 28 high");
    // No label or control of the group intersects another or leaves the group.
    if (auto group = shell.findChild<QGroupBox *>("designGasStartingShape")) {
        QVector<QRect> rects;
        bool inside = true;
        for (auto w : group->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
            if (!w->isVisible())
                continue;
            inside &= group->rect().contains(w->geometry());
            rects << w->geometry();
        }
        bool apart = true;
        for (int i = 0; i < rects.size(); ++i)
            for (int j = i + 1; j < rects.size(); ++j)
                apart &= !rects[i].intersects(rects[j]);
        check(inside && apart, QString("Starting shape: %1 controls inside the group without overlap").arg(rects.size()));
    }
    v.fit();
    wait([&] { return !v.navigation.animating(); });
    view("isometric");
    capture("ring");
    const QImage ringMap = crop(map, "ring-map");
    crop(shell.propertiesDock, "ring-properties");
    for (int step = 0; step < 2; ++step) {
        preset = shell.findChild<QComboBox *>("designSeedPreset");
        if (preset) {
            preset->setFocus();
            QTest::keyClick(preset, Qt::Key_Down);
            QTest::qWait(250);
        }
    }
    preset = shell.findChild<QComboBox *>("designSeedPreset");
    check(preset && preset->currentText() == "W2" && shell.design.feature(gas)->dims.value("seed_state") == seedStateText(standardSeeds(4)[2].state),
          "preset W2 saved through the Properties combo");
    sceneCounts(&vaneTriangles, &caps, &seedTriangles);
    check(caps > 0, QString("W2 shows amber caps (%1 triangles)").arg(caps));
    capture("w2");
    map = static_cast<SeedMap *>(shell.findChild<QWidget *>("designSeedMap"));
    const QImage w2Map = crop(map, "w2-map");
    // Map probes on W2: kept and empty sectors, and the -x cap glyph.
    if (map) {
        const auto l = seedMapLayout(map->size(), 4);
        auto mid = [&](int k) { const double a = (k + 0.5) * M_PI / 2; return l.centre + QPointF(std::cos(a), -std::sin(a)) * (0.5 * (l.hole + l.radius)); };
        const QColor fluid = [] { QColor c("#4b9cdb"); return c; }();
        probe("kept sector 0", mid(0), imagePixel(w2Map, mid(0)), composite(fluid, 0.55, tokens.panel));
        probe("empty sector 2", mid(2), imagePixel(w2Map, mid(2)), tokens.raised);
        const QPointF capAt = seedMapToggle(l, 2) + QPointF(0, 3);   // copy 2 at 9 o'clock: bar is horizontal, sample beside it
        probe("cap glyph at -x", capAt, imagePixel(w2Map, capAt), tokens.warning);
    }
    // Invalid map candidate: shown, never committed; Revert restores.
    const auto savedBytes = shell.design.serialize();
    undo = shell.designUndo.index();
    if (map) {
        const auto l = seedMapLayout(map->size(), 4);
        // Dropping sector 0 of W2 leaves sectors 3 and 1 apart: invalid.
        const double a = 0.5 * M_PI / 2;
        const QPointF at = l.centre + QPointF(std::cos(a), -std::sin(a)) * (0.5 * (l.hole + l.radius));
        QTest::mouseClick(map, Qt::LeftButton, Qt::NoModifier, at.toPoint());
        QTest::qWait(200);
    }
    auto summary = shell.findChild<QLabel *>("designSeedSummary");
    auto revert = shell.findChild<QPushButton *>("designSeedRevert");
    check(summary && summary->text().startsWith("Invalid: ") && revert && revert->isVisible() && shell.design.serialize() == savedBytes
          && shell.designUndo.index() == undo, "invalid map candidate shown with Revert, document unchanged: " + (summary ? summary->text() : QString()));
    capture("invalid-map");
    crop(map, "invalid-map");
    crop(shell.propertiesDock, "invalid-properties");
    if (revert)
        revert->click();
    QTest::qWait(100);
    check(summary && summary->text().startsWith("Valid: W2"), "Revert restores W2");
    // Save the custom-free W2 as a variant? It is already a preset; saving refuses the duplicate.
    if (auto add = shell.findChild<QPushButton *>("designSeedAddVariant"))
        add->click();
    if (auto save = shell.findChild<QPushButton *>("designSeedVariantSave"))
        save->click();
    auto nameError = shell.findChild<QLabel *>("designSeedVariantError");
    check(nameError && nameError->isVisible() && nameError->text().contains("already saved as W2") && shell.designUndo.index() == undo,
          "a preset state is not saved twice: " + (nameError ? nameError->text() : QString()));
    if (auto cancel = shell.findChild<QPushButton *>("designSeedVariantCancel"))
        cancel->click();
    auto table = shell.findChild<QTableWidget *>("designSeedVariants");
    check(table && table->rowCount() == 4 && table->horizontalHeader()->sectionSize(0) == 40 && table->verticalHeader()->defaultSectionSize() == 26,
          "variant table lists the four presets");
    if (table && table->item(3, 0)) {
        table->item(3, 0)->setCheckState(Qt::Unchecked);
        QTest::qWait(200);
    }
    check(shell.designUndo.index() == undo + 1 && shell.design.feature(gas)->dims.value("seed_variants").contains("W1|keep=1100;open=0100|0"),
          "Use clears W1 from the sweep with one Undo");
    shell.designUndo.undo();
    QTest::qWait(150);
    check(shell.design.serialize() == savedBytes, "Undo restores the variant list bytes");
    // Focus ring on the map by keyboard (needs an active window; recorded either way).
    map = static_cast<SeedMap *>(shell.findChild<QWidget *>("designSeedMap"));
    if (map) {
        shell.activateWindow();
        shell.windowHandle()->requestActivate();
        wait([&] { return shell.isActiveWindow(); }, 3000);
        map->setFocus();
        QTest::qWait(100);
        for (int i = 0; i < 6; ++i)
            QTest::keyClick(map, Qt::Key_Right);   // sectors 0..3, then window 0, then window 1
        QTest::qWait(100);
        const auto image = crop(map, "focus-map");
        const auto l = seedMapLayout(map->size(), 4);
        const QPointF ring = seedMapToggle(l, 1) + QPointF(9, 0);
        QColor best;
        int bestDistance = 1 << 30;
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy) {
                const auto c = imagePixel(image, ring + QPointF(dx, dy) / image.devicePixelRatio());
                const int d = std::abs(c.red() - tokens.accent.red()) + std::abs(c.green() - tokens.accent.green()) + std::abs(c.blue() - tokens.accent.blue());
                if (d < bestDistance) { bestDistance = d; best = c; }
            }
        log << "focus active " << shell.isActiveWindow() << " hasFocus " << map->hasFocus() << '\n';
        probe("accent focus ring (best of 3x3 physical)", ring, best, tokens.accent);
    }

    // 3D probes, Legacy, in the standard view where copy 0 (the XZ half-plane)
    // faces the camera, so |n.z| = 1 and the shaded colour is the colour itself.
    visible(tank, false);
    visible(gas, false);
    visible(vaneSketch, false);   // the retained outline coincides with the window's top edge
    visible(gasSketch, false);
    browserClick(tank);   // selection away from the vanes
    v.fit();
    wait([&] { return !v.navigation.animating(); });
    QString facing;
    for (const QString &name : {QString("front"), QString("right"), QString("back"), QString("left")}) {
        view(name);
        const double o[3] = {0, 0, 0}, x[3] = {1, 0, 0}, y[3] = {0, 1, 0};
        QPointF po, px, py;
        v.projectPoint(o, &po);
        v.projectPoint(x, &px);
        v.projectPoint(y, &py);
        if (QLineF(po, px).length() > 50 && QLineF(po, py).length() < 1) {
            facing = name;
            break;
        }
    }
    log << "standard view facing copy 0: " << facing << '\n';
    check(!facing.isEmpty(), "a standard view looks along y");
    QTest::qWait(200);
    const double unit = 1;   // dimensionless, length scale 1
    auto pixelAt = [&](Vec3 p) {
        const double point[3] = {p.x * unit, p.y * unit, p.z * unit};
        QPointF at;
        check(v.projectPoint(point, &at) && v.rect().contains(at.toPoint()), "probe point projects into the viewport");
        return at;
    };
    const QPointF vaneAt = pixelAt({0.3, 0, -0.85});
    const QPointF windowAt = pixelAt({0.43, 0, 0.95});
    const QImage withVanes = v.grabFramebuffer();
    visible(vanes, false);
    QTest::qWait(150);
    const QImage withoutVanes = v.grabFramebuffer();
    visible(vanes, true);
    browserClick(vanes);
    QTest::qWait(150);
    const QImage selected = v.grabFramebuffer();
    const QColor background = fbPixel(withoutVanes, vaneAt);
    probe("orange vane interior", vaneAt, fbPixel(withVanes, vaneAt), composite(QColor("#ffb454"), 0.40, background));
    probe("teal window line", windowAt, fbPixel(withVanes, windowAt), tokens.edgeConstraint);
    probe("yellow selected vane", vaneAt, fbPixel(selected, vaneAt), composite(tokens.selection, 0.40, background));
    capture("front-probes");
    visible(tank, true);
    visible(gas, true);
    visible(vaneSketch, true);
    visible(gasSketch, true);

    check(engine.stateRevision == revisionBefore && engine.stateGeneration == generationBefore
          && engine.stateValues.value("total_energy").toVariant().toString() == energyBefore,
          "command previews and map edits leave the applied engine generation, revision and energy unchanged");
    check(shell.historyRecords.size() == engineHistory, "no engine command before Apply");

    if (!child) {
        // Apply through the production Study controls, then one identical schedule in three processes.
        shell.showDesignPanel("Study");
        QTest::qWait(150);
        auto click = [&](const QString &name) {
            auto b = shell.findChild<QPushButton *>(name);
            check(b && b->isEnabled(), name + " enabled");
            if (b && b->isEnabled())
                b->click();
        };
        click("designStudy_generate");
        check(shell.generatedStudy && shell.generatedStudy->errors.isEmpty(), "zero-vane design generates");
        QString why;
        check(shell.saveDesign(out.filePath("vanes.evfd"), &why), "save design: " + why);
        const auto source = shell.designFileBytes(nullptr);
        QFile fe(out.filePath("vanes.fe"));
        check(fe.open(QIODevice::WriteOnly) && fe.write(source) == source.size(), "save generated datafile");
        fe.close();
        click("designStudy_apply");
        check(wait([&] { return !shell.studyValidation; }, 120000) && settle(), "Apply finishes");
        check(shell.loadedDesignHash == shell.design.sha256Hex(), "applied provenance matches the design");
        const QString schedule = "g 2";
        check(shell.dispatch(schedule, "Fluid vanes verifier") && settle() && verifyOutputBarrier(engine), "applied engine runs " + schedule);
        const QString applied = engine.stateValues.value("total_energy").toVariant().toString();
        Engine independent(nullptr);
        independent.options = engine.options;
        independent.launch(engine.executablePath(), out.filePath("vanes.fe"), engine.workingDirectory());
        check(wait([&] { return independent.failed || independent.ready; }, 60000) && !independent.failed, "independent typed engine loads");
        check(independent.submit(schedule) && wait([&] { return independent.ready && !independent.busy(); }, 120000) && verifyOutputBarrier(independent),
              "independent typed engine runs " + schedule);
        const QString typed = independent.stateValues.value("total_energy").toVariant().toString();
        independent.stop();
        wait([&] { return independent.finished; });
        QProcess cli;
        cli.setWorkingDirectory(engine.workingDirectory());
        auto arguments = engine.options;
        arguments.append(out.filePath("vanes.fe"));
        cli.start(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"), arguments);
        check(cli.waitForStarted(), "fresh CLI starts");
        cli.write((schedule + "\nprintf \"VANES_ENERGY %.17g\\n\",total_energy\nq\nq\n").toUtf8());
        cli.closeWriteChannel();
        check(wait([&] { return cli.state() == QProcess::NotRunning; }, 120000) && cli.exitCode() == 0, "fresh CLI completes");
        const auto cliBytes = cli.readAllStandardOutput();
        QFile cliLog(out.filePath("cli-stdout.txt"));
        if (cliLog.open(QIODevice::WriteOnly))
            cliLog.write(cliBytes);
        const auto match = QRegularExpression("VANES_ENERGY ([-+0-9.eE]+)").match(QString::fromUtf8(cliBytes));
        const double e = applied.toDouble(), t = typed.toDouble(), c = match.captured(1).toDouble();
        log << "energy after " << schedule << " applied " << applied << " typed " << typed << " CLI " << match.captured(1) << '\n';
        check(!applied.isEmpty() && std::isfinite(e) && std::fabs(t - e) <= 1e-12 * std::fabs(e), "independent typed engine agrees at 1e-12 relative");
        check(match.hasMatch() && std::fabs(c - e) <= 1e-12 * std::fabs(e), "fresh CLI agrees at 1e-12 relative");
        for (const QString &factor : {QString("1.5"), QString("2")}) {
            QProcess run;
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert("QT_SCALE_FACTOR", factor);
            environment.insert(childVariable, "1");
            run.setProcessEnvironment(environment);
            run.setWorkingDirectory(QDir::currentPath());
            run.setStandardOutputFile(out.filePath("scale-" + factor + "-stdout.txt"));
            run.setStandardErrorFile(out.filePath("scale-" + factor + "-stderr.txt"));
            run.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".",
                                                                "--verify-fluid-vanes", out.filePath("scale-" + factor), "-qwindowgeometry", "1600x960+-4000+-4000"});
            const bool done = run.waitForStarted(10000) && run.waitForFinished(300000);
            if (!done) {
                run.kill();
                run.waitForFinished(5000);
            }
            check(done && run.exitStatus() == QProcess::NormalExit && run.exitCode() == 0, "fluid vanes at QT_SCALE_FACTOR " + factor);
        }
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
