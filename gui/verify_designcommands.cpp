// --verify-design-commands DIR (R5, Task 48): real clicks on the DESIGN and
// FLUID ribbons open the Extrude, Revolve, Box and Fill tank command dialogs.
// Each proves the dialog-level purity Task 44's unit tests leave out: a
// preview draws the proposal but leaves Shell::design bytes, the Design Undo
// index and the clean state as they were; Enter (OK) adds exactly one Undo
// entry holding the previewed document; Cancel and Esc restore byte for byte.
// Enter and Esc are pressed without clicking into the dialog first. Then the
// History bar: a click reopens a feature in edit mode, a drag reorders, and
// Suppress and Delete each add one Undo entry. Measure reports the known
// separation of two boxes. The route runs itself again at QT_SCALE_FACTOR 1.5
// and 2 and captures the whole window at each scale, one with the local
// Design section on so the fragment discard is seen.
#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "shell.h"
#include "engine.h"
#include "ribbon.h"
#include "viewport.h"
#include "verifycapture.h"
#include "fluid/historybar.h"
#include "fluid/sectionpanel.h"
#include "fluid/units.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QTabBar>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

namespace {
const char *childVariable = "EVOLVER_DESIGN_COMMANDS_CHILD";

// The fixture: a square profile beside a construction line, and a box tank clear of it.
Fluid::FluidDesign commandFixture()
{
    using namespace Fluid;
    auto d = FluidDesign::empty();
    d.gravity.enabled = false;
    Sketch s;
    s.id = Authoring::newAuthorId();
    s.name = "Profile";
    const double xy[4][2] = { { 1, 0 }, { 2, 0 }, { 2, 1 }, { 1, 1 } };
    for (int j = 0; j < 4; ++j) {
        s.points.append({ j, xy[j][0], xy[j][1] });
        s.entities.append({ j, EntityKind::Line, j, (j + 1) % 4 });
    }
    s.points.append({ 4, 0, 0 });
    s.points.append({ 5, 0, 1 });
    SketchEntity axis{ 4, EntityKind::Line, 4, 5 };
    axis.construction = true;
    s.entities.append(axis);
    s.points.append({6, -4, -1});
    s.points.append({7, -4, 2});
    SketchEntity secondAxis{5, EntityKind::Line, 6, 7};
    secondAxis.construction = true;
    s.entities.append(secondAxis);
    d.sketches.append(s);
    Feature tank;
    tank.id = Authoring::newAuthorId();
    tank.name = "Tank 1";
    tank.kind = FeatureKind::BoxTank;
    tank.role = Role::Wall;
    tank.dims = { { "width", "4" }, { "depth", "4" }, { "height", "3" }, { "wall", "0.1" } };
    tank.origin = { "-8", "0", "0" };
    d.features.append(tank);
    return d;
}

// Two unit boxes whose top faces are 3 design lengths apart along X.
Fluid::FluidDesign measureFixture()
{
    using namespace Fluid;
    auto d = FluidDesign::empty();
    d.gravity.enabled = false;
    for (int i = 0; i < 2; ++i) {
        Feature box;
        box.id = Authoring::newAuthorId();
        box.name = "Box " + QString::number(i + 1);
        box.kind = FeatureKind::Box;
        box.role = Role::Wall;
        box.dims = { { "width", "1" }, { "depth", "1" }, { "height", "1" } };
        box.origin = { QString::number(3 * i), "0", "0" };
        d.features.append(box);
    }
    return d;
}
}

