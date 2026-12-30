// D-297 Task 41: pick a control on screen, as part of the route learn-maker.
// Every event is a Qt event sent to a widget: the pointer of the desktop stays
// where it is. After each pick the app is compared with what it was before.
#include "verify_learnpick.h"

#include "engine.h"
#include "help/controllocator.h"
#include "help/helpfilter.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "learn/maker.h"
#include "learn/makerstep.h"
#include "learn/picker.h"
#include "learn/stepchoices.h"
#include "shell.h"
#include "verifycapture.h"
#include "viewport.h"

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QFile>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QWheelEvent>
#include <Qsci/qsciscintillabase.h>
#include <QtTest/QTest>
#include <optional>

void verifyLearnPick(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check)
{
    auto maker = shell.maker();
    maker->make();
    auto &draft = maker->draft();
    auto picker = maker->picker;
    const auto mouse = [](QWidget *w, QEvent::Type type, const QPoint &pos, Qt::MouseButton button, Qt::KeyboardModifiers keys = {}) {
        const bool down = type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick;
        QMouseEvent e(type, QPointF(pos), QPointF(w->mapToGlobal(pos)), button, down ? Qt::MouseButtons(button) : Qt::NoButton, keys);
        QApplication::sendEvent(w, &e);
    };
    const auto move = [&](QWidget *w, const QPoint &pos) { mouse(w, QEvent::MouseMove, pos, Qt::NoButton); };
    const auto click = [&](QWidget *w, const QPoint &pos, Qt::KeyboardModifiers keys = {}, Qt::MouseButton button = Qt::LeftButton) {
        QPointer<QWidget> alive(w);
        mouse(w, QEvent::MouseButtonPress, pos, button, keys);
        if (alive) mouse(w, QEvent::MouseButtonRelease, pos, button, keys);
    };
    const auto wheel = [](QWidget *w, const QPoint &pos, int delta, Qt::KeyboardModifiers keys = {}) {
        QWheelEvent e(QPointF(pos), QPointF(w->mapToGlobal(pos)), {}, QPoint(0, delta), Qt::NoButton, keys, Qt::NoScrollPhase, false);
        QApplication::sendEvent(w, &e);
    };
    // A shortcut of the app is refused as Qt asks for it, then the key comes.
    const auto key = [&](Qt::Key k) {
        QWidget *w = QApplication::activePopupWidget() ? QApplication::activePopupWidget() : shell.focusWidget() ? shell.focusWidget() : &shell;
        QKeyEvent ask(QEvent::ShortcutOverride, k, Qt::NoModifier);
        ask.ignore();
        QApplication::sendEvent(w, &ask);
        QKeyEvent press(QEvent::KeyPress, k, Qt::NoModifier);
        QApplication::sendEvent(w, &press);
        return ask.isAccepted();
    };
    const auto editor = [&] { return shell.editorWorkspace ? shell.editorWorkspace->currentEditor() : nullptr; };
    const auto number = [&](QWidget *w) { auto s = qobject_cast<QSpinBox *>(w); return s ? s->value() : -1; };
    const auto runCount = shell.findChild<QWidget *>("runCount");
    // What a pick must leave alone.
    const auto state = [&] {
        QStringList s{QString::number(int(shell.workspace())), engine.stateValues.value("state_revision").toString(), QString::number(engine.stateGeneration),
                      QString::number(engine.busy()), QString::number(shell.designUndo.count()), QString::number(shell.designUndo.index()), shell.design.sha256Hex(),
                      QString::number(quintptr(shell.focusWidget())), QString::number(number(runCount)), QString::number(draft.undoStack()->count()),
                      QString::number(shell.viewport->property("designPickCount").toInt())};
        const auto view = shell.viewport->camera.modelView();
        for (int i = 0; i < 16; ++i) s << QString::number(view.constData()[i]);
        for (auto t : shell.findChildren<QTreeWidget *>()) if (t->currentItem()) s << t->currentItem()->text(0);
        if (auto e = editor())
            s << e->text() << QString::number(e->SendScintilla(QsciScintillaBase::SCI_GETCURRENTPOS)) << QString::number(e->SendScintilla(QsciScintillaBase::SCI_CANUNDO))
              << QString::number(e->SendScintilla(QsciScintillaBase::SCI_GETZOOM));
        return s;
    };
    std::optional<Learn::Picked> got;
    const auto start = [&] { got.reset(); picker->start([&](const Learn::Picked &p) { got = p; }); };
    const auto outlined = [&](const QRect &global) {
        auto o = picker->outline();
        return o && o->isVisible() && o->isVisibleTo(o->window()) && o->rect().adjusted(0, 0, 1, 1).size().width() >= global.width()
            && QRect(o->mapToGlobal(QPoint()), o->size()).adjusted(-1, -1, 1, 1).contains(global.center());
    };
    // Picks what is at `pos` in `w` and compares.
    const auto pick = [&](const QString &what, QWidget *w, const QPoint &pos, const QString &target) {
        if (!check(w && w->isVisible() && !w->visibleRegion().isEmpty(), what + " is on screen")) return;
        const auto before = state();
        start();
        move(w, pos);
        check(picker->current().target == target && !picker->labelText().isEmpty() && outlined(QRect(w->mapToGlobal(pos), QSize(1, 1))),
              QString("%1 is outlined as \"%2\"").arg(what, picker->labelText().replace('\n', '/')) + " " + picker->current().target);
        QTest::qWait(30);
        Verify::captureWindow(w->window(), out, "pick-" + QString(what).replace(' ', '-'));
        if (auto label = shell.findChild<QLabel *>("learnPickLabel")) label->grab().save(out.filePath("pick-label.png"));
        move(w, pos);
        click(w, pos);
        check(got && got->target == target && !picker->active(), what + " gives " + (got ? got->target : QString("nothing")));
        mouse(w, QEvent::MouseButtonDblClick, pos, Qt::LeftButton);   // the user clicked twice
        mouse(w, QEvent::MouseButtonRelease, pos, Qt::LeftButton);
        QTest::qWait(60);
        const auto after = state();
        QStringList changed;
        for (int i = 0; i < qMax(before.size(), after.size()); ++i) if (before.value(i) != after.value(i)) changed << QString::number(i) + ": " + before.value(i).left(40) + " > " + after.value(i).left(40);
        check(changed.isEmpty() && !QApplication::activePopupWidget(), what + ": nothing else changed " + changed.join("; "));
    };
    const auto middle = [](QWidget *w) { return w ? w->visibleRegion().boundingRect().center() : QPoint(); };
    const auto located = [&](const QString &id) { return Help::locate(&shell, QString(), id).widget.data(); };

    // A button, from the form of a step.
    shell.selectWorkspace(Shell::Workspace::Evolve);
    maker->showTab("steps");
    maker->findChild<QAction *>("makerAdd_action")->trigger();
    QTest::qWait(100);
    auto pickButton = maker->findChild<QToolButton *>("makerStepPick");
    auto refine = located("evolve.refine");
    if (!check(pickButton && pickButton->isVisible() && refine && runCount, "a step form has Pick on screen")) return;
    const auto revision = engine.stateValues.value("state_revision").toString();
    QTest::mouseClick(pickButton, Qt::LeftButton);
    auto note = maker->findChild<QLabel *>("makerStepControlUnknown");
    check(picker->active() && note->isVisible() && note->text().contains("Esc"), "it says how to pick");
    move(maker, middle(maker));
    check(picker->labelText().contains("not part") && picker->current().target.isEmpty(), "the maker itself cannot be picked");
    click(maker->findChild<QPushButton *>("makerSave"), QPoint(5, 5));
    check(picker->active() && maker->unsaved(), "and a click on Save does not save");
    move(refine, middle(refine));
    click(refine, middle(refine));
    QTest::qWait(60);
    const auto step = [&] { return draft.step(maker->step()); };
    check(!picker->active() && !note->isVisible() && step().value("target") == "evolve.refine" && step().value("workspace") == "Evolve"
              && step().value("complete") == "target.activated", "the picked control is the step's, with its workspace and Done when");
    check(engine.stateValues.value("state_revision").toString() == revision && !engine.busy(), "and nothing was refined");
    pick("a button", refine, middle(refine), "evolve.refine");

    pick("a number field", runCount, QPoint(8, runCount->height() / 2), "evolve.runCount");

    // A menu item: the menus open, and the first item with a name is picked.
    {
        auto bar = shell.menuBar();
        QMenu *menu = nullptr;
        QAction *item = nullptr, *head = nullptr;
        for (auto top : bar->actions()) {
            if (!top->menu() || !top->isVisible() || item) continue;
            for (auto a : top->menu()->actions())
                if (!item && !a->menu() && a->isVisible() && a->isEnabled() && !a->isCheckable() && shell.controlHelp->entryForAction(a)) { item = a; menu = top->menu(); head = top; }
        }
        if (check(item, "a menu has an item with a name")) {
            int triggered = 0;
            const auto watch = QObject::connect(item, &QAction::triggered, &shell, [&] { ++triggered; });
            const auto before = state();
            start();
            click(bar, bar->actionGeometry(head).center());
            check(menu->isVisible() && picker->active(), "a click opens the menu " + QString(head->text()).remove('&'));
            const QPoint pos = menu->actionGeometry(item).center();
            move(menu, pos);
            const auto now = picker->current();
            check(!now.target.isEmpty() && picker->outline() && picker->outline()->window() == menu, "a menu item is outlined as \"" + picker->labelText() + "\"");
            QTest::qWait(30);
            Verify::captureWindow(menu, out, "pick-menu");
            if (!menu->isVisible()) {   // a window behind others can lose its menu
                click(bar, bar->actionGeometry(head).center());
                move(menu, pos);
            }
            click(menu, pos);
            QTest::qWait(60);
            check(got && got->target == now.target && !triggered && !menu->isVisible() && !QApplication::activePopupWidget() && state() == before,
                  "a menu item gives " + (got ? got->target : QString("nothing")) + ", is not chosen, and nothing else changed");
            QObject::disconnect(watch);
        }
    }

    // Inspector rows, and what is around them.
    auto inspector = shell.findChild<QDockWidget *>("inspector");
    inspector->show();
    inspector->raise();
    QTest::qWait(100);
    auto energy = inspector->findChild<QLabel *>("stateEnergy");
    pick("an Inspector row", energy, middle(energy), "evolve.inspector:Total energy");
    if (energy) {
        start();
        move(energy, middle(energy));
        const bool kept = key(Qt::Key_Up);
        check(kept && picker->current().target == "evolve.inspector" && outlined(QRect(inspector->mapToGlobal(inspector->rect().center()), QSize(1, 1))), "Up takes the panel around the row");
        key(Qt::Key_Down);
        check(picker->current().target == "evolve.inspector:Total energy", "Down goes back to the row");
        wheel(energy, middle(energy), 120);
        check(picker->current().target == "evolve.inspector", "the wheel does the same");
        wheel(energy, middle(energy), -120);
        check(picker->current().target == "evolve.inspector:Total energy", "both ways");
        key(Qt::Key_Escape);
        check(got && got->target.isEmpty() && !picker->active() && !picker->outline()->isVisible(), "Esc cancels");

        start();
        move(energy, middle(energy));
        click(energy, middle(energy), {}, Qt::RightButton);
        QContextMenuEvent menu(QContextMenuEvent::Mouse, middle(energy), energy->mapToGlobal(middle(energy)));
        QApplication::sendEvent(energy, &menu);
        check(got && got->target.isEmpty() && !picker->active() && !QApplication::activePopupWidget(), "a right click cancels and opens no menu");

        auto plain = new QPushButton("New", inspector->widget());
        plain->setGeometry(4, 4, 60, 24);
        plain->show();
        plain->raise();
        start();
        move(plain, QPoint(10, 10));
        check(picker->labelText().startsWith("This control has no name yet") && picker->current().target == "evolve.inspector", "a control without a name offers the panel around it");
        Verify::captureWindow(&shell, out, "pick-unnamed");
        picker->cancel();
        delete plain;
    }

    // Another workspace: Ctrl lets a click through.
    const QString file = out.filePath("picked.fe");
    QFile::remove(file);
    QFile::copy("fe/mound.fe", file);
    shell.selectWorkspace(Shell::Workspace::Editor);
    QString why;
    check(shell.editorWorkspace && shell.editorWorkspace->openFile(file, &why), "a datafile opens in the Editor " + why);
    QTest::qWait(200);
    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(100);
    auto toEditor = shell.findChild<QWidget *>("workspaceEditor");
    pick("a workspace tab", toEditor, middle(toEditor), "workspace.editor");
    start();
    click(toEditor, middle(toEditor), Qt::ControlModifier);
    QTest::qWait(150);
    check(shell.workspace() == Shell::Workspace::Editor && picker->active(), "Ctrl and a click change the workspace while picking");
    picker->cancel();
    if (auto e = editor()) {
        auto view = e->viewport();
        const auto lineAt = [&](long line) {
            const long at = e->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE, (unsigned long)(line - 1));
            return QPoint(view->width() / 2, int(e->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION, 0UL, at)) + 4);
        };
        e->SendScintilla(QsciScintillaBase::SCI_SETFIRSTVISIBLELINE, 0UL);
        pick("an Editor line", view, lineAt(5), "editor.line:5");
        start();
        move(view, lineAt(5));
        key(Qt::Key_Up);
        check(picker->current().target == "editor.line:5", "nothing around the text has a name, so Up stays at the line");
        const long zoom = e->SendScintilla(QsciScintillaBase::SCI_GETZOOM);
        const long lines = e->SendScintilla(QsciScintillaBase::SCI_GETLINECOUNT) - e->SendScintilla(QsciScintillaBase::SCI_LINESONSCREEN);
        wheel(view, lineAt(5), -120, Qt::ControlModifier);
        QTest::qWait(100);
        const long first = e->SendScintilla(QsciScintillaBase::SCI_GETFIRSTVISIBLELINE);
        check((lines <= 1 || first > 0) && e->SendScintilla(QsciScintillaBase::SCI_GETZOOM) == zoom && picker->active(),
              QString("Ctrl and the wheel scroll, to line %1 of %2, without zooming").arg(first + 1).arg(lines));
        picker->cancel();
    }

    // A shape and a parameter of the design.
    shell.selectWorkspace(Shell::Workspace::Design);
    auto design = Fluid::FluidDesign::empty();
    design.mesh.targetLength = "0.1";
    Fluid::Feature ball;
    ball.id = "learn-pick-ball";
    ball.name = "Ball";
    ball.fluid = design.fluids[1].id;
    ball.kind = Fluid::FeatureKind::Sphere;
    ball.dims = {{"radius", "R"}};
    design.features = {ball};
    Fluid::DesignParameter radius;
    radius.id = "learn-pick-radius";
    radius.name = "R";
    radius.expression = "1";
    design.parameters = {radius};
    shell.applyDesignEdit(design, "Test design");
    QRect spot;
    for (int i = 0; i < 100 && spot.isNull(); ++i) { QTest::qWait(50); spot = shell.tutorialFeatureRect("Ball"); }
    if (check(!spot.isNull(), "the design shows a ball")) {
        const QPoint pos = shell.viewport->mapFrom(&shell, spot.center());
        pick("a Design shape", shell.viewport, pos, "feature:Ball");
        start();
        move(shell.viewport, pos);
        key(Qt::Key_Up);
        check(picker->current().target == "design.viewport", "Up takes the view around the shape");
        picker->cancel();
    }
    // A button that only opens a menu opens it; the button is then around the items.
    QToolButton *folded = nullptr;
    for (auto b : shell.findChildren<QToolButton *>())
        if (!folded && b->isVisible() && !b->visibleRegion().isEmpty() && b->menu() && b->popupMode() == QToolButton::InstantPopup
            && b->objectName().startsWith("ribbonCollapsed_")) folded = b;
    if (check(folded, "a folded ribbon group is on screen")) {
        const auto before = state();
        start();
        click(folded, middle(folded));
        check(folded->menu()->isVisible() && picker->active(), "a click opens its menu " + folded->objectName());
        key(Qt::Key_Escape);
        QTest::qWait(60);
        check(!folded->menu()->isVisible() && !picker->active() && got && got->target.isEmpty() && state() == before, "Esc closes the menu and cancels, and nothing else changed");
    }
    QTreeWidgetItem *item = nullptr;
    for (auto t : shell.findChildren<QTreeWidget *>())
        if (auto i = t->isVisible() ? t->findItems("R", Qt::MatchExactly | Qt::MatchRecursive).value(0) : nullptr) {
            item = i;
            t->scrollToItem(i);
            QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, t->visualItemRect(i).center());
            break;
        }
    QTest::qWait(300);
    QLineEdit *value = nullptr;
    for (auto e : shell.findChildren<QLineEdit *>("designParameter_R")) value = e;
    for (QWidget *p = value; p; p = p->parentWidget())
        if (auto dock = qobject_cast<QDockWidget *>(p)) { dock->show(); dock->raise(); break; }
    QTest::qWait(150);
    if (check(item && value, "Properties shows the parameter R")) pick("a parameter field", value, middle(value), "design.parameter:R");

    // A tour stop keeps to the workspace of its step.
    maker->findChild<QAction *>("makerAdd_tour")->trigger();
    draft.setField(maker->step(), "workspace", "Evolve");
    maker->findChild<QPushButton *>("makerStopAdd")->click();
    QTest::qWait(60);
    const auto stop = [&] { return step().value("stops").toArray().at(0).toObject(); };
    auto stopPick = maker->findChild<QToolButton *>("makerStopPick");
    auto browser = located("design.browser");
    if (check(stopPick && browser, "a stop has Pick on screen")) {
        stopPick->click();
        click(browser, middle(browser));
        auto stopNote = maker->findChild<QLabel *>("makerStopControlUnknown");
        check(stop().value("target").toString().isEmpty() && stopNote->isVisible() && stopNote->text().contains("Evolve"), "a control of another workspace is not taken: " + stopNote->text());
        draft.setField(maker->step(), "workspace", "Design");
        QTest::qWait(30);
        stopPick = maker->findChild<QToolButton *>("makerStopPick");
        stopPick->click();
        click(browser, middle(browser));
        check(stop().value("target").toString().startsWith("design.") && !stop().value("title").toString().isEmpty() && !stopNote->isVisible(),
              "one of the same workspace is, with its title: " + stop().value("target").toString());
    }
    Verify::captureWindow(&shell, out, "pick-stop");

    maker->selectStep(0);
    QTest::qWait(30);
    maker->findChild<QToolButton *>("makerStepPick")->click();
    check(picker->active(), "picking starts again");
    maker->save();
    maker->close();
    check(!picker->active() && !maker->isVisible(), "closing the maker ends it");
}
