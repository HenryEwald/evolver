// gui/verify_motion.cpp
// D-252: --verify-motion DIR. Interface motion in the real window against the
// real engine, with motion Full (every other route forces Off). It checks:
//   1. each indicator and crossfade reaches its final state within its
//      duration + 100 ms;
//   2. a second click mid-transition ends on the second target;
//   3. Shell::dispatch is not delayed by a running transition;
//   4. the busy line stays hidden for a short command and shows for a long one;
//      buttons keep their look for a short command and fade for a long one;
//   5. a notice pauses while hovered and is announced; a failed command opens
//      the error banner; the console counts unread lines and Ctrl+End jumps;
//   6. the crossfade overlay holds the drawn GL viewport (no blank frame);
//   7. Off and Full end with the same geometry after the same gestures;
//   8. the viewport frame rate while orbiting during g 100 on refined cube.fe.
// Evidence goes to DIR/checks.txt, DIR/timings.txt and DIR/*.png.
#include "engine.h"
#include "feedback.h"
#include "motion.h"
#include "motionstyle.h"
#include "motionwidgets.h"
#include "announce.h"
#include "shell.h"
#include "viewport.h"
#include "workspacebar.h"
#include "workspacechrome.h"
#include "verify_workspacecommon.h"
#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QFile>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QTabBar>
#include <QTextStream>
#include <QToolButton>
#include <QAction>
#include <QtTest/QTest>
#include <algorithm>
#include <cmath>
#include <functional>

namespace {
SelectionIndicator *indicatorNamed(QWidget *root, const char *name)
{
    return dynamic_cast<SelectionIndicator *>(root->findChild<QWidget *>(name));
}

// Distinct colours in a region of an image: a blank (uncleared or one-colour)
// frame has very few.
int distinctColours(const QImage &image, const QRect &region)
{
    QSet<QRgb> seen;
    const QRect r = region.intersected(image.rect());
    for (int y = r.top(); y <= r.bottom(); y += 2)
        for (int x = r.left(); x <= r.right(); x += 2) {
            seen.insert(image.pixel(x, y));
            if (seen.size() > 400) return int(seen.size());
        }
    return int(seen.size());
}
} // namespace