int verifyDesignCommands(Shell &shell, Engine &engine, const QString &directory)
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
    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR", "1");
    // RD-20 whole window, plus the framebuffer composited under the overlays
    // because QWidget::grab omits the QOpenGLWidget's QPainter annotations.
    auto view = [&](const QString &name) {
        if (auto a = shell.viewport->findChild<QAction *>("viewport." + name))
            a->trigger();
        wait([&] { return !shell.viewport->navigation.animating(); });
        QTest::qWait(50);
    };
    // Frames what is drawn now, the preview included; the camera is local and not part of any check.
    auto frame = [&] {
        shell.viewport->fit();
        wait([&] { return !shell.viewport->navigation.animating(); });
        view("isometric");
    };
    auto capture = [&](const QString &name) {
        frame();
        QTest::qWait(150);
        const bool window = Verify::captureWindow(&shell, out, name);
        auto picture = shell.grab();
        const auto framebuffer = shell.viewport->grabFramebuffer();
        QPainter painter(&picture);
        painter.drawImage(QRect(shell.viewport->mapTo(&shell, QPoint()), shell.viewport->size()), framebuffer);
        const auto centre = shell.viewport->parentWidget();
        for (auto overlay : centre->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
            if (overlay != shell.viewport && overlay->isVisible())
                overlay->render(&painter, overlay->mapTo(&shell, QPoint()));
        painter.end();
        check(window && picture.save(out.filePath(name + "-composited.png")), "whole-window capture " + name + " at scale " + scale);
    };
    check(wait([&] { return engine.ready && !engine.busy(); }), "real engine ready");
    log << "platform " << QGuiApplication::platformName() << " renderer " << shell.viewport->renderer << " GL " << shell.viewport->version << '\n';
    check(QGuiApplication::platformName() == "windows" && shell.isVisible() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0 && shell.frameGeometry().bottom() < 0, "real window exposed off desktop");
    check(shell.viewport->isValid(), "real graphics context");
    const QString renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"), "real hardware OpenGL");
    // Qt multiplies QT_SCALE_FACTOR by the display scale Windows reports for
    // the window (150 percent gives 1.5), so the expected ratio is the product.
    const double displayScale = Verify::systemScale(&shell);
    log << "scale " << scale << " display scale " << displayScale << " device pixel ratio " << shell.devicePixelRatioF() << '\n';
    check(std::fabs(shell.devicePixelRatioF() - scale.toDouble() * displayScale) < 1e-9, "device pixel ratio matches QT_SCALE_FACTOR " + scale + " times the display scale");
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))
        autosave->setChecked(false);
    shell.viewport->setPresentation(ViewPresentation::legacy());
    shell.setMinimumSize(1600, 960);
    shell.resize(1600, 960);
    const int engineHistory = shell.historyRecords.size();
    auto mode = WorkspaceEvidence::selector(shell);
    check(mode != nullptr, "workspace switch exists");
    if (!mode)
        return 1;
    mode->setCurrentIndex(2);
    QTest::qWait(200);
    check(shell.designMode && shell.ribbon != nullptr, "Design workspace with its ribbon");
    if (!shell.ribbon)
        return 1;
    shell.applyDesignEdit(commandFixture(), "Design commands route fixture");
    shell.designUndo.clear();
    QTest::qWait(200);
    auto &v = *shell.viewport;

    auto windowClick = [&](QWidget *w, QPoint at, Qt::MouseButton button = Qt::LeftButton) {
        QTest::mouseClick(shell.windowHandle(), button, Qt::NoModifier, w->mapTo(&shell, at));
        QTest::qWait(60);
    };
    auto tab = [&](const QString &name) {
        auto tabs = shell.findChild<QTabBar *>("designRibbonTabs");
        int index = -1;
        for (int i = 0; tabs && i < tabs->count(); ++i)
            if (tabs->tabText(i) == name)
                index = i;
        check(tabs && index >= 0 && tabs->isVisible(), "ribbon tab " + name + " visible");
        if (tabs && index >= 0)
            windowClick(tabs, tabs->tabRect(index).center());
        check(shell.ribbon->currentTab() == name, "ribbon tab " + name + " current after a click");
    };
    auto ribbonClick = [&](const QString &id) {
        auto control = shell.ribbon->button(id);
        const bool shown = control && control->isVisible() && control->isEnabled() && !control->icon().isNull();
        if (control)
            log << "ribbon " << id << " visible " << control->isVisible() << " enabled " << control->isEnabled() << '\n';
        check(shown, "visible enabled ribbon action " + id);
        if (shown)
            windowClick(control, control->rect().center());
        return shown;
    };
    // Real keys go to the window; Qt delivers them to whatever has focus, so nothing clicks into the dialog first.
    auto windowKey = [&](Qt::Key key) {
        shell.raise();
        shell.activateWindow();
        shell.windowHandle()->requestActivate();
        const bool active = wait([&] { return shell.isActiveWindow(); }, 3000);
        shell.viewport->setFocus(Qt::OtherFocusReason);
        QTest::qWait(50);
        auto focus = QApplication::focusWidget();
        check(active && focus == shell.viewport, "keyboard input has active viewport focus");
        log << "key " << key << " focus " << (focus ? focus->metaObject()->className() + QString(" ") + focus->objectName() : QString("none")) << '\n';
        QTest::keyClick(shell.windowHandle(), key);
        QTest::qWait(80);
    };
    auto browserClick = [&](const Id &id) {
        auto tree = shell.findChild<QTreeWidget *>("designTree");
        QTreeWidgetItem *found = nullptr;
        for (QTreeWidgetItemIterator it(tree); tree && *it; ++it)
            if ((*it)->data(0, Qt::UserRole).toString() == id)
                found = *it;
        check(found != nullptr, "Browser lists " + id);
        if (!found)
            return;
        tree->scrollToItem(found);
        windowClick(tree->viewport(), tree->visualItemRect(found).center());
        check(shell.designSelection == id, "Browser click selects " + id);
    };
    auto typeField = [&](const QString &key, const QString &text) {
        auto input = shell.commandDialog ? shell.commandDialog->findChild<QLineEdit *>("commandField_" + key) : nullptr;
        check(input && input->isVisible(), "dialog field " + key + " visible");
        if (!input)
            return;
        windowClick(input, input->rect().center());
        QTest::keyClick(shell.windowHandle(), Qt::Key_A, Qt::ControlModifier);
        QTest::keyClicks(input, text);
        QTest::qWait(80);
        check(input->text() == text, "typed " + text + " into " + key);
    };
    auto dialogButton = [&](const QString &name) {
        auto button = shell.commandDialog ? shell.commandDialog->findChild<QPushButton *>(name) : nullptr;
        check(button && button->isVisible() && button->isEnabled(), "dialog button " + name + " visible and enabled");
        if (button)
            windowClick(button, button->rect().center());
    };
    auto sceneSignature = [&] {
        // Triangle positions only: a highlight recolours without changing the geometry drawn.
        const auto &s = v.designScene();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        for (const auto &t : s.triangles)
            hash.addData(QByteArrayView(reinterpret_cast<const char *>(t.p), sizeof t.p));
        return QString::number(s.triangles.size()) + " " + QString::fromLatin1(hash.result().toHex().left(16));
    };
    struct Baseline {
        QByteArray bytes;
        int index = 0;
        int count = 0;
        bool clean = false;
        QString label;
        QString scene;
    };
    int saves = 0;
    // A save makes the document clean through the production path, so the clean check means something.
    auto baseline = [&] {
        QString why;
        const bool saved = shell.saveDesign(out.filePath(QString("before-%1.evfd").arg(++saves)), &why);
        check(saved && shell.designUndo.isClean(), "design saved and clean before the command");
        QTest::qWait(50);
        return Baseline{ shell.design.serialize(), shell.designUndo.index(), shell.designUndo.count(), shell.designUndo.isClean(), mode->itemText(2), sceneSignature() };
    };
    auto unchanged = [&](const Baseline &b) {
        return shell.design.serialize() == b.bytes && shell.designUndo.index() == b.index && shell.designUndo.count() == b.count
            && shell.designUndo.isClean() == b.clean && mode->itemText(2) == b.label;
    };
    auto previewPure = [&](const Baseline &b, const QString &what) {
        log << what << " preview scene " << sceneSignature() << " document scene " << b.scene << '\n';
        check(shell.commandDialog && shell.designPreviewing && sceneSignature() != b.scene, what + " draws the proposal");
        check(unchanged(b), what + " preview leaves the design bytes, Undo index and clean state unchanged");
    };
    auto restored = [&](const Baseline &b, const QString &what) {
        check(!shell.commandDialog && !shell.designPreviewing, what + " closes the dialog and ends the preview");
        check(unchanged(b), what + " restores the design byte for byte with the Undo index and clean state");
        check(sceneSignature() == b.scene, what + " draws the current document again");
    };
    auto open = [&](const QString &id, const QString &title) {
        ribbonClick(id);
        const bool opened = wait([&] { return !shell.commandDialog.isNull(); }, 2000);
        auto heading = opened ? shell.commandDialog->findChild<QLabel *>("commandDialogTitle") : nullptr;
        check(opened && shell.commandDialog->isVisible() && heading && heading->text() == title, "ribbon " + id + " opens the " + title + " dialog");
        return opened;
    };
    // Cancel after a typed change, Esc straight after opening, then Enter straight after opening.
    auto exercise = [&](const QString &id, const QString &title, const QString &key, const QString &typed, const QString &captureName) {
        auto b = baseline();
        if (open(id, title)) {
            previewPure(b, title + " on open");
            const auto opening = sceneSignature();
            typeField(key, typed);
            check(sceneSignature() != opening, title + " preview follows the typed " + key);
            previewPure(b, title + " after typing " + key);
            if (!captureName.isEmpty())
                capture(captureName);
            dialogButton("commandDialogCancel");
            restored(b, title + " Cancel");
        }
        if (open(id, title)) {
            previewPure(b, title + " before Esc");
            windowKey(Qt::Key_Escape);
            restored(b, title + " Esc");
        }
        Id created;
        if (open(id, title)) {
            const auto proposal = shell.commandDialog->session().proposed(nullptr);
            created = shell.commandDialog->session().context().newId;
            check(proposal.has_value(), title + " default proposal is valid");
            windowKey(Qt::Key_Return);
            check(!shell.commandDialog, title + " Enter closes the dialog");
            check(shell.designUndo.index() == b.index + 1 && shell.designUndo.count() == b.count + 1, title + " Enter adds exactly one Design Undo entry");
            check(proposal && shell.design.serialize() == proposal->serialize(), title + " commits the previewed document");
            check(shell.design.feature(created) != nullptr && !shell.designUndo.isClean(), title + " adds its feature and marks the design modified");
            shell.designUndo.undo();
            check(shell.design.serialize() == b.bytes, title + " Undo restores the document byte for byte");
            shell.designUndo.redo();
            check(proposal && shell.design.serialize() == proposal->serialize(), title + " Redo restores the commit byte for byte");
        }
        return created;
    };

    v.fit();
    wait([&] { return !v.navigation.animating(); });
    view("isometric");
    QTest::qWait(200);
    const Id sketch = shell.design.sketches[0].id;
    const Id tank = shell.design.features[0].id;
    tab("DESIGN");
    capture("fixture");

    // Extrude and Revolve take the sketch selected in the Browser.
    browserClick(sketch);
    {
        const auto b = baseline();
        if (open("design.create_10", "Revolve")) {
            frame();
            dialogButton("commandField_axis");
            const double unit = toSI(Quantity::Length, effectiveUnits(shell.design.units).length, 1);
            const double point[3] = {-4 * unit, 1.5 * unit, 0};
            QPointF pixel;
            check(v.projectPoint(point, &pixel), "non-first construction line projects into viewport");
            check(v.rect().contains(pixel.toPoint()) && shell.childAt(v.mapTo(&shell, pixel.toPoint())) == &v, "non-first construction line is exposed for a viewport pick");
            windowClick(&v, pixel.toPoint());
            check(shell.commandDialog && shell.commandDialog->session().context().axisEntity == 5, "actual viewport pick selects the non-first construction line");
            check(v.designAxisHighlights.size() == 1, "chosen Revolve line is highlighted");
            capture("revolve-axis-pick");
            previewPure(b, "Revolve axis selection");
            auto clear = shell.commandDialog ? shell.commandDialog->findChild<QToolButton *>("commandField_axis_clear") : nullptr;
            check(clear != nullptr, "axis selection can be cleared");
            if (clear)
                windowClick(clear, clear->rect().center());
            check(shell.commandDialog && shell.commandDialog->session().value("axis").isEmpty() && !shell.commandDialog->session().proposed(nullptr), "cleared axis requires a new selection");
            check(unchanged(b), "clearing the Revolve axis leaves document and Undo unchanged");
            auto axes = shell.commandDialog ? shell.commandDialog->findChild<QComboBox *>("commandField_axis_source") : nullptr;
            check(axes && axes->currentIndex() == -1 && axes->findData(0) >= 0 && axes->findData(5) == axes->count() - 1,
                  "the Axis dropdown lists both profile and construction lines");
            if (axes) {
                QTest::keyClick(axes, Qt::Key_End);
                QTest::qWait(100);
            }
            const auto proposal = shell.commandDialog ? shell.commandDialog->session().proposed(nullptr) : std::nullopt;
            check(proposal && proposal->features.last().axisEntity == 5 && v.designAxisHighlights.size() == 1,
                  "the Axis dropdown restores a valid preview about the second construction line");
            previewPure(b, "Revolve axis dropdown");
            auto chooseAxis = [&](const QString &label) {
                auto combo = shell.commandDialog->findChild<QComboBox *>("commandField_axis_source");
                const int index = combo ? combo->findText(label) : -1;
                check(index >= 0, label + " appears in the Axis dropdown");
                if (index < 0)
                    return;
                QTest::keyClick(combo, Qt::Key_Home);
                for (int i = 0; i < index; ++i)
                    QTest::keyClick(combo, Qt::Key_Down);
                QTest::qWait(100);
            };
            chooseAxis("Global X");
            check(shell.commandDialog->session().proposed(nullptr).has_value(), "Global X previews on an XY sketch");
            chooseAxis("Global Y");
            check(shell.commandDialog->session().proposed(nullptr).has_value(), "Global Y previews on an XY sketch");
            chooseAxis("Global Z");
            QString why;
            check(!shell.commandDialog->session().proposed(&why) && why.contains("Global Z axis must lie in the sketch plane"),
                  "Global Z explains why it cannot revolve this XY sketch");
            check(unchanged(b), "global axis selections leave document and Undo unchanged");
            dialogButton("commandDialogCancel");
            restored(b, "Revolve axis Cancel");
        }
    }
    browserClick(sketch);
    const Id extrude = exercise("design.create_9", "Extrude", "distance", "3", "extrude-preview");
    check(shell.design.feature(extrude) && shell.design.feature(extrude)->sketch == sketch && shell.design.feature(extrude)->distance == "1", "Extrude made from the selected sketch with the default distance");
    browserClick(sketch);
    const Id revolve = exercise("design.create_10", "Revolve", "angle", "90", "revolve-preview");
    check(shell.design.feature(revolve) && shell.design.feature(revolve)->axisEntity == 4 && shell.design.feature(revolve)->revolveDegrees == "360", "Revolve about the sketch's construction line, a full turn");
    const Id box = exercise("design.create_0", "Box", "width", "3", "box-preview");
    check(shell.design.feature(box) && shell.design.feature(box)->dims.value("width") == "1", "Box made with the default width");
    tab("FLUID");
    const Id fill = exercise("design.fill_tank", "Fill tank", "height", "0.25", "fill-preview");
    const auto *filled = shell.design.feature(fill);
    check(filled && filled->role == Role::Liquid, "Fill tank adds a liquid in the tank");
    tab("DESIGN");
    v.fit();
    wait([&] { return !v.navigation.animating(); });
    view("isometric");

    // Section on (Task 46): the scene's far half is discarded by the fragment shader.
    browserClick(box);
    for (const QString &operation : {QString("move"), QString("rotate")}) {
        const auto b = baseline();
        for (bool accept : {false, true}) {
            if (!open("design." + operation, operation == "move" ? "Move" : "Rotate"))
                continue;
            const QString key = operation == "move" ? "dx" : "degrees";
            const QString original = shell.commandDialog->session().value(key);
            const auto from = v.designAxisPixel(0).toPoint();
            const auto to = from + QPoint(35, -25);
            QTest::mousePress(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, v.mapTo(&shell, from));
            QTest::mouseMove(shell.windowHandle(), v.mapTo(&shell, to), 80);
            QTest::mouseRelease(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, v.mapTo(&shell, to));
            QTest::qWait(100);
            previewPure(b, operation + " gizmo drag");
            auto dialog = shell.commandDialog;
            auto field = dialog ? dialog->findChild<QLineEdit *>("commandField_" + key) : nullptr;
            check(field && field->text() != original && std::fabs(field->text().toDouble()) > 1e-9, operation + " gizmo changes dialog fields");
            if (!accept)
                capture(operation + "-gizmo-preview");
            const auto proposal = dialog ? dialog->session().proposed(nullptr) : std::optional<FluidDesign>();
            if (accept) {
                dialogButton("commandDialogOk");
                check(!shell.commandDialog && proposal && shell.design.sameDocument(*proposal) && shell.designUndo.index() == b.index + 1, operation + " gizmo OK commits one Undo entry");
                shell.designUndo.undo();
                check(shell.design.serialize() == b.bytes, operation + " gizmo Undo restores bytes");
            } else {
                dialogButton("commandDialogCancel");
                restored(b, operation + " gizmo Cancel");
            }
        }
    }
    {
        const auto b = baseline();
        if (open("design.create_0", "Box")) {
            check(!v.designDragStarted(0), "unrelated command dialog blocks gizmo drag");
            previewPure(b, "blocked gizmo drag");
            dialogButton("commandDialogCancel");
            restored(b, "blocked gizmo Cancel");
        }
    }
    // The gizmo commits were undone; the following fixture has no redo branch.
    shell.designUndo.clear();

    {
        const auto b = baseline();
        ribbonClick("viewport.section");
        QTest::qWait(150);
        check(shell.designSectionPanel && shell.designSectionPanel->isVisible() && shell.designSectionPanel->section().on, "INSPECT Section turns the local section on");
        check(unchanged(b) && shell.historyRecords.size() == engineHistory, "the section changes no document, Undo or engine state");
        capture("section");
        ribbonClick("viewport.section");
        check(shell.designSectionPanel && !shell.designSectionPanel->section().on, "INSPECT Section turns the section off again");   // FIX-010
    }

    // History bar: a click reopens the feature in edit mode.
    auto bar = shell.historyBar;
    check(bar && bar->isVisible(), "History bar visible");
    if (!bar)
        return 1;
    bar->refresh();
    auto historyIndex = [&](const Id &id) {
        for (int i = 0; i < bar->count(); ++i)
            if (bar->idAt(i) == id)
                return i;
        return -1;
    };
    auto historyPoint = [&](const Id &id) {
        const QRect cell = bar->itemRect(historyIndex(id));
        check(cell.isValid() && bar->rect().contains(cell.center()), "History item " + id + " on the bar");
        return cell.center();
    };
    auto featureOrder = [&] {
        QStringList ids;
        for (const auto &f : shell.design.features)
            ids << f.id;
        return ids;
    };
    {
        const auto b = baseline();
        windowClick(bar, historyPoint(box));
        const bool opened = wait([&] { return !shell.commandDialog.isNull(); }, 2000);
        auto heading = opened ? shell.commandDialog->findChild<QLabel *>("commandDialogTitle") : nullptr;
        auto width = opened ? shell.commandDialog->findChild<QLineEdit *>("commandField_width") : nullptr;
        check(opened && shell.commandDialog->session().editing() && shell.commandDialog->session().context().edited == box && heading && heading->text() == "Edit Box", "History click reopens Box in edit mode");
        check(width && width->text() == "1", "edit mode shows the feature's own width");
        check(unchanged(b), "edit mode open leaves the design unchanged");
        capture("history-edit");
        windowKey(Qt::Key_Escape);
        restored(b, "Edit Box Esc");
        windowClick(bar, historyPoint(box));
        wait([&] { return !shell.commandDialog.isNull(); }, 2000);
        typeField("width", "2");
        previewPure(b, "Edit Box after typing width");
        dialogButton("commandDialogOk");
        check(!shell.commandDialog && shell.designUndo.index() == b.index + 1 && shell.designUndo.count() == b.count + 1, "Edit Box OK adds exactly one Design Undo entry");
        check(shell.design.feature(box) && shell.design.feature(box)->dims.value("width") == "2" && shell.design.features.size() == 5, "Edit Box replaces the feature in place with width 2");
    }

    // A drag moves Box onto Extrude's place.
    {
        const auto b = baseline();
        const auto before = featureOrder();
        const QPoint from = bar->mapTo(&shell, historyPoint(box));
        const QPoint to = bar->mapTo(&shell, historyPoint(extrude));
        QTest::mousePress(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, from);
        for (int step = 1; step <= 8; ++step) {
            QTest::mouseMove(shell.windowHandle(), from + (to - from) * step / 8);
            QTest::qWait(20);
        }
        QTest::mouseRelease(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, to);
        QTest::qWait(80);
        const auto after = featureOrder();
        log << "order before " << before.join(',') << " after " << after.join(',') << '\n';
        check(shell.designUndo.index() == b.index + 1 && shell.designUndo.count() == b.count + 1, "History drag adds exactly one Design Undo entry");
        check(after.indexOf(box) == before.indexOf(extrude) && after.size() == before.size(), "History drag moves Box to Extrude's place");
        shell.designUndo.undo();
        check(shell.design.serialize() == b.bytes, "Undo of the drag restores the order byte for byte");
        shell.designUndo.redo();
    }

    // The context menu's Suppress and Delete.
    auto menuChoice = [&](const Id &id, const QString &entry) {
        QString seen;
        QTimer::singleShot(200, &shell, [&] {
            auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu)
                return;
            for (auto action : menu->actions())
                seen += action->text() + ";";
            for (auto action : menu->actions())
                if (action->text() == entry) {
                    QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, menu->actionGeometry(action).center());
                    return;
                }
            menu->close();
        });
        windowClick(bar, historyPoint(id), Qt::RightButton);
        QTest::qWait(400);
        log << "History menu " << seen << '\n';
        return seen.contains(entry + ";");
    };
    {
        const auto b = baseline();
        check(menuChoice(revolve, "Suppress"), "History menu offers Suppress");
        check(shell.designUndo.index() == b.index + 1 && shell.designUndo.count() == b.count + 1, "Suppress adds exactly one Design Undo entry");
        check(shell.design.feature(revolve) && shell.design.feature(revolve)->suppressed, "Suppress marks Revolve suppressed");
        capture("history-suppressed");
    }
    {
        const auto b = baseline();
        check(menuChoice(fill, "Delete"), "History menu offers Delete");
        check(shell.designUndo.index() == b.index + 1 && shell.designUndo.count() == b.count + 1, "Delete adds exactly one Design Undo entry");
        check(!shell.design.feature(fill) && shell.design.feature(tank), "Delete removes the fill and keeps the tank");
        shell.designUndo.undo();
        check(shell.design.serialize() == b.bytes, "Undo of Delete restores the document byte for byte");
    }

    // Measure: the top faces of two unit boxes 3 lengths apart.
    shell.applyDesignEdit(measureFixture(), "Measure fixture");
    shell.designUndo.clear();
    v.fit();
    wait([&] { return !v.navigation.animating(); });
    view("isometric");
    QTest::qWait(200);
    {
        const auto b = baseline();
        const QString unit = effectiveUnits(shell.design.units).length;
        const double metres = toSI(Quantity::Length, unit, 1);
        check(open("design.measure", "Measure"), "Measure dialog open");
        for (const auto &f : shell.design.features)
            log << f.name << ' ' << f.id << '\n';
        for (int i = 0; i < 2; ++i) {
            const double top[3] = { 3 * i * metres, 0, metres };
            QPointF pixel;
            check(v.projectPoint(top, &pixel), "top face centre projects");
            const QPoint at = pixel.toPoint();
            log << "top face " << i << " pixel " << at.x() << ',' << at.y() << '\n';
            const auto hit = shell.childAt(v.mapTo(&shell, at));
            check(v.rect().contains(at) && hit == &v, "top face centre on the viewport");
            windowClick(&v, at);
            const auto faces = shell.commandDialog ? shell.commandDialog->session().context().faces : QVector<PickedFace>();
            for (const auto &face : faces)
                log << "pick " << i << " face " << face.feature << ' ' << face.index << '\n';
        }
        auto label = shell.commandDialog ? shell.commandDialog->findChild<QLabel *>("commandDialogMeasurement") : nullptr;
        const QString text = label ? label->text() : QString();
        log << "measurement " << QString(text).replace('\n', "; ") << '\n';
        const QString expected = "Centroid distance " + QString::number(3, 'g', 6) + " " + unit;
        check(label && label->isVisible() && label->height() >= label->heightForWidth(label->width()), "the whole measurement is shown");
        check(label && label->isVisible() && text.contains(expected) && text.contains("Closest distance " + QString::number(2, 'g', 6) + " " + unit) && text.contains("Angle between normals 0 deg"), "Measure reports the known separation of the top faces: centroids 3 " + unit + ", closest 2 " + unit);
        check(unchanged(b), "Measure leaves the design unchanged");
        capture("measure");
        windowKey(Qt::Key_Return);
        check(!shell.commandDialog && unchanged(b), "Measure OK closes without a Design Undo entry");
    }
    // P12: production tank dialog and obstacle properties, with document Undo.
    {
        shell.applyDesignEdit(FluidDesign::empty(), "P12 controls fixture");
        shell.designSelection.clear();
        tab("DESIGN");
        const auto b = baseline();
        open("design.create_domed_tank", "Domed tank");
        previewPure(b, "Domed tank");
        auto role = shell.commandDialog ? shell.commandDialog->findChild<QComboBox *>("commandField_role") : nullptr;
        check(role && role->currentText() == "Wall", "Domed tank shows Wall role");
        dialogButton("commandDialogOk");
        check(shell.design.features.size() == 1 && shell.design.features[0].kind == FeatureKind::DomedTank
              && shell.designUndo.index() == b.index + 1, "Domed tank commits one Undo entry");
        shell.designUndo.undo();
        check(shell.design.serialize() == b.bytes, "Domed tank Undo restores document");
        shell.designUndo.redo();
        auto fixture = shell.design;
        auto sketch = commandFixture().sketches[0];
        sketch.plane = SketchPlane::XZ;
        fixture.sketches = {sketch};
        shell.applyDesignEdit(fixture, "P12 sketch fixture");
        browserClick(sketch.id);
        const int before = shell.designUndo.index();
        ribbonClick("design.role_obstacle");
        check(shell.design.features.size() == 2 && shell.design.features.last().role == Role::Obstacle
              && shell.design.features.last().sketch == sketch.id && shell.designUndo.index() == before + 1,
              "closed sketch becomes an obstacle with one Undo entry");
        auto copies = shell.findChild<QSpinBox *>("designObstacleCopies");
        auto thickness = shell.findChild<QLineEdit *>("designObstacleHalfThickness");
        auto axis = shell.findChild<QComboBox *>("designObstacleAxis");
        check(copies && thickness && axis && copies->minimum() == 1 && copies->maximum() == 36,
              "obstacle thickness copies and axis properties exist");
        if (copies) {
            const int index = shell.designUndo.index();
            windowClick(copies, copies->rect().center());
            QTest::keyClick(copies, Qt::Key_A, Qt::ControlModifier);
            QTest::keyClicks(copies, "4");
            QTest::keyClick(copies, Qt::Key_Return);
            QTest::qWait(100);
            check(shell.design.features.last().dims.value("copies") == "4" && shell.designUndo.index() == index + 1,
                  "Copies four commits one Undo entry");
            int triangles = 0;
            for (const auto &t : v.designScene().triangles)
                if (t.feature == shell.design.features.last().id) ++triangles;
            check(triangles == 8, "viewport draws four sketch plate copies");
            shell.designUndo.undo();
            check(shell.design.features.last().dims.value("copies", "1") == "1", "Copies Undo restores one");
        }
        auto broken = shell.design;
        broken.sketches[0].entities.removeAt(3);
        shell.applyDesignEdit(broken, "P12 open profile diagnostic");
        auto diagnostics = shell.findChild<QLabel *>("designPropertiesDiagnostics");
        check(diagnostics && diagnostics->text().contains("closed simple planar profile"),
              "open obstacle refusal appears in Properties diagnostics");
    }
    check(shell.historyRecords.size() == engineHistory, "no engine command from the Design commands");

    if (!qEnvironmentVariableIsSet(childVariable)) {
        for (const QString &factor : { QString("1.5"), QString("2") }) {
            QProcess child;
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert("QT_SCALE_FACTOR", factor);
            environment.insert(childVariable, "1");
            child.setProcessEnvironment(environment);
            child.setWorkingDirectory(QDir::currentPath());
            child.setStandardOutputFile(out.filePath("scale-" + factor + "-stdout.txt"));
            child.setStandardErrorFile(out.filePath("scale-" + factor + "-stderr.txt"));
            child.start(QCoreApplication::applicationFilePath(), { "--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-design-commands", out.filePath("scale-" + factor), "-qwindowgeometry", "1600x960+-4000+-4000" });
            const bool done = child.waitForStarted(10000) && child.waitForFinished(300000);
            if (!done) {
                child.kill();
                child.waitForFinished(5000);
            }
            check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "design commands at QT_SCALE_FACTOR " + factor);
        }
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
