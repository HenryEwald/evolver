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
#include "verify_workspacecommon.h"
#include "commandhistory.h"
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
#include "fluid/seedsweeprunner.h"
#include "fluid/seedvariants.h"
#include "fluid/sweepplot.h"
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QJsonDocument>
#include <QJsonArray>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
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
#include <QThread>
#include <QToolButton>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>
#include <cstring>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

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
struct EventLoopProbe {
    QElapsedTimer clock;
    QTimer timer;
    qint64 last=0, gap=0;
    QString stage="run",worstStage;
    explicit EventLoopProbe(QObject *context) {
        clock.start();
        QObject::connect(&timer,&QTimer::timeout,context,[this]{sample();});
        timer.start(5);
    }
    void sample() { const auto now=clock.elapsed();if(now-last>gap){gap=now-last;worstStage=stage;}last=now; }
    void pause() { sample();timer.stop(); }
    void resume() { last=clock.elapsed();timer.start(5); }
    qint64 finish() { sample();timer.stop();return gap; }
};
struct StatusStyleProbe : QObject {
    int changes=0;
    bool eventFilter(QObject *,QEvent *event) override {
        if(event->type()==QEvent::StyleChange)++changes;
        return false;
    }
};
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
    // EVOLVER_VERIFY_NO_FOCUS: Qt's own active window, without asking Windows for
    // the foreground, so that a run does not take the keyboard from the user.
    auto activate = [&] {
        if (qEnvironmentVariableIsSet("EVOLVER_VERIFY_NO_FOCUS"))
            QApplication::setActiveWindow(&shell);
        else {
            shell.activateWindow();
            shell.windowHandle()->requestActivate();
        }
        wait([&] { return shell.isActiveWindow(); }, 3000);
    };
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
    // Match the product's opaque window for responsiveness measurements. The
    // launcher has already established off-desktop exposure; prove that real
    // hardware frames continue after removing its layered-window opacity.
    shell.setWindowOpacity(1);
    const auto opaqueFrames=shell.viewport->frames;
    shell.viewport->update();QTest::qWait(100);
    check(shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0&&shell.frameGeometry().bottom()<0
          &&shell.viewport->frames>opaqueFrames,"opaque product window remains exposed off desktop and renders a new hardware frame");
    log<<"window opacity "<<shell.windowOpacity()<<'\n';
    const auto &tokens = Theme::tokens(Theme::Scheme::Dark);
    const int engineHistory = shell.historyRecords.size();
    const auto revisionBefore = engine.stateRevision;
    const auto generationBefore = engine.stateGeneration;
    const auto energyBefore = engine.stateValues.value("total_energy").toVariant().toString();
    auto mode = WorkspaceEvidence::selector(shell);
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
    std::function<void()> beforeCapture,afterCapture;
    auto capture = [&](const QString &name) {
        QTest::qWait(150);
        if(beforeCapture)beforeCapture();
        QElapsedTimer captureClock;captureClock.start();
        const auto window = shell.grab().toImage();
        const auto windowMs=captureClock.elapsed();
        auto picture = shell.grab();
        QPainter painter(&picture);
        painter.drawImage(QRect(v.mapTo(&shell, QPoint()), v.size()), v.grabFramebuffer());
        painter.end();
        const auto composited=picture.toImage();
        const auto grabMs=captureClock.elapsed();
        if(afterCapture)afterCapture();
        // PNG encoding is verifier I/O, not GUI work. A synchronous encode can
        // starve a live child's bounded control queue for hundreds of ms.
        // Resume the responsiveness probe before pumping product events while
        // immutable QImages are saved; only GUI snapshot work is excluded.
        bool windowSaved=false,compositedSaved=false;
        const auto windowPath=out.filePath(name+".png"),compositedPath=out.filePath(name+"-composited.png");
        auto writer=QThread::create([window,composited,windowPath,compositedPath,&windowSaved,&compositedSaved] {
            windowSaved=window.save(windowPath);compositedSaved=composited.save(compositedPath);
        });
        writer->start();while(!writer->wait(0))QTest::qWait(5);delete writer;
        log << "capture work " << name << " window grab " << windowMs << " ms snapshots " << grabMs
            << " ms total " << captureClock.elapsed() << " ms (PNG worker; product events remain measured)\n";
        log << "capture " << name << " logical " << shell.width() << 'x' << shell.height() << " physical " << picture.width() << 'x' << picture.height()
            << " DPR " << picture.devicePixelRatio() << '\n';
        check(windowSaved && compositedSaved, "whole-window capture " + name + " at scale " + scale);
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
    auto constraints = shell.findChild<QWidget *>("designVaneConstraintList");
    check(window && window->text() == "Radius r: 0.15 .. 1\nHeight z: -0.6 .. 0.95 (model units)" && sectors && sectors->text() == "4",
          "derived window and four sectors: " + (window ? window->text() : QString()));
    QStringList groups;
    bool readOnly = constraints && constraints->property("rowCount").toInt() == 20;
    if (constraints)
        for (auto label : constraints->findChildren<QLabel *>()) {
            if (label->text().startsWith("Seam plane "))groups << label->text();
            if (label->objectName().startsWith("designVaneExpression_"))
                readOnly &= label->wordWrap() && label->textInteractionFlags().testFlag(Qt::TextSelectableByMouse);
        }
    check(groups.join(",") == "Seam plane +x,Seam plane +y,Seam plane -x,Seam plane -y" && readOnly,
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
        activate();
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

    // ZV3: real production sweeps and lifecycle evidence, followed by explicitly
    // labelled parser fixtures for UI states the accepted physics does not supply.
    auto verifySweeps = [&](bool full) {
        auto save = [&](const QString &name, const QByteArray &bytes) {
            QFile f(out.filePath(name));
            return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
        };
        auto hash = [](const QByteArray &bytes) { return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()); };
        auto click = [&](const QString &name) {
            auto b = shell.findChild<QPushButton *>(name);
            check(b && b->isEnabled(), "ZV3 enabled " + name);
            if (b && b->isEnabled()) b->click();
        };
        auto fixture = shell.design;
        fixture.gravity.bond = "0.3";
        if (!full) fixture.study.refinements = 0; // lifecycle only; validity floor is still >=3000
        shell.applyDesignEdit(fixture, "ZV3 gravity/lifecycle fixture");
        shell.showSweepDialog();
        auto dialog = shell.findChild<QDialog *>("designSweepDialog");
        check(dialog != nullptr, "ZV3 production Configure Sweep dialog");
        if (!dialog) return;
        auto shapes = dialog->findChild<QListWidget *>("designSweepStartingShapes");
        check(shapes && shapes->count() == 4, "ZV3 Starting shapes offers W1-W4");
        if (!shapes) return;
        for (int i=0; i<shapes->count(); ++i)
            shapes->item(i)->setCheckState(shapes->item(i)->text().startsWith("W2") || shapes->item(i)->text().startsWith("W4") ? Qt::Checked : Qt::Unchecked);
        for (const auto &p : QVector<QPair<QString,QString>>{{"designSweepFrom","0.8"},{"designSweepTo","0.8"},{"designSweepStep","0.05"},{"designSweepPushBond","0.1"}})
            dialog->findChild<QLineEdit *>(p.first)->setText(p.second);
        dialog->findChild<QSpinBox *>("designSweepIterations")->setValue(full ? 2000 : 1);
        dialog->findChild<QSpinBox *>("designSweepPushSteps")->setValue(30);
        auto pushes = dialog->findChild<QListWidget *>("designSweepPushes");
        for (int i=1; i<pushes->count(); ++i)
            pushes->item(i)->setCheckState(pushes->item(i)->text()=="+x" ? Qt::Checked : Qt::Unchecked);
        const auto before = shell.design;
        const int edit = shell.designUndo.index();
        crop(dialog, "zv3-configure");
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QTest::qWait(50);
        const auto configured = shell.design;
        const auto selected = savedVariants(*configured.feature(gas), 4);
        int selectedCount=0;
        for (const auto &s : selected.variants) selectedCount += s.sweep;
        check(selected.error.isEmpty() && selectedCount==2 && configured.sweep.pushSteps==30 && shell.designUndo.index()==edit+1,
              "ZV3 W2/W4 and pushSteps30 committed with one Undo");
        shell.designUndo.undo(); check(shell.design.sameDocument(before), "ZV3 Configure Undo restores exact document");
        shell.designUndo.redo(); check(shell.design.sameDocument(configured), "ZV3 Configure Redo restores exact document");
        shell.showDesignPanel("Study");
        QString why;
        check(shell.saveDesign(out.filePath("zv3.evfd"), &why), "ZV3 save configured design: " + why);
        click("designStudy_generate");
        check(shell.generatedStudy && shell.generatedStudy->errors.isEmpty(), "ZV3 typed zero-vane study generates");
        if (!shell.generatedStudy || !shell.generatedStudy->errors.isEmpty()) return;
        click("designStudy_apply");
        check(wait([&]{return !shell.studyValidation;},120000) && settle() && shell.canRunSweep(), "ZV3 production Apply enables seed Sweep");
        // FIX-174: a desktop element read answered at this revision replaces the
        // snapshot with one that carries its page and a shorter symbol listing.
        // Capture after reads drain and compare the snapshot without read fields.
        wait([&]{return !shell.elementQueryInFlight && shell.elementQueue.isEmpty() && !engine.bindingPagePending();},10000);
        auto boundary=[](QJsonObject values) {
            for (const auto &key : {"element_page","symbols","symbols_listed","extra_symbol_names","detail_truncated"}) values.remove(key);
            return values;
        };
        const auto appliedPid=engine.childProcessId(); const auto session=engine.session;
        const auto generation=engine.stateGeneration, revision=engine.stateRevision;
        const auto state=engine.stateValues; const auto model=shell.modelLoadBytes;
        const auto snapshotHash=shell.design.sha256Hex();
        save("zv3-applied-state.json",QJsonDocument(state).toJson());save("zv3-applied-model.fe",model);
        auto isolated = [&](const QString &where) {
            check(engine.childProcessId()==appliedPid && engine.session==session && engine.stateGeneration==generation && engine.stateRevision==revision
                  && boundary(engine.stateValues)==boundary(state) && shell.modelLoadBytes==model, "ZV3 applied PID/session/generation/revision/energy/volume/model unchanged " + where);
            log << "isolation " << where << " PID " << appliedPid << " session " << session << " generation " << generation << " revision " << revision
                << " E " << state.value("total_energy").toVariant().toString() << " model SHA256 " << hash(model) << '\n';
            log << "bodies " << QJsonDocument(engine.stateValues.value("bodies").toArray()).toJson(QJsonDocument::Compact) << '\n';
            log.flush();
        };
#ifdef Q_OS_WIN
        QMap<qint64,HANDLE> handles;
#else
        QMap<qint64,quintptr> handles;
#endif
        auto observe = [&](const QVector<SeedSweepRecord> &records) {
#ifdef Q_OS_WIN
            for (const auto &r:records) if (r.pid && !handles.contains(r.pid)) {
                HANDLE h=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(r.pid));
                check(r.pid!=appliedPid, "ZV3 distinct private process receipt PID " + QString::number(r.pid));
                if(h) handles.insert(r.pid,h);
            }
#endif
        };
        auto retired = [&](const QVector<SeedSweepRecord> &records, bool normal, const QString &label) {
            for (const auto &r:records) {
                const auto stem="zv3-"+QString(label+"-"+r.seed).replace(QRegularExpression("[^A-Za-z0-9_-]"),"_");
                save(stem+".fe",r.source);save(stem+"-stdout.txt",r.stdoutBytes);save(stem+"-stderr.txt",r.stderrBytes);
                save(stem+"-diagnostics.txt",r.diagnostics.join('\n').toUtf8());
                bool dead=r.pid==0; unsigned long code=259; // Windows STILL_ACTIVE
#ifdef Q_OS_WIN
                HANDLE h=handles.value(r.pid,nullptr);
                if(h) { dead=WaitForSingleObject(h,0)==WAIT_OBJECT_0; GetExitCodeProcess(h,&code); }
                else if(r.pid) { h=OpenProcess(SYNCHRONIZE,FALSE,DWORD(r.pid)); dead=!h||WaitForSingleObject(h,0)==WAIT_OBJECT_0; if(h)CloseHandle(h); }
#endif
                log << "child " << label << ' ' << r.seed << " PID " << r.pid << " exit " << code << " outcome " << r.outcome
                    << " snapshot " << r.designHash << " generated " << r.generatedHash << " temp " << r.candidatePath << '\n';
                const bool directoryGone=r.candidatePath.isEmpty()||!QFileInfo::exists(QFileInfo(r.candidatePath).absolutePath());
                check(dead && directoryGone && !QFileInfo::exists(r.candidatePath), "ZV3 no live child/temp directory after " + label + " / " + r.seed);
                if(normal) check(r.pid && code==0 && r.outcome=="ok", "ZV3 normal private exit0 " + r.seed);
            }
            isolated(label);
        };
        if(full) {
            StatusStyleProbe styles;
            shell.appliedModelLabel->installEventFilter(&styles);
            shell.designLifecycleChip->installEventFilter(&styles);
            for(int i=0;i<10;++i)shell.updateWorkflow();
            shell.appliedModelLabel->removeEventFilter(&styles);
            shell.designLifecycleChip->removeEventFilter(&styles);
            log<<"ZV3 unchanged workflow status StyleChange events "<<styles.changes<<'\n';
            check(styles.changes==0,"ZV3 unchanged workflow status does not repolish labels");
            shell.showDesignPanel("Study"); click("designStudyRunSweep");
            auto runner=shell.seedSweepRunner;
            check(runner && shell.seedSweepRunning(), "ZV3 production Run starts disposable engines");
            if(!runner) return;
            const auto history=runner->historyCommand;
            runner->historyCommand=[&,history](const QString &command,const QString &origin){observe(runner->records());if(history)history(command,origin);};
            QElapsedTimer clock; clock.start(); qint64 last=0,gap=0; QSet<QString> completed;
            QPointer<QTableWidget> sweepTable;int displayedRows=-1,tableSamples=0;bool retainedSweep=true;
            QTimer monitor;
            QObject::connect(&monitor,&QTimer::timeout,&shell,[&]{
                const auto now=clock.elapsed();const auto delta=now-last;gap=qMax(gap,delta);last=now;
                if(delta>100)log<<"UI gap outside capture "<<delta<<" ms at "<<now<<" ms phase "<<runner->phase()<<" rows "<<shell.fluidSweepRows.size()<<'\n';
                if(auto table=shell.findChild<QTableWidget *>("fluidSweepTable")) {
                    if(displayedRows==table->rowCount()&&sweepTable!=table)retainedSweep=false;
                    sweepTable=table;displayedRows=table->rowCount();++tableSamples;
                }
                observe(runner->records());
                for(const auto &r:runner->records()) if(!r.outcome.isEmpty()&&!completed.contains(r.runId)) {
                    completed.insert(r.runId); isolated("after child " + r.seed);
                }
            }); monitor.start(5);
            shell.showDesignPanel("Results"); shell.viewport->zoomBy(1.01);
            check(shell.designResultsDock && shell.designResultsDock->isVisible(), "ZV3 navigation/Results remain available during private run");
            beforeCapture=[&]{const auto now=clock.elapsed();gap=qMax(gap,now-last);monitor.stop();};
            afterCapture=[&]{last=clock.elapsed();monitor.start(5);};
            capture("zv3-progress");
            beforeCapture=nullptr;afterCapture=nullptr;
            check(wait([&]{return !shell.seedSweepRunning();},5400000), "ZV3 full frozen endpoint sweep completes");
            monitor.stop();
            log << "ZV3 full max event-loop gap " << gap << " ms; elapsed " << clock.elapsed() << " ms\n";
            check(gap<=100, "ZV3 active-run event-loop maximum100ms");
            check(retainedSweep&&tableSamples>0,"ZV3 unchanged rows retain private Sweep widgets");
            auto status=shell.findChild<QLabel *>("fluidSweepStatus");
            check(status&&status->text().contains("finished")&&status->text().contains(shell.fluidSweepStatus),
                  "ZV3 retained Sweep widgets show final private status");
            auto table=shell.findChild<QTableWidget *>("fluidSweepTable");
            if(table&&table->rowCount()>1) {
                const int selected=table->currentRow();
                table->setCurrentCell(selected==0?table->rowCount()-1:0,0);
                check(status&&status->text().contains("finished")&&status->text().contains(shell.fluidSweepStatus),
                      "ZV3 selecting a retained row keeps final private status");
                table->setCurrentCell(selected,0);
            } else check(false,"ZV3 selecting a retained row keeps final private status");
            if(runner->active()) {runner->cancel();wait([&]{return !runner->active();},10000);}
            runner->historyCommand=history;
            const auto records=runner->records(); const auto actual=shell.fluidSweepRows;
            retired(records,true,"normal completion");
            check(records.size()==2 && actual.size()==4, "ZV3 W2/W4 each emits baseline and post-push row once");
            if(records.size()==2) check(records[0].pid!=records[1].pid && records[0].runId!=records[1].runId && records[0].generatedHash!=records[1].generatedHash
                && records[0].designHash==snapshotHash && records[1].designHash==snapshotHash, "ZV3 distinct seed hashes/identities, stable source snapshot");
            check(shell.exportFluidSweep(out.filePath("zv3-physical.csv")), "ZV3 production CSV exports all physical rows");
            int references=0;
            for(const auto &r:actual) {
                log << "physical " << r.seed << ' ' << r.start << " state " << r.state << " f " << r.value << " Bo " << r.bond << " E " << r.energy
                    << " gasV " << r.vGas << " target " << shell.generatedStudy->seam.tankVolume*(1-r.value)
                    << " residual " << r.vGas-shell.generatedStudy->seam.tankVolume*(1-r.value)
                    << " liquid z " << r.liquidCentroid.z << " meshTarget " << r.meshTarget;
                if(r.audit) log << " chi " << r.audit->euler << " facets " << r.audit->facets << " residual " << r.audit->volumeError << " bad " << r.audit->bad
                    << " missing " << r.audit->missing << " edge " << r.audit->edgeRatio << " area " << r.audit->areaRatio << " converged " << r.audit->converged
                    << " iterations " << r.audit->iterations << " wall " << r.audit->wall << " collapsed " << r.audit->collapsed;
                log << '\n'; log.flush();
                if(r.seed.startsWith("W2") && r.postPush) {++references;check(r.state=="valid" && r.audit && r.audit->facets>=3000 && r.audit->facets>=.75*r.meshTarget
                    && std::fabs(r.energy-5.42001)/5.42001<=.005 && std::fabs(r.liquidCentroid.z-(-.0289))<=.01,
                    "ZV3 W2 full frozen physical acceptance (.5% E/.01RD z plus frozen audit thresholds)");}
            }
            check(references==1,"ZV3 required W2 post-push reference row present exactly once");
            for(int i=0;i<records.size();++i) {
                const auto &r=records[i]; QVector<SweepRow> expected;
                for(const auto &row:actual) if(row.runId==r.runId)expected.append(row);
                check(!expected.isEmpty() && r.source.contains(r.provenance.toUtf8()), "ZV3 source/row provenance retained " + r.seed);
                if(expected.isEmpty())continue;
                const QString prefix="zv3-replay-"+QString::number(i);
                save(prefix+".fe",r.source); save(prefix+"-owned.out",r.stdoutBytes); save(prefix+"-owned.err",r.stderrBytes);
                save(prefix+"-owned-diagnostics.txt",r.diagnostics.join('\n').toUtf8());
                SeamRowContext context; context.runId=r.runId; context.seed=expected[0].audit?expected[0].audit->seed:r.seed;
                context.expectedEuler=expected[0].expectedEuler; context.meshTarget=expected[0].meshTarget;
                context.tankVolume=shell.generatedStudy->seam.tankVolume; context.tankMoment=shell.generatedStudy->seam.tankMoment;
                context.bond=.3; context.acceleration={0,1,0}; context.postPushStarts.insert(context.seed+" +x");
                auto collect=[&](const QByteArray &bytes){SeamRowCollector c(context);c.append(QString::fromUtf8(bytes));c.finish();auto rows=c.rows();for(auto &row:rows)row.seed=r.seed;return rows;};
                SeamRowCollector typedCollector(context);
                QFile typedTrace(out.filePath(prefix+"-typed.out"));
                check(typedTrace.open(QIODevice::WriteOnly),"ZV3 typed streaming trace opens "+r.seed);
                Engine typed(nullptr); typed.options={"-p1","-x"};
                typed.printed=[&](const QString &text){typedCollector.append(text);typedTrace.write(text.toUtf8());};
                typed.launch(engine.executablePath(),out.filePath(prefix+".fe"),engine.workingDirectory());
                QProcess cli; cli.setWorkingDirectory(engine.workingDirectory());
                cli.start(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"),{"-p1","-x",out.filePath(prefix+".fe")});
                check(cli.waitForStarted(10000), "ZV3 fresh CLI starts " + r.seed);
                cli.write((r.command+"\nprintf \"ZV3_FINAL %.17g\\n\",total_energy\nq\nq\n").toUtf8()); cli.closeWriteChannel();
                check(wait([&]{return typed.failed||typed.ready;},60000)&&!typed.failed && typed.submit(r.command), "ZV3 independent typed engine submits identical command " + r.seed);
                check(wait([&]{return typed.failed||(typed.ready&&!typed.busy());},5400000)&&!typed.failed && verifyOutputBarrier(typed), "ZV3 independent typed sweep drains " + r.seed);
                check(wait([&]{return cli.state()==QProcess::NotRunning;},5400000)&&cli.exitCode()==0, "ZV3 fresh CLI exit0 " + r.seed);
                if(cli.state()!=QProcess::NotRunning){cli.kill();cli.waitForFinished(5000);}
                const auto cliRaw=cli.readAllStandardOutput(); save(prefix+"-cli.out",cliRaw); save(prefix+"-cli.err",cli.readAllStandardError());
                // Piped CLI stdout shares a line between the "Enter command: " prompt and the
                // first printf of each command, so the begin marker is not at a line start.
                // Strip only that prompt prefix; the collector's marker rule stays exact.
                const auto cliBytes=QString::fromUtf8(cliRaw).replace(QRegularExpression("(?m)^(?:Enter command: )+"),QString()).toUtf8();
                typedCollector.finish();auto typedRows=typedCollector.rows();for(auto &row:typedRows)row.seed=r.seed;
                check(sweepCsv(typedRows)==sweepCsv(expected), "ZV3 every row/audit/CSV field exactly matches independent typed engine " + r.seed);
                check(sweepCsv(collect(cliBytes))==sweepCsv(expected), "ZV3 every row/audit/CSV field exactly matches fresh CLI " + r.seed);
                auto audits=[](const QVector<SweepRow> &rows){QJsonArray all;for(const auto &row:rows) {
                    if(!row.audit){all.append(QJsonValue());continue;}const auto &a=*row.audit;
                    all.append(QJsonArray{"FLUID_SEAM_AUDIT",a.seed,a.bad,a.missing,a.degenerate,a.edgeRatio,a.areaRatio,a.volumeError,a.iterations,
                        a.converged,a.change,a.euler,a.topologyFailed,a.wall,a.windows,a.width,a.collapsed,a.facets,a.area});
                }return QJsonDocument(all).toJson(QJsonDocument::Compact);};
                const auto originalAudits=audits(expected);
                check(expected.size()==2&&audits(typedRows)==originalAudits&&audits(collect(cliBytes))==originalAudits,
                      "ZV3 all nineteen audit fields exactly match both independent replays " + r.seed);
                const auto energy=QRegularExpression("ZV3_FINAL ([-+0-9.eE]+)").match(QString::fromUtf8(cliBytes));
                const double e=typed.stateValues.value("total_energy").toVariant().toDouble(), c=energy.captured(1).toDouble();
                check(energy.hasMatch()&&std::isfinite(e)&&std::fabs(e-c)<=1e-12*std::fabs(e), "ZV3 fresh CLI/typed final energy1e-12 " + r.seed);
                typed.stop(); check(wait([&]{return typed.finished;})&&typed.exitCode()==0, "ZV3 independent typed child exit0 " + r.seed);
                isolated("after replays " + r.seed);
            }
        }
        // Production Stop from inside the pipe-drain row callback retains its
        // finalized row and cannot start the next seed. All scales capture it.
        if(!full) {
        shell.showDesignPanel("Study"); click("designStudyRunSweep");
        auto partial=shell.seedSweepRunner;
        check(partial && partial->active(), "ZV3 partial Stop starts production runner");
        if(!partial)return;
        EventLoopProbe partialLoop(&shell);
        QElapsedTimer resizeClock,composeClock;qint64 resizeMax=0,composeMax=0,composeCpu=0,composeCount=0;
        auto cpuTime=[]()->quint64 {
#ifdef Q_OS_WIN
            FILETIME created,ended,kernel,user;
            if(GetThreadTimes(GetCurrentThread(),&created,&ended,&kernel,&user))return
                (quint64(kernel.dwHighDateTime)<<32)+kernel.dwLowDateTime+(quint64(user.dwHighDateTime)<<32)+user.dwLowDateTime;
#endif
            return 0;
        };quint64 composeCpuStart=0;
        const auto resizeBegin=QObject::connect(&v,&QOpenGLWidget::aboutToResize,&shell,[&]{resizeClock.start();});
        const auto resizeEnd=QObject::connect(&v,&QOpenGLWidget::resized,&shell,[&]{if(resizeClock.isValid())resizeMax=qMax(resizeMax,resizeClock.elapsed());});
        const auto composeBegin=QObject::connect(&v,&QOpenGLWidget::aboutToCompose,&shell,[&]{composeClock.start();composeCpuStart=cpuTime();});
        const auto composeEnd=QObject::connect(&v,&QOpenGLWidget::frameSwapped,&shell,[&]{++composeCount;if(composeClock.isValid()&&composeClock.elapsed()>composeMax){composeMax=composeClock.elapsed();composeCpu=qint64((cpuTime()-composeCpuStart)/10000);}composeClock.invalidate();});
        auto renderTimings=[&](const QString &at){log<<"render timing "<<at<<" resize "<<resizeMax<<" compose "<<composeMax<<" ms\n";
            log<<"compose frames "<<composeCount<<" max wall "<<composeMax<<" ms CPU "<<composeCpu<<" ms\n";
#ifdef Q_OS_WIN
            log<<"native extended style "<<QString::number(qulonglong(GetWindowLongPtrW(HWND(shell.winId()),GWL_EXSTYLE)),16)<<'\n';
#endif
        };
        partialLoop.stage="Apply guards";
        auto apply=shell.findChild<QPushButton *>("designStudy_apply");
        check(apply&&!apply->isEnabled(),"ZV3 Apply control disabled during private run");
        check(!shell.applyValidatedSource(out.filePath("zv3.generated.fe"),model),"ZV3 central Apply refuses a live private sweep");
        check(!shell.runFluidSweep(),"ZV3 second Sweep refused while private runner active");
        partialLoop.sample();
        const auto history=partial->historyCommand;
        const auto onRow=partial->rowAdded;
        partial->historyCommand=[&,history](const QString &cmd,const QString &origin){observe(partial->records());if(history)history(cmd,origin);};
        partial->rowAdded=[&,onRow](const SweepRow &row){partialLoop.stage="row/Stop callback";if(onRow)onRow(row);shell.requestStop();partialLoop.sample();partialLoop.stage="stream/stop completion";};
        const auto onFinished=partial->finished;
        partial->finished=[&,onFinished](const QString &text){partialLoop.stage="finished callback";if(onFinished)onFinished(text);partialLoop.sample();partialLoop.stage="completion delivery";};
        partialLoop.stage="show Results";
        shell.showDesignPanel("Results");
        partialLoop.sample();partialLoop.stage="progress paint/wait";
        const QPointer<QTableWidget> retainedReport=shell.findChild<QTableWidget *>("fluidResultsTable");
        bool sameReport=bool(retainedReport);int reportSamples=0;
        auto resultsPages=[&] {   // FIX-195: every tab beside Sweep
            QStringList names;QVector<QWidget *> pages;
            if(auto tabs=shell.findChild<QTabWidget *>("fluidResultsTabs"))for(int i=0;i<tabs->count();++i) {
                names<<tabs->tabText(i);if(i!=1)pages<<tabs->widget(i);
            }
            return qMakePair(names,pages);
        };
        const auto pagesBefore=resultsPages();
        QTimer reportMonitor;
        QString liveTiming;   // SE-FIT B5: stage and times on the running sweep
        QString cutStatus;   // FIX-455
        QObject::connect(&reportMonitor,&QTimer::timeout,&shell,[&] {
            if(auto label=shell.findChild<QLabel *>("fluidSweepStatus");label&&liveTiming.isEmpty()&&label->text().contains("Last progress: "))liveTiming=label->text();
            if(auto label=shell.findChild<QLabel *>("fluidSweepStatus");label&&label->isVisible()&&label->height()<label->heightForWidth(label->width()))
                cutStatus=QString("%1 of %2 px").arg(label->height()).arg(label->heightForWidth(label->width()));
            ++reportSamples;sameReport&=retainedReport&&shell.findChild<QTableWidget *>("fluidResultsTable")==retainedReport.data();
        });reportMonitor.start(20);
        const auto observedFinished=partial->finished;
        partial->finished=[&,observedFinished](const QString &text) {
            reportMonitor.stop();if(observedFinished)observedFinished(text);
        };
        beforeCapture=[&]{partialLoop.pause();renderTimings("before capture");};afterCapture=[&]{resizeMax=composeMax=0;partialLoop.resume();};
        capture("zv3-live-progress");
        beforeCapture=nullptr;afterCapture=nullptr;
        check(liveTiming.contains("Stage: ")&&liveTiming.contains("Elapsed: ")&&!liveTiming.contains("Estimated")&&!liveTiming.contains('%'),
              "ZV3 running sweep shows stage, elapsed time and last progress, no estimate before the first shape ends: "+liveTiming);
        check(cutStatus.isEmpty(),"FIX-455 the running status shows its whole text "+cutStatus);
        const auto studyRenderRevision=shell.designStudyDock->property("designPanelRenderRevision").toULongLong();
        partialLoop.stage="stream/stop completion";
        check(wait([&]{return !partial->active();},180000), "ZV3 Stop during stdout drain settles");
        if(partial->active()){partial->cancel();wait([&]{return !partial->active();},10000);}
        const auto partialGap=partialLoop.finish();log<<"partial Stop max event-loop gap "<<partialGap<<" ms stage "<<partialLoop.worstStage<<"\n";
        log<<"partial Stop completion "<<shell.property("fluidSweepCompletionTimings").toString()<<'\n';
        log<<"partial Stop panels "<<shell.property("fluidPanelRenderTimings").toString()<<'\n';
        renderTimings("after Stop");
        QObject::disconnect(resizeBegin);QObject::disconnect(resizeEnd);QObject::disconnect(composeBegin);QObject::disconnect(composeEnd);
        check(partialGap<=100,"ZV3 partial Stop event-loop maximum100ms");
        check(sameReport&&reportSamples>0,"ZV3 private progress retains the applied Report controls until completion");
        check(retainedReport&&shell.findChild<QTableWidget *>("fluidResultsTable")==retainedReport.data(),
              "ZV3 private completion retains the applied Report controls");
        check(pagesBefore.first==QStringList({"Report","Sweep","Export STL","Sequence"})&&resultsPages()==pagesBefore,
              "ZV3 private run keeps the order of the Results tabs and the pages beside Sweep");
        check(shell.designStudyDock->property("designPanelRenderRevision").toULongLong()==studyRenderRevision,
              "ZV3 inactive Study form retained during Stop completion");
        partial->rowAdded=onRow; partial->historyCommand=history;partial->finished=onFinished;
        check(partial->records().size()==1 && !shell.fluidSweepRows.isEmpty(), "ZV3 finalized partial rows retained; no next seed after Stop");
        retired(partial->records(),false,"partial Stop");
        auto reportTabs=shell.findChild<QTabWidget *>("fluidResultsTabs");
        if(reportTabs)reportTabs->setCurrentIndex(0);
        check(reportTabs&&shell.findChild<QPushButton *>("fluidResultsUpdate")&&
              shell.findChild<QTableWidget *>("fluidResultsTable")==retainedReport.data(),
              "ZV3 first Report selection builds controls and retains values");
        if(reportTabs)reportTabs->setCurrentIndex(1);
        shell.showDesignPanel("Study");
        auto runAgain=shell.findChild<QPushButton *>("designStudyRunSweep");
        auto stopAgain=shell.findChild<QPushButton *>("designStudy_stop");
        check(runAgain&&runAgain->isEnabled()==shell.canRunSweep()&&stopAgain&&!stopAgain->isEnabled()&&
              shell.designStudyDock->property("designPanelRenderRevision").toULongLong()>studyRenderRevision,
              "ZV3 returning to Study rebuilds finished sweep controls");
        shell.showDesignPanel("Results"); capture("zv3-partial-stop");
        check(shell.exportFluidSweep(out.filePath("zv3-partial.csv")), "ZV3 partial CSV retains finalized rows");
        }

        if(full) {
            auto request=SeedSweepRequest{}; request.design=configured; request.design.study.refinements=0;
            request.design.sweep.maxIterations=1; request.designHash=request.design.sha256Hex(); request.seeds=selected.variants;
            request.executable=engine.executablePath(); request.directory=engine.workingDirectory(); request.timeoutMs=60000;
            auto lifecycle=[&](const QString &name, auto setup) {
                SeedSweepRunner runner(&shell); auto req=request; QVector<SweepRow> rows;
                runner.historyCommand=[&](const QString &,const QString &){observe(runner.records());};
                runner.rowAdded=[&](const SweepRow &row){rows.append(row);};
                setup(runner,req,rows);
                EventLoopProbe loop(&shell);
                runner.start(req);
                check(wait([&]{return !runner.active();},120000), "ZV3 lifecycle " + name + " completes");
                if(runner.active()){runner.cancel();wait([&]{return !runner.active();},10000);}
                const auto gap=loop.finish();log<<"lifecycle "<<name<<" max event-loop gap "<<gap<<" ms\n";
                check(gap<=100,"ZV3 lifecycle event-loop maximum100ms "+name);
                const auto records=runner.records(); observe(records); retired(records,false,name);
                if(name!="timeout" && name!="error")check(records.size()==1, "ZV3 no next seed after " + name);
                if(name=="timeout")check(!records.isEmpty()&&records[0].outcome.contains("timeout"), "ZV3 bounded timeout diagnostic retained");
                if(name=="error")check(!records.isEmpty()&&records[0].outcome.contains("generation failed"), "ZV3 actual generation error retained");
                if(name=="between seeds")check(!rows.isEmpty()&&records[0].outcome=="ok", "ZV3 cancellation at completed-child boundary preserves finalized rows");
                if(name=="before load-ready"||name=="mid iterations")check(!records.isEmpty()&&records[0].outcome.startsWith("stopped"), "ZV3 requested cancellation observed " + name);
                if(name=="mid iterations")check(!records.isEmpty()&&QRegularExpression("\\n\\s*[0-9]+\\. area:").match(QString::fromUtf8(records[0].stdoutBytes)).hasMatch(), "ZV3 mid-iteration Stop has real iteration output");
#ifdef Q_OS_WIN
                if(name=="forced Stop") {
                    const auto elapsed=GetTickCount64()-runner.property("zv3StopTick").toULongLong();
                    log<<"forced Stop teardown "<<elapsed<<" ms\n";
                    check(!records.isEmpty()&&records[0].outcome.contains("force terminated after 5s")&&elapsed<=6000,
                          "ZV3 unresponsive real child forced at five-second deadline (<=6s including event delivery)");
                }
#endif
            };
            lifecycle("before load-ready",[&](SeedSweepRunner &r,SeedSweepRequest &q,QVector<SweepRow>&){q.testCheckpoint=[&r](SeedSweepState::Phase p){if(p==SeedSweepState::Loading)r.cancel();};});
            lifecycle("mid iterations",[&](SeedSweepRunner &r,SeedSweepRequest &q,QVector<SweepRow>&){q.testCheckpoint=[&r](SeedSweepState::Phase p){if(p==SeedSweepState::Running)QTimer::singleShot(50,&r,[&r]{r.cancel();});};});
            lifecycle("between seeds",[&](SeedSweepRunner &r,SeedSweepRequest &q,QVector<SweepRow>&){q.testCheckpoint=[&r](SeedSweepState::Phase p){if(p==SeedSweepState::Next)r.cancel();};});
            lifecycle("stdout drain",[&](SeedSweepRunner &r,SeedSweepRequest &,QVector<SweepRow> &rows){r.rowAdded=[&r,&rows](const SweepRow &row){rows.append(row);r.cancel();};});
            lifecycle("timeout",[&](SeedSweepRunner &,SeedSweepRequest &q,QVector<SweepRow>&){q.timeoutMs=100;});
            lifecycle("error",[&](SeedSweepRunner &,SeedSweepRequest &q,QVector<SweepRow>&){q.design.units.system="si";q.designHash=q.design.sha256Hex();});
#ifdef Q_OS_WIN
            lifecycle("forced Stop",[&](SeedSweepRunner &r,SeedSweepRequest &q,QVector<SweepRow>&){
                q.testCheckpoint=[&r,&log,&check](SeedSweepState::Phase p){if(p==SeedSweepState::Running)QTimer::singleShot(30,&r,[&r,&log,&check]{
                    const auto records=r.records();if(records.isEmpty())return;
                    HANDLE h=OpenProcess(PROCESS_SUSPEND_RESUME,FALSE,DWORD(records.last().pid));
                    using Suspend=LONG (WINAPI *)(HANDLE);Suspend suspend=nullptr;
                    const auto proc=GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtSuspendProcess");
                    static_assert(sizeof(proc)==sizeof(suspend),"Windows function pointer size");std::memcpy(&suspend,&proc,sizeof(suspend));
                    const bool suspended=h&&suspend&&suspend(h)>=0;if(h)CloseHandle(h);
                    check(suspended,"ZV3 verifier suspends only owned real child");
                    log<<"forced Stop real child suspended "<<suspended<<'\n';log.flush();r.setProperty("zv3StopTick",qulonglong(GetTickCount64()));r.cancel();
                });};
            });
#endif
            shell.showDesignPanel("Study"); click("designStudyRunSweep");
            check(shell.seedSweepRunning(), "ZV3 edit-cancel production run starts");
            auto editRunner=shell.seedSweepRunner;
            auto changed=shell.design;changed.name+=" historical edit";shell.applyDesignEdit(changed,"ZV3 edit while running");
            check(wait([&]{return !shell.seedSweepRunning();},15000)&&shell.property("fluidSeedSweepHistorical").toBool(), "ZV3 document edit cancels and marks historical");
            if(editRunner)retired(editRunner->records(),false,"document edit");
            shell.designUndo.undo(); check(shell.property("fluidSeedSweepHistorical").toBool(), "ZV3 Undo does not relabel old run current");
            auto owner=new Shell;owner->setAttribute(Qt::WA_DeleteOnClose);owner->setGeometry(-5000,-5000,1600,960);owner->show();
            QTest::qWait(100); // initialize this new window before measuring an active private run
            check(owner->frameGeometry().right()<0&&owner->frameGeometry().bottom()<0,"ZV3 auxiliary owner window stays off desktop");
            EventLoopProbe ownerLoop(&shell);
            auto owned=new SeedSweepRunner(owner);owner->seedSweepRunner=owned;owned->start(request);
            check(wait([&]{return owned->phase()==SeedSweepState::Running||!owned->active();},30000)&&owned->active(), "ZV3 owner-close case reaches real child");
            const auto ownedRecords=owned->records(); observe(ownedRecords);QPointer<SeedSweepRunner> weak=owned;
            owned->cancel();owner->requestExit();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            check(wait([&]{return weak.isNull();},10000),"ZV3 real owner File Exit closes after cancel");QTest::qWait(100);
            check(weak.isNull(), "ZV3 owner close destroys runner and disconnects late callbacks");retired(ownedRecords,false,"owner close");
            const auto ownerGap=ownerLoop.finish();log<<"owner close max event-loop gap "<<ownerGap<<" ms\n";
            check(ownerGap<=100,"ZV3 owner-close event-loop maximum100ms");
            owner=new Shell;owner->setAttribute(Qt::WA_DeleteOnClose);owner->setGeometry(-5000,-5000,1600,960);owner->show();
            owned=new SeedSweepRunner(owner);owner->seedSweepRunner=owned;owned->start(request);owned->cancel();
            check(wait([&]{return !owned->active();},15000), "ZV3 reopened owner can start and cancel again");owner->requestExit();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QTest::qWait(100);
        }
        isolated("after lifecycle cases");
        const auto meshBefore=shell.viewport->designScene().meshLines;
        const auto layoutBefore=zeroVaneLayout(shell.design);
        const auto alternate=layoutBefore.summary.euler==0?standardSeeds(4)[2].state:ringState(4);
        shell.applyDesignEdit(withSeedState(shell.design,layoutBefore.bodyFeature,alternate,4),"ZV3 pending mesh preview edit");
        check(!meshBefore.isEmpty()&&shell.viewport->designScene().meshLines!=meshBefore,
              "ZV3 pending starting-shape edit refreshes mesh preview before Generate");
        shell.designUndo.undo();
        check(shell.viewport->designScene().meshLines==meshBefore,"ZV3 mesh preview Undo restores generated geometry");
        isolated("after pending preview edit and Undo");

        // Labelled UI-only parser fixtures. They do not represent multiple
        // accepted physical minima. The collector still applies frozen audits.
        SeamRowContext context;context.runId="zv3_ui_fixture";context.seed="UI";context.expectedEuler=2;context.meshTarget=4096;
        context.tankVolume=6;context.postPushStarts={"UI +x","UI +y"};
        SeamRowCollector collector(context);collector.append("SWEEP_BEGIN_zv3_ui_fixture\n");
        auto uiRow=[&](double fill,double bond,const QString &start,double z,double e,bool valid=true){
            collector.append(QString("FLUID_SWEEP,%1,%2,%3,1,0,0,0,0,0,%4,%5,0,2\n").arg(fill).arg(bond).arg(start).arg(z).arg(e));
            collector.append(QString("FLUID_SEAM_AUDIT,UI,%1,0,0,4,12,1e-10,300,1,1e-9,2,0,0,2,0.8,0,4096,5\n").arg(valid?0:1));
        };
        uiRow(.8,0,"UI +x",1,9);uiRow(.8,0,"UI +y",3,7);uiRow(.8,0,"UI +x",9,1,false);uiRow(.8,0,"UI",-3,0);
        uiRow(.6,0,"UI +x",5,1,false);uiRow(.4,0,"UI +x",1,9);uiRow(.4,0,"UI +y",3,7);uiRow(.8,.3,"UI +x",6,8);
        collector.append("FLUID_SWEEP,0.2,0,UI +x,1,0,0,0,0,0,2,1,0,2\nSWEEP_END_zv3_ui_fixture\n");collector.finish();
        shell.fluidSweepRows=collector.rows();shell.fluidSweepRows[2].seed="UI, \"quoted failure\"";
        // A second owned context is necessary: another Bond in the first run
        // must fail association, even in a labelled UI fixture.
        auto otherContext=context;otherContext.runId="zv3_ui_other_bond";otherContext.bond=.3;
        SeamRowCollector other(otherContext);
        other.append("SWEEP_BEGIN_zv3_ui_other_bond\nFLUID_SWEEP,0.8,0.3,UI +x,1,0,0,0,0,0,6,8,0,2\n"
                     "FLUID_SEAM_AUDIT,UI,0,0,0,4,12,1e-10,300,1,1e-9,2,0,0,2,0.8,0,4096,5\nSWEEP_END_zv3_ui_other_bond\n");other.finish();
        if(shell.fluidSweepRows.size()==9&&other.rows().size()==1)shell.fluidSweepRows[7]=other.rows()[0];
        shell.fluidSweepStatus="UI-ONLY parser fixtures; not multiple physical solutions.";shell.fluidResultsTab=1;shell.fluidSweepColumn=2;
        shell.setProperty("fluidSweepSelectedFill",QVariant());shell.showDesignPanel("Results");shell.renderDesignPanels();
        shell.designResultsDock->show();shell.designResultsDock->raise();shell.resizeDocks({shell.designResultsDock},{320},Qt::Horizontal);QTest::qWait(150);
        auto table=shell.findChild<QTableWidget *>("fluidSweepTable");auto range=shell.findChild<QLabel *>("fluidSweepRangeSummary");
        check(table&&range&&table->rowCount()==9, "ZV3 UI-only parser rows rendered, including missing audit");
        if(table&&range) {
            table->setCurrentCell(0,0);QTest::qWait(30);
            check(range->text().contains("1 .. 3")&&range->text().contains("2 valid post-push"), "ZV3 range excludes failed extreme/baseline/other Bond");
            table->setCurrentCell(4,0);QTest::qWait(30);check(range->text().contains("unresolved"), "ZV3 zero valid members unresolved");
            table->setCurrentCell(7,0);QTest::qWait(30);check(range->text().contains("6 .. 6")&&range->text().contains("1 valid post-push"), "ZV3 other Bond has separate range");
            check(table->item(0,14)->foreground().color()==tokens.finish&&table->item(2,14)->foreground().color()==tokens.error&&table->item(8,14)->foreground().color()==tokens.warning,
                  "ZV3 valid/invalid/missing audit state colours use green/red/amber tokens");
            table->scrollToItem(table->item(0,14),QAbstractItemView::PositionAtCenter);QTest::qWait(100);capture("zv3-table-summary");crop(table,"zv3-table");
            activate();
            table->setCurrentCell(1,14);table->setFocus();QTest::qWait(30);check(table->hasFocus(),"ZV3 Results keyboard focus visible");
            const auto cells=table->viewport()->grab().toImage();
            for(int row:{0,2}) {
                const auto cell=table->visualItemRect(table->item(row,14)).adjusted(24,2,-2,-2).intersected(table->viewport()->rect());
                int pixels=0;const auto colour=row==0?tokens.finish:tokens.error;const double ratio=cells.devicePixelRatio();
                for(int y=int(cell.top()*ratio);y<int(cell.bottom()*ratio);++y)for(int x=int(cell.left()*ratio);x<int(cell.right()*ratio);++x)
                    if(within(cells.pixelColor(x,y),colour))++pixels;
                log<<"table text row "<<row<<" token pixels "<<pixels<<" DPR "<<ratio<<'\n';
                check(pixels>0,"ZV3 actual table text pixel "+QString::number(row));
            }
        }
        const auto csv=sweepCsv(shell.fluidSweepRows);save("zv3-ui-only.csv",csv);
        check(csv.contains("\"UI, \"\"quoted failure\"\"\"")&&csv.contains("missing audit")&&csv.contains("constraint"), "ZV3 CSV quotes failures and retains invalid/missing rows");
        auto plot=static_cast<SweepPlot *>(shell.findChild<QWidget *>("fluidSweepPlot"));
        if(plot) {
            auto scroll=static_cast<QScrollArea *>(shell.designResultsDock->widget());scroll->ensureWidgetVisible(plot);QTest::qWait(150);
            const auto pix=plot->grab();pix.save(out.filePath("zv3-plot.png"));const auto image=pix.toImage();
            check(plot->drawnMarkers().size()==9 && plot->drawnSeries().bands.size()==3, "ZV3 all rows visible; valid ranges segmented by fill/Bond");
            bool gap=true;for(const auto &b:plot->drawnSeries().bands)gap &= b.value!=.6;
            check(gap&&!plot->legendLabels().isEmpty(), "ZV3 invalid fill has no interpolated band; wrapped legends visible");
            QPointF middle;int points=0;
            for(const auto &m:plot->drawnMarkers())if(m.row==0||m.row==1||m.row==5||m.row==6){middle+=m.centre;++points;}
            if(points==4)probe("ZV3 gap background has no range band",middle/4,imagePixel(image,middle/4),plot->palette().base().color());
            else check(false,"ZV3 gap pixel endpoints available");
            for(const auto &m:plot->drawnMarkers())if(m.row==0||m.row==2||m.row==8)
                probe("ZV3 plot marker row "+QString::number(m.row),m.probe,imagePixel(image,m.probe),m.color);
            capture("zv3-plot-summary");
        } else check(false,"ZV3 Results plot exists");
        check(shell.width()==1600&&shell.height()==960&&shell.designResultsDock->width()>=320&&shell.designResultsDock->width()<=340,
              "ZV3 Results bounds at1600x960 and320px dock");
        isolated("after UI-only fixtures");
#ifdef Q_OS_WIN
        for(auto h:handles)CloseHandle(h);
#endif
    };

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
        verifySweeps(true);
        for (const QString &factor : {QString("1"), QString("1.5"), QString("2")}) {
            QProcess run;
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert("QT_SCALE_FACTOR", factor);
            environment.insert(childVariable, "1");
            run.setProcessEnvironment(environment);
            run.setWorkingDirectory(QDir::currentPath());
            run.setStandardOutputFile(out.filePath("scale-" + factor + "-stdout.txt"));
            run.setStandardErrorFile(out.filePath("scale-" + factor + "-stderr.txt"));
            const auto scaleDirectory=factor=="1"?QString("zv3-scale1"):factor=="1.5"?QString("zv3-scale1p5"):QString("zv3-scale2");
            run.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".",
                                                                "--verify-fluid-vanes", out.filePath(scaleDirectory), "-qwindowgeometry", "1600x960+-4000+-4000"});
            const bool done = run.waitForStarted(10000) && run.waitForFinished(300000);
            if (!done) {
                run.kill();
                run.waitForFinished(5000);
            }
            check(done && run.exitStatus() == QProcess::NormalExit && run.exitCode() == 0, "fluid vanes at QT_SCALE_FACTOR " + factor);
        }
    }
    if(child)verifySweeps(false);
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