int verifyMotion(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(directory + "/checks.txt"), times(directory + "/timings.txt");
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text) || !times.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks), timing(&times);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto condition, int limit = 15000) {
        QElapsedTimer timer;
        timer.start();
        while (!condition() && !engine.failed && timer.elapsed() < limit) QTest::qWait(5);
        return condition() && !engine.failed;
    };
    auto settle = [&] { return wait([&] { return engine.ready && !engine.busy(); }, 60000); };
    int finished = 0;
    QString lastOutcome;
    const auto previousFinished = engine.commandFinished;
    engine.commandFinished = [&, previousFinished](const QString &outcome, const QString &boundary) {
        ++finished;
        lastOutcome = outcome;
        if (previousFinished) previousFinished(outcome, boundary);
    };
    auto run = [&](const QString &command) {
        const int before = finished;
        if (!shell.dispatch(command, "Motion verification")) return false;
        return wait([&] { return finished > before; }, 120000) && settle();
    };
    auto snap = [&](const QString &name) { shell.grab().save(directory + "/" + name + ".png"); };

    log << "platform " << QGuiApplication::platformName() << " scale " << shell.devicePixelRatioF() << '\n';
    check(wait([&] { return engine.ready; }, 30000), "real engine ready with cube.fe");
    check(shell.viewport->isValid() && shell.viewport->frames > 0, "GL viewport drawing");

    // Warm every surface with motion Off, so first-use construction does not
    // count against a transition's time.
    Motion::setMode(Motion::Mode::Off);
    Feedback::setOverlaysEnabled(true);
    auto chrome = shell.workspaceChrome;
    auto bar = shell.workspaceBar;
    check(chrome && bar, "workspace bar and Evolve chrome present");
    if (!chrome || !bar) { log << "RESULT FAIL\n"; return 1; }
    WorkspaceEvidence::userSwitch(shell, 1);
    WorkspaceEvidence::userSwitch(shell, 2);
    WorkspaceEvidence::userSwitch(shell, 0);
    // Where a crossfade's grab spends its time on this renderer.
    {
        QElapsedTimer t;
        t.start();
        const QPixmap whole = shell.grab();
        const qint64 window = t.restart();
        const QImage gl = shell.viewport->grabFramebuffer();
        const qint64 frame = t.restart();
        timing << "grab: window " << window << " ms, GL framebuffer alone " << frame << " ms ("
               << whole.width() << 'x' << whole.height() << ")\n";
    }
    // The synchronous cost of the switch itself, motion Off, for comparison.
    qint64 offClick = 0;
    {
        QElapsedTimer t;
        t.start();
        QTest::mouseClick(WorkspaceEvidence::barButton(shell, 1), Qt::LeftButton);
        offClick = t.elapsed();
        WorkspaceEvidence::settle(shell, 1);
        WorkspaceEvidence::userSwitch(shell, 0);
    }
    for (const auto &name : {"evolution", "inspector"})
        if (auto row = chrome->selector(name)) QTest::mouseClick(row, Qt::LeftButton);
    for (const auto &name : {"history", "console"})
        if (auto row = chrome->selector(name)) QTest::mouseClick(row, Qt::LeftButton);
    QTest::qWait(200);

    Motion::setMode(Motion::Mode::Full);
    check(Motion::mode() == Motion::Mode::Full && Motion::duration(Motion::Standard) == int(std::lround(200 * Motion::scale())),
          "route runs with interface motion Full");
    timing << "scale " << Motion::scale() << " Standard " << Motion::duration(Motion::Standard) << " Emphasis "
           << Motion::duration(Motion::Emphasis) << " Fast " << Motion::duration(Motion::Fast) << '\n';

    // A transition's time from the gesture until it rests.
    // started: the gesture's own clock, so a change that begins on the next
    // event-loop pass still counts from the click.
    QElapsedTimer gesture;
    auto measure = [&](const QString &what, int budget, auto moving) {
        QElapsedTimer &t = gesture;
        if (!t.isValid()) t.start();
        while (moving() && t.elapsed() < budget + 3000) QTest::qWait(2);
        const qint64 ms = t.elapsed();
        t.invalidate();
        timing << what << ' ' << ms << " ms (budget " << budget << ")\n";
        return ms;
    };
    const int standard = Motion::duration(Motion::Standard);
    auto click = [&](QWidget *w, SelectionIndicator *ind) {
        gesture.start();
        QTest::mouseClick(w, Qt::LeftButton);
        QElapsedTimer t;
        t.start();
        while (ind && !ind->moving() && t.elapsed() < 50) QTest::qWait(1);
        return ind && ind->moving();
    };
    auto describe = [&](const QString &what, SelectionIndicator *ind, QWidget *target) {
        log << "  " << what << " destination " << ind->destination().x() << ',' << ind->destination().y() << ' '
            << ind->destination().width() << 'x' << ind->destination().height() << " resting "
            << ind->restingRect(target).x() << ',' << ind->restingRect(target).y() << ' ' << ind->restingRect(target).width()
            << 'x' << ind->restingRect(target).height() << " hidden " << ind->isHidden() << " moving " << ind->moving() << '\n';
    };

    // 1, 6. Workspace bar pill and the page crossfade, Evolve -> Editor.
    const int page = Motion::duration(Motion::Emphasis);   // D-316
    auto pill = bar->indicator();
    auto evolveButton = WorkspaceEvidence::barButton(shell, 0), editorButton = WorkspaceEvidence::barButton(shell, 1);
    {
        const QRect viewportInWindow(shell.viewport->mapTo(&shell, QPoint()), shell.viewport->size());
        click(editorButton, pill);
        const qint64 fullClick = gesture.elapsed();
        // The transition is timed from the moment the event loop is free
        // again; the switch's own work, the same in Off, is reported apart.
        gesture.start();
        timing << "workspace switch click handling: Off " << offClick << " ms, Full " << fullClick << " ms\n";
        check(fullClick <= offClick + 100, QString("the crossfade adds under 100 ms to the switch (Off %1 ms, Full %2 ms)")
              .arg(offClick).arg(fullClick));
        QPointer<QWidget> overlay = Motion::crossfadeOverlay(&shell);
        check(pill->moving(), "workspace pill travels on a switch");
        check(overlay != nullptr, "workspace page crossfade overlay shown");
        if (auto label = qobject_cast<QLabel *>(overlay.data())) {
            const QImage picture = label->pixmap().toImage();
            picture.save(directory + "/crossfade-overlay.png");
            const QPoint at = label->mapTo(&shell, QPoint());
            const double dpr = picture.devicePixelRatio();
            const QRect inPicture(QPointF((viewportInWindow.topLeft() - at) * dpr).toPoint(),
                                  QSizeF(viewportInWindow.size() * dpr).toSize());
            const int colours = distinctColours(picture, inPicture);
            log << "overlay viewport colours " << colours << '\n';
            check(colours > 20, "crossfade overlay holds the drawn GL viewport (no blank frame)");
        }
        // The fade starts after the first frame over the new page (that
        // frame's paint is the switch's own cost); from then on it must run
        // its whole duration without a stalled frame swallowing it.
        qint64 pillMs = -1, fadeMs = -1, fadeStart = -1, last = 0, longest = 0, longestFading = 0;
        int ticks = 0;
        while ((pillMs < 0 || fadeMs < 0) && gesture.elapsed() < standard + 3000) {
            if (pillMs < 0 && !pill->moving()) pillMs = gesture.elapsed();
            if (fadeStart < 0 && (overlay.isNull() || overlay->property("crossfadeStarted").toBool())) fadeStart = gesture.elapsed();
            if (fadeMs < 0 && (overlay.isNull() || !overlay->isVisible())) fadeMs = gesture.elapsed();
            QTest::qWait(2);
            const qint64 now = gesture.elapsed();
            longest = qMax(longest, now - last);
            if (fadeStart >= 0 && fadeMs < 0) longestFading = qMax(longestFading, now - last);
            last = now;
            ++ticks;
        }
        const qint64 fadeRun = fadeMs >= 0 && fadeStart >= 0 ? fadeMs - fadeStart : -1;
        timing << "workspace transition: " << ticks << " event-loop passes, longest " << longest << " ms, longest while fading "
               << longestFading << " ms\n";
        timing << "workspace pill ended " << pillMs << " ms\n"
               << "workspace crossfade started " << fadeStart << " ms, ended " << fadeMs << " ms, ran " << fadeRun
               << " ms (budget " << page + 100 << ")\n";
        check(pillMs >= 0 && fadeMs >= 0 && qAbs(pillMs - fadeMs) <= 32 && pill->isHidden() && WorkspaceEvidence::current(shell) == 1,
              QString("workspace pill and page finish together (pill %1 ms, fade %2 ms)").arg(pillMs).arg(fadeMs));
        check(fadeStart >= 0 && fadeStart <= 400, QString("workspace crossfade starts after the first frame, within 400 ms (%1 ms)").arg(fadeStart));
        check(fadeRun >= page - 20 && fadeRun <= page + 100,
              QString("workspace crossfade runs its full %1 ms once started (%2 ms)").arg(page).arg(fadeRun));
        check(longestFading <= 60, QString("no frame stalls the running crossfade over 60 ms (%1 ms)").arg(longestFading));
        check(!evolveButton->property("motionTransit").toBool() && !editorButton->property("motionTransit").toBool(),
              "no button keeps the transit property at rest");
    }
    // 2. A second click mid-transition ends on the second target.
    {
        click(evolveButton, pill);
        QTest::qWait(standard / 3);
        const bool midway = pill->moving();
        gesture.invalidate();
        QTest::mouseClick(editorButton, Qt::LeftButton);
        measure("workspace pill retarget", page + 100, [&] { return pill->moving(); });
        check(midway && WorkspaceEvidence::current(shell) == 1 && editorButton->isDown() == false
                  && pill->destination() == pill->restingRect(editorButton) && pill->isHidden(),
              "workspace pill: a second click mid-transition ends on the second target");
        WorkspaceEvidence::userSwitch(shell, 0);
        QTest::qWait(page + 400);
    }
    // A shared end time alone misses a highlight that leads the page.
    // Check every direction, including leaving Design via the Evolve layout.
    for (int target : {1, 2, 0, 2, 1, 0}) {
        const int source = WorkspaceEvidence::current(shell);
        const QRectF from = pill->restingRect(WorkspaceEvidence::barButton(shell, source));
        click(WorkspaceEvidence::barButton(shell, target), pill);
        QPointer<QWidget> sheet = Motion::crossfadeOverlay(&shell);
        bool aligned = sheet && pill->current() == from;
        int frames = 0;
        double previous = 0;
        while (sheet && pill->moving() && gesture.elapsed() < standard + 3000) {
            const double painted = sheet->property("pagePainted").toDouble();
            const double expected = from.x() + (pill->destination().x() - from.x()) * Motion::easeInOutCubic(painted);
            if (qAbs(pill->current().x() - expected) > 0.01) aligned = false;
            if (painted > previous) ++frames;
            previous = painted;
            QTest::qWait(2);
        }
        check(aligned && frames > 0 && !pill->moving() && WorkspaceEvidence::current(shell) == target,
              QString("workspace %1 to %2: highlight follows painted page (%3 blended frames)")
              .arg(source).arg(target).arg(frames));
        gesture.invalidate();
    }
    // 1, 2. Rail edge and drawer line.
    {
        auto edge = chrome->railEdge();
        auto evolution = chrome->selector("evolution"), inspector = chrome->selector("inspector"), mesh = chrome->selector("mesh");
        // Critique F6 made the rail optional and off by default; the edge only
        // travels on a visible rail, so show it for these checks and restore it.
        const bool railWas = chrome->railEnabled();
        chrome->setRailEnabled(true);
        QTest::qWait(standard + 100);
        check(edge && evolution && inspector && mesh, "rail rows and edge present");
        if (edge && evolution && inspector && mesh) {
            check(click(evolution, edge), "rail edge travels on a panel change");
            const auto ms = measure("rail edge", standard + 100, [&] { return edge->moving(); });
            check(ms <= standard + 100 && evolution->isChecked(), QString("rail edge rests within %1 ms (%2 ms)").arg(standard + 100).arg(ms));
            QPointer<QWidget> paneFade = Motion::crossfadeOverlay(chrome->activePanel());
            Q_UNUSED(paneFade);
            click(mesh, edge);
            QTest::qWait(standard / 3);
            click(inspector, edge);
            measure("rail edge retarget", standard + 100, [&] { return edge->moving(); });
            describe("rail edge", edge, inspector);
            check(inspector->isChecked() && edge->destination() == edge->restingRect(inspector) && edge->isHidden(),
                  "rail edge: a second click mid-transition ends on the second target");
        }
        chrome->setRailEnabled(railWas);
        QTest::qWait(50);
        auto line = chrome->drawerLine();
        auto console = chrome->selector("console"), history = chrome->selector("history");
        check(line && console && history, "drawer selectors and line present");
        if (line && console && history) {
            check(click(history, line), "drawer line travels on a pane change");
            const auto ms = measure("drawer line", standard + 100, [&] { return line->moving(); });
            check(ms <= standard + 100 && history->isChecked(), QString("drawer line rests within %1 ms (%2 ms)").arg(standard + 100).arg(ms));
            click(console, line);
            QTest::qWait(standard / 3);
            click(history, line);
            QTest::qWait(standard / 6);
            click(console, line);
            measure("drawer line retarget", standard + 100, [&] { return line->moving(); });
            describe("drawer line", line, console);
            check(console->isChecked() && line->destination() == line->restingRect(console) && line->isHidden(),
                  "drawer line: a second click mid-transition ends on the second target");
        }
    }
    // 1. Design task underline.
    {
        WorkspaceEvidence::userSwitch(shell, 2);
        QTest::qWait(page + 400);
        auto tabs = shell.findChild<QTabBar *>("designRibbonTabs");
        auto underline = indicatorNamed(&shell, "designTaskUnderline");
        if (tabs && underline && tabs->count() > 1 && tabs->isVisible()) {
            const int target = tabs->currentIndex() == 0 ? 1 : 0;
            gesture.start();
            QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(target).center());
            const bool moved = underline->moving();
            const auto ms = measure("design underline", standard + 100, [&] { return underline->moving(); });
            check(tabs->currentIndex() == target && ms <= standard + 100 && (moved || tabs->tabRect(target).y() != tabs->tabRect(0).y()),
                  QString("Design task underline rests within %1 ms (%2 ms)").arg(standard + 100).arg(ms));
            snap("design-underline");
        } else {
            log << "NOTE Design task underline not reachable in this layout\n";
        }
        WorkspaceEvidence::userSwitch(shell, 0);
        QTest::qWait(page + 400);
    }

    // 3. Dispatch is not delayed by a running transition.
    {
        auto evolution = chrome->selector("evolution"), inspector = chrome->selector("inspector");
        QTest::mouseClick(evolution, Qt::LeftButton);
        const bool inFlight = chrome->railEdge()->moving() || Motion::liveCount() > 0;
        const int before = finished;
        QElapsedTimer t;
        t.start();
        const bool sent = shell.dispatch("g 1", "Motion verification");
        const qint64 returned = t.elapsed();
        const bool started = wait([&] { return engine.busy() || finished > before; }, 2000);
        const qint64 reached = t.elapsed();
        timing << "dispatch returned " << returned << " ms, engine reached " << reached << " ms\n";
        check(inFlight && sent && returned < 50 && started && reached < standard,
              QString("dispatch during a transition is not delayed (returned %1 ms, engine %2 ms)").arg(returned).arg(reached));
        wait([&] { return finished > before; }, 30000);
        settle();
        QTest::mouseClick(inspector, Qt::LeftButton);
        QTest::qWait(standard + 100);
    }

    // 4. Busy line: hidden for a short command, shown for a long one.
    auto busy = shell.busyLine;
    check(busy != nullptr, "busy line present");
    {
        const int shown = busy->shownCount;
        QElapsedTimer t;
        t.start();
        check(run("g 1"), "short command g 1 ran");
        const qint64 ms = t.elapsed();
        QTest::qWait(BusyLine::ShowDelay + 100);
        timing << "short command " << ms << " ms\n";
        check(ms >= BusyLine::ShowDelay || busy->shownCount == shown,
              QString("busy line stays hidden for a short command (%1 ms)").arg(ms));
    }
    // 4. Buttons the engine locks: no visible change in a short command.
    QList<QWidget *> locked;
    for (auto action : {"runAction", "refineAction"})
        if (auto a = shell.findChild<QAction *>(action))
            for (auto o : a->associatedObjects())
                if (auto b = qobject_cast<QToolButton *>(o); b && b->isVisible()) { locked << b; break; }
    if (auto count = shell.findChild<QWidget *>("runCount"); count && count->isVisible()) locked << count;
    check(locked.size() == 3, QString("Run, Refine and the iteration count are visible (%1)").arg(locked.size()));
    auto looks = [&] {
        QList<QImage> images;
        for (auto w : locked) {
            // Not grab(): it fills the rounded corners with a palette colour
            // that depends on isEnabled() and is never drawn on screen.
            const double ratio = w->devicePixelRatioF();
            QImage image((QSizeF(w->size()) * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
            image.setDevicePixelRatio(ratio);
            image.fill(Qt::transparent);
            w->render(&image, QPoint(), QRegion(), QWidget::DrawChildren);
            images << image;
        }
        return images;
    };
    {
        QTest::qWait(500);
        const auto rest = looks();
        QList<bool> enabledAtRest;
        for (auto w : locked) enabledAtRest << w->isEnabled();
        bool changedState = false, changedLook = false;
        auto compare = [&](const QString &when) {
            const auto now = looks();
            for (int k = 0; k < now.size(); ++k) {
                if (now[k] == rest[k]) continue;
                if (!changedLook) {
                    rest[k].save(directory + "/look-rest.png");
                    now[k].save(directory + "/look-changed.png");
                    log << "NOTE control " << k << " changed look " << when << ", enabled " << locked[k]->isEnabled()
                        << ", held " << MotionStyle::holdsLook(locked[k]) << '\n';
                }
                changedLook = true;
            }
        };
        int samples = 0;
        qint64 longest = 0;
        for (int i = 0; i < 5; ++i) {
            const int before = finished;
            QElapsedTimer t;
            t.start();
            // recalc leaves the energy for the next check to change.
            shell.dispatch("recalc", "Motion verification");
            while ((finished == before || !engine.ready) && t.elapsed() < 5000) {
                for (int k = 0; k < locked.size(); ++k) changedState |= locked[k]->isEnabled() != enabledAtRest[k];
                compare("during the run");
                ++samples;
                QTest::qWait(1);
            }
            longest = qMax(longest, t.elapsed());
            QTest::qWait(20);
            compare("after the run");
        }
        timing << "short runs: longest " << longest << " ms, " << samples << " looks compared\n";
        check(changedState, "a short command still locks the buttons at once");
        if (longest < MotionStyle::EnableHold)
            check(!changedLook, QString("buttons look the same through five short commands (longest %1 ms)").arg(longest));
        else
            log << "NOTE short commands took " << longest << " ms; unchanged look not exercised\n";
    }
    // 5. Values switch, then flash.
    {
        const QString was = shell.energyLabel ? shell.energyLabel->text() : QString();
        check(run("g 5"), "g 5 ran");
        auto label = shell.energyLabel;
        QWidget *overlay = label ? label->findChild<QWidget *>("motionFlash", Qt::FindDirectChildrenOnly) : nullptr;
        check(label && label->isVisible() && label->text() != was && overlay && overlay->isVisible(),
              "a changed published energy switches to the published text and flashes");
        snap("value-flash");
    }
    // 5. Notices: hover pauses the countdown; the notice is announced.
    {
        Announce::clear();
        const QString text = "Motion route notice";
        shell.notify(text, 0, int(Feedback::Kind::Info));
        auto cards = shell.notices->cards();
        NoticeCard *card = cards.isEmpty() ? nullptr : cards.first();
        check(card && card->notice().text == text, "notice card posted");
        check(Announce::recent().contains(text), "notice announced");
        check(!shell.notices->history().isEmpty() && shell.notices->history().first().text == text, "notice kept in history");
        if (card) {
            QTest::qWait(Motion::duration(Motion::Emphasis) + 50);
            snap("notice");
            QEnterEvent enter(QPointF(5, 5), QPointF(card->mapTo(&shell, QPoint(5, 5))), QPointF(card->mapToGlobal(QPoint(5, 5))));
            QApplication::sendEvent(card, &enter);
            const int a = card->remaining();
            QTest::qWait(600);
            const int b = card->remaining();
            check(card->paused() && std::abs(a - b) < 60, QString("notice pauses while hovered (%1 -> %2 ms)").arg(a).arg(b));
            QEvent leave(QEvent::Leave);
            QApplication::sendEvent(card, &leave);
            QPointer<NoticeCard> alive(card);
            check(!card->paused(), "notice resumes when the pointer leaves");
            wait([&] { return alive.isNull() || !alive->isVisible(); }, b + 2000);
            check(alive.isNull() || !alive->isVisible(), "notice leaves after its life");
        }
        // A repeated warning replaces the shown copy instead of stacking.
        const QString repeated = "Motion route repeated warning";
        for (int i = 0; i < 3; ++i) shell.notify(repeated, 0, int(Feedback::Kind::Warning));
        QApplication::processEvents();
        int copies = 0;
        for (auto c : shell.notices->cards()) if (c->notice().text == repeated) ++copies;
        check(copies == 1, QString("a repeated notice shows once (%1 shown)").arg(copies));
        for (auto c : shell.notices->cards()) c->dismiss();
    }
    // 5. Error banner.
    {
        const QString bad = "motion_route_undefined_name";
        run(bad);
        QTest::qWait(standard + 100);
        auto banner = shell.errorBanner;
        check(banner && banner->open() && banner->isVisible() && banner->command() == bad && banner->height() > 0,
              "a failed command opens the error banner");
        snap("error-banner");
        if (banner) {
            banner->dismiss();
            QTest::qWait(standard + 100);
            check(!banner->open(), "error banner dismisses");
        }
    }
    // 5. Console: unread lines pill and Ctrl+End.
    {
        if (auto console = chrome->selector("console"); console && !console->isChecked()) QTest::mouseClick(console, Qt::LeftButton);
        QTest::qWait(standard + 100);
        const QString lines = "for ( inx := 1 ; inx <= 60 ; inx += 1 ) print inx";
        run(lines);
        auto barV = shell.transcript->verticalScrollBar();
        barV->setValue(barV->minimum());
        QTest::qWait(50);
        run(lines);
        QTest::qWait(100);
        auto jump = shell.consoleJump;
        check(jump && jump->unread() > 0 && jump->isVisible(), QString("console counts unread lines (%1)").arg(jump ? jump->unread() : -1));
        snap("console-new-lines");
        // Ctrl+End is a shortcut, which Qt runs only in its active window.
        WorkspaceEvidence::activate(shell);
        shell.transcript->setFocus();
        QTest::keyClick(shell.transcript, Qt::Key_End, Qt::ControlModifier);
        QTest::qWait(standard + 100);
        check(barV->value() == barV->maximum() && jump && jump->unread() == 0 && !jump->isVisible(),
              "Ctrl+End scrolls to the end and clears the pill");
    }

    // 7. Off and Full end with the same geometry after the same gestures.
    auto scenario = [&] {
        WorkspaceEvidence::userSwitch(shell, 1);
        WorkspaceEvidence::userSwitch(shell, 0);
        QTest::mouseClick(chrome->selector("mesh"), Qt::LeftButton);
        QTest::mouseClick(chrome->selector("history"), Qt::LeftButton);
        chrome->setDrawerCollapsed(true);
        QTest::qWait(50);
        chrome->setDrawerCollapsed(false);
        QTest::mouseClick(chrome->selector("inspector"), Qt::LeftButton);
        QTest::mouseClick(chrome->selector("console"), Qt::LeftButton);
        QTest::qWait(Motion::duration(Motion::Emphasis) + Motion::duration(Motion::Standard) + 200);
        QStringList state;
        state << QString("workspace %1").arg(WorkspaceEvidence::current(shell));
        for (auto d : shell.findChildren<QDockWidget *>())
            if (d->isVisible())
                state << QString("%1 %2,%3 %4x%5").arg(d->objectName()).arg(d->x()).arg(d->y()).arg(d->width()).arg(d->height());
        for (auto w : shell.findChildren<QWidget *>())
            if (dynamic_cast<SelectionIndicator *>(w)) state << QString("%1 %2").arg(w->objectName()).arg(w->isVisible());
        state << QString("overlays %1").arg(shell.findChildren<QWidget *>("motionCrossfade").size());
        state.sort();
        return state;
    };
    {
        Motion::setMode(Motion::Mode::Off);
        scenario();
        const auto off = scenario();
        Motion::setMode(Motion::Mode::Full);
        const auto full = scenario();
        QFile f(directory + "/geometry-off-full.txt");
        if (f.open(QIODevice::WriteOnly | QIODevice::Text))
            f.write(("Off\n" + off.join('\n') + "\nFull\n" + full.join('\n') + '\n').toUtf8());
        check(off == full, "Off and Full end with identical geometry");
        snap("evolve-rest");
    }

    // 4, 8. Busy line and the frame rate during g 100 on refined cube.fe.
    {
        check(run("r") && run("r") && run("r"), "cube.fe refined three times");
        auto &v = *shell.viewport;
        // Reference: the same orbit with the engine idle, Off and Full, so the
        // figure during g 100 can be read against what this renderer allows.
        auto orbitFps = [&](int ms) {
            QTest::qWait(100);
            const int start = v.frames;
            QElapsedTimer c;
            c.start();
            while (c.elapsed() < ms) { v.orbit(2, -1); QTest::qWait(1); }
            return (v.frames - start) / (c.nsecsElapsed() / 1e9);
        };
        // Alternating samples, so host noise falls on both modes alike.
        double idleOff = 0, idleFull = 0;
        for (int i = 0; i < 3; ++i) {
            Motion::setMode(Motion::Mode::Off);
            idleOff += orbitFps(700) / 3;
            Motion::setMode(Motion::Mode::Full);
            idleFull += orbitFps(700) / 3;
        }
        timing << "idle orbit Off " << idleOff << " fps, Full " << idleFull << " fps\n";
        log << "GL renderer " << v.renderer << "; idle orbit Off " << idleOff << " fps, Full " << idleFull << " fps\n";
        check(idleFull >= 0.9 * idleOff, QString("Full motion costs the idle orbit under 10% (%1 vs %2 fps)")
              .arg(idleFull, 0, 'f', 1).arg(idleOff, 0, 'f', 1));
        v.commitCamera();
        settle();
        const int shown = busy->shownCount;
        const int before = finished;
        check(shell.dispatch("g 100", "Motion verification") && wait([&] { return engine.busy() || finished > before; }, 5000),
              "g 100 started");
        int frames = v.frames;
        QElapsedTimer clock;
        clock.start();
        bool busySeen = false;
        while (finished == before && clock.elapsed() < 20000) {
            v.orbit(2, -1);
            QTest::qWait(1);
            if (clock.elapsed() > BusyLine::ShowDelay + 50 && busy->isVisible()) busySeen = true;
        }
        const double seconds = clock.nsecsElapsed() / 1e9;
        const double fps = (v.frames - frames) / seconds;
        timing << "g 100 " << seconds << " s, " << (v.frames - frames) << " frames, " << fps << " fps\n";
        log << "g 100 on refined cube.fe: " << seconds << " s, orbit " << fps << " fps\n";
        if (seconds > (BusyLine::ShowDelay + 150) / 1000.0)
            check(busySeen && busy->shownCount > shown, "busy line shows during g 100");
        check(fps >= 50, QString("viewport holds 50 fps during g 100 (%1 fps)").arg(fps, 0, 'f', 1));
        settle();
        // The line of g 100 stays for its minimum time (400 ms). On a fast host
        // g 1000 would start inside it and keep that line instead of showing
        // its own after the delay (FIX-097), so let it hide first.
        check(wait([&] { return !busy->isVisible(); }, BusyLine::MinimumVisible + 1000), "busy line of g 100 hides before the next command");
        // A command long enough to pass the 300 ms delay on any host.
        const int before2 = finished, shown2 = busy->shownCount;
        QElapsedTimer longRun;
        longRun.start();
        shell.dispatch("g 1000", "Motion verification");
        bool seen = false;
        qint64 appeared = -1, faded = -1;
        QList<QImage> lockedLook;
        QTest::qWait(0);
        const bool heldFirst = std::any_of(locked.begin(), locked.end(), [](QWidget *w) { return MotionStyle::holdsLook(w); });
        while (finished == before2 && longRun.elapsed() < 120000) {
            if (!seen && busy->isVisible()) { seen = true; appeared = longRun.elapsed(); }
            if (faded < 0 && longRun.elapsed() > MotionStyle::EnableHold
                && std::none_of(locked.begin(), locked.end(), [](QWidget *w) { return MotionStyle::holdsLook(w); })) {
                faded = longRun.elapsed();
                lockedLook = looks();
            }
            QTest::qWait(5);
        }
        const qint64 longMs = longRun.elapsed();
        timing << "g 1000 " << longMs << " ms, busy line appeared at " << appeared << " ms\n";
        if (longMs > BusyLine::ShowDelay + 150)
            check(seen && busy->shownCount == shown2 + 1 && appeared >= BusyLine::ShowDelay - 20,
                  QString("busy line shows after 300 ms for a long command (at %1 ms)").arg(appeared));
        else
            log << "NOTE g 1000 finished in " << longMs << " ms; busy line show not exercised\n";
        settle();
        QTest::qWait(BusyLine::MinimumVisible + 200);
        check(!busy->isVisible(), "busy line hides after the command");
        const auto after = looks();
        timing << "locked look complete at " << faded << " ms\n";
        if (longMs > MotionStyle::EnableHold + standard + 100) {
            bool allChanged = lockedLook.size() == locked.size();
            for (int k = 0; allChanged && k < locked.size(); ++k) allChanged = lockedLook[k] != after[k];
            check(heldFirst && faded >= MotionStyle::EnableHold && allChanged,
                  QString("a long command shows every locked look after the hold (complete at %1 ms)").arg(faded));
        }
    }

    // Evidence frames (EVOLVER_MOTION_FRAMES=1): each surface filmed in the
    // legacy presentation (motion Off, no overlays) and in Full, slowed 3x so
    // a frame grab does not hide the motion. Not part of the checks.
    if (qEnvironmentVariableIntValue("EVOLVER_MOTION_FRAMES") == 1) {
        QDir().mkpath(directory + "/frames");
        const double scale = Motion::scale();
        auto film = [&](const QString &name, const QRect &region, int ms, const std::function<void()> &act) {
            act();
            QElapsedTimer t;
            t.start();
            int i = 0;
            while (t.elapsed() < ms && i < 40) {
                shell.grab(region).save(QString("%1/frames/%2-%3.png").arg(directory, name).arg(i++, 2, 10, QChar('0')));
                QTest::qWait(15);
            }
        };
        auto area = [&](QWidget *w, int pad = 0) {
            return w ? QRect(w->mapTo(&shell, QPoint()), w->size()).adjusted(-pad, -pad, pad, pad).intersected(shell.rect()) : shell.rect();
        };
        const QRect header = area(shell.menuWidget());
        for (int pass = 0; pass < 2; ++pass) {
            const bool full = pass == 1;
            const QString tag = full ? "after" : "before";
            Motion::setMode(full ? Motion::Mode::Full : Motion::Mode::Off);
            Motion::setScale(full ? 3.0 : 1.0);
            Feedback::setOverlaysEnabled(full);
            const int span = full ? 1400 : 300;
            film(tag + "-workspace", shell.rect(), span, [&] { QTest::mouseClick(WorkspaceEvidence::barButton(shell, 1), Qt::LeftButton); });
            film(tag + "-workspace-back", header, span, [&] { QTest::mouseClick(WorkspaceEvidence::barButton(shell, 0), Qt::LeftButton); });
            QTest::qWait(full ? 800 : 100);
            chrome->setRailEnabled(true);   // critique F6: the optional rail
            film(tag + "-rail", area(chrome->rail()), span, [&] { QTest::mouseClick(chrome->selector("evolution"), Qt::LeftButton); });
            film(tag + "-rail-back", area(chrome->rail()), span, [&] { QTest::mouseClick(chrome->selector("inspector"), Qt::LeftButton); });
            const QRect drawer = QRect(0, shell.height() * 60 / 100, shell.width(), shell.height() * 40 / 100);
            film(tag + "-drawer", drawer, span, [&] { QTest::mouseClick(chrome->selector("history"), Qt::LeftButton); });
            film(tag + "-drawer-collapse", drawer, span, [&] { chrome->setDrawerCollapsed(true); });
            film(tag + "-drawer-expand", drawer, span, [&] { chrome->setDrawerCollapsed(false); });
            film(tag + "-drawer-back", drawer, span, [&] { QTest::mouseClick(chrome->selector("console"), Qt::LeftButton); });
            film(tag + "-notice", area(shell.viewport), span, [&] { shell.notify("Saved cube.fe", 0, int(Feedback::Kind::Good)); });
            QTest::qWait(full ? 600 : 100);
            film(tag + "-error", header.adjusted(0, 0, 0, 60), span, [&] { shell.dispatch("motion_route_undefined_name", "Motion verification"); });
            settle();
            if (shell.errorBanner) shell.errorBanner->dismiss();
            film(tag + "-busy", header, full ? 2600 : 900, [&] { shell.dispatch("g 400", "Motion verification"); });
            settle();
            film(tag + "-flash", shell.rect(), span, [&] { shell.dispatch("g 2", "Motion verification"); });
            settle();
            WorkspaceEvidence::userSwitch(shell, 2);
            QTest::qWait(full ? 900 : 100);
            if (auto tabs = shell.findChild<QTabBar *>("designRibbonTabs"); tabs && tabs->count() > 1) {
                const int target = tabs->currentIndex() == 0 ? 1 : 0;
                film(tag + "-ribbon", area(tabs->parentWidget(), 2), span,
                     [&] { QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(target).center()); });
            }
            WorkspaceEvidence::userSwitch(shell, 0);
            QTest::qWait(full ? 900 : 100);
        }
        Motion::setScale(scale);
        log << "NOTE evidence frames written to frames/\n";
    }

    Motion::setMode(Motion::Mode::Off);
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    engine.commandFinished = previousFinished;
    engine.stop();
    wait([&] { return engine.finished; }, 10000);
    return passed ? 0 : 1;
}
