// D-297 Task 67: Learn, the tutorial card and the maker for people who use the
// keyboard or a screen reader. Each view is walked with real Tab keys: every
// control has a name, Tab reaches it in reading order, it is scrolled into view
// and its focus can be seen without a caret. Also a 1280 x 720 window and
// reduced motion. The scale is that of the process (QT_SCALE_FACTOR).
#include "verify_learnaccess.h"

#include "engine.h"
#include "learn/index.h"
#include "learn/learnpages.h"
#include "learn/learnwindow.h"
#include "learn/link.h"
#include "learn/maker.h"
#include "learn/makerstep.h"
#include "learn/progress.h"
#include "learn/share.h"
#include "learn/stepchoices.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"
#include "tutorial/player.h"
#include "verifycapture.h"

#include <QAbstractAnimation>
#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QAbstractSpinBox>
#include <QButtonGroup>
#include <QRegularExpression>
#include <QTabBar>
#include <QAccessible>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QToolBar>
#include <QToolButton>
#include <QtTest/QTest>

namespace {
using Check = std::function<bool(bool, const QString &)>;

bool waitFor(const std::function<bool()> &done, int limit = 5000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < limit) QTest::qWait(20);
    return done();
}

QString spoken(QWidget *w)
{
    auto *a = QAccessible::queryAccessibleInterface(w);
    return a ? a->text(QAccessible::Name).simplified() : QString();
}

QString called(QWidget *w)
{
    const QString name = w->objectName().isEmpty() ? w->metaObject()->className() : w->objectName();
    const QString text = spoken(w);
    return text.isEmpty() ? name : name + " \"" + text.left(40) + "\"";
}

// A control the user works with, not a part of one.
bool isControl(QWidget *w)
{
    if (!w->isVisible() || w->focusProxy()) return false;
    if (qobject_cast<QAbstractSpinBox *>(w->parentWidget()) || qobject_cast<QComboBox *>(w->parentWidget())) return false;
    if (qobject_cast<QLineEdit *>(w->parentWidget())) return false;   // its clear button
    return w->focusPolicy() & Qt::TabFocus;
}

// Tab goes to one button of an exclusive group; the arrow keys go to the others.
bool grouped(QWidget *w)
{
    auto *b = qobject_cast<QAbstractButton *>(w);
    if (!b || !b->isCheckable()) return false;
    if (b->group() && b->group()->exclusive()) return true;
    return b->autoExclusive();
}

bool differs(QRgb a, QRgb b)
{
    return qAbs(qRed(a) - qRed(b)) + qAbs(qGreen(a) - qGreen(b)) + qAbs(qBlue(a) - qBlue(b)) >= 60;
}

// The focus of `w` can be seen: a field needs a mark on its frame, as a caret
// alone is easily lost; anything else a change larger than a caret.
bool marked(QWidget *root, QWidget *w, const QString &save)
{
    const QRect area = QRect(w->mapTo(root, QPoint()), w->size()).adjusted(-3, -3, 3, 3);
    const auto picture = [&] { return root->grab(area).toImage().convertToFormat(QImage::Format_RGB32); };
    const QImage with = picture();
    w->clearFocus();
    const QImage without = picture();
    w->setFocus(Qt::TabFocusReason);
    if (with.size() != without.size() || with.isNull()) return false;
    const bool field = qobject_cast<QLineEdit *>(w) || qobject_cast<QPlainTextEdit *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractSpinBox *>(w);
    const qreal dpr = with.devicePixelRatio();
    const int edge = qRound(6 * dpr);   // 3 px around it and 3 px inside
    QRect changed;
    int frame = 0;
    for (int y = 0; y < with.height(); ++y)
        for (int x = 0; x < with.width(); ++x)
            if (differs(with.pixel(x, y), without.pixel(x, y))) {
                changed |= QRect(x, y, 1, 1);
                frame += x < edge || y < edge || x >= with.width() - edge || y >= with.height() - edge;
            }
    const bool ok = field ? frame >= (w->width() + w->height()) * dpr
                          : changed.width() >= 8 * dpr && changed.height() >= 8 * dpr;
    if (!ok && !save.isEmpty()) with.save(save);
    return ok;
}

// Walks `root` with Tab, from its first stop until the focus leaves it or is back.
void audit(QWidget *root, const QDir &out, const Check &check, const QString &view)
{
    auto *window = root->window();
    QT_WARNING_PUSH
    QT_WARNING_DISABLE_DEPRECATED
    QApplication::setActiveWindow(window);   // inside this process only: the desktop's active window stays
    QT_WARNING_POP
    QStringList unnamed, unmarked, back, hidden, missed, cut;
    QSet<QWidget *> expected;
    for (auto *w : root->findChildren<QWidget *>()) {
        if (w->window() != window || !isControl(w)) continue;
        if (spoken(w).isEmpty()) unnamed << called(w);
        if (w->isEnabled() && !grouped(w)) expected << w;
        if (auto *b = qobject_cast<QAbstractButton *>(w); b && !b->text().isEmpty() && !b->layout() && b->width() < b->minimumSizeHint().width()) cut << called(b);
    }
    // Buttons that Tab passes by still need a name, and another way to them.
    for (auto *b : root->findChildren<QAbstractButton *>())
        if (b->isVisible() && b->window() == window && !isControl(b) && !b->objectName().startsWith("qt_") && !qobject_cast<QTabBar *>(b->parentWidget())
            && !qobject_cast<QLineEdit *>(b->parentWidget()) && spoken(b).isEmpty()) unnamed << called(b);
    QWidget *first = nullptr;
    for (auto *w = root->nextInFocusChain(); w && w != root && !first; w = w->nextInFocusChain())
        if (expected.contains(w)) first = w;
    if (!check(first, view + ": Tab has somewhere to go")) return;
    for (auto *area : root->findChildren<QAbstractScrollArea *>()) area->verticalScrollBar()->setValue(0);
    first->setFocus(Qt::TabFocusReason);
    window->setAttribute(Qt::WA_KeyboardFocusChange);
    QSet<QWidget *> seen;
    QWidget *last = nullptr;
    int stops = 0;
    while (stops < 300) {
        QCoreApplication::processEvents();
        auto *w = QApplication::focusWidget();
        if (!w || (w != root && !root->isAncestorOf(w)) || seen.contains(w)) break;
        seen << w;
        ++stops;
        const QRect r(w->mapTo(root, QPoint()), w->size());
        if (last) {
            const QRect p(last->mapTo(root, QPoint()), last->size());
            const bool above = r.bottom() <= p.top() && r.left() < p.right();
            const bool left = r.right() <= p.left() && r.top() < p.bottom() && r.bottom() > p.top();
            const bool title = w->objectName().startsWith("dock");
            if ((above || left) && !title) back << called(last) + " > " + called(w);
        }
        QRect visible = w->rect();   // what the pages around it leave of it
        for (auto *up = w; up != root && !up->isWindow(); up = up->parentWidget())
            visible &= up->parentWidget()->rect().translated(-w->mapTo(up->parentWidget(), QPoint()));
        if (visible.width() < w->width() - 1 || visible.height() < qMin(w->height() - 1, 40)) hidden << called(w);
        if (!marked(root, w, out.filePath(QString("nomark-%1-%2.png").arg(view.simplified().replace(' ', '-').remove(QRegularExpression("[^A-Za-z0-9-]")), w->objectName()))))
            unmarked << called(w);
        last = w;
        // The dock's own buttons stand above the page but come after it, as in every panel.
        for (int link = 0; link < 40 && QApplication::focusWidget() == w && (!link || qobject_cast<QLabel *>(w)); ++link)
            QTest::keyClick(w, Qt::Key_Tab);   // the links of a line are stops of their own
    }
    for (auto *w : std::as_const(expected))
        if (w->isVisible() && w->isEnabled() && !seen.contains(w)) missed << called(w);
    const auto said = [](const QStringList &faults) { return faults.isEmpty() ? QString() : ": " + faults.join("; "); };
    check(unnamed.isEmpty(), QString("%1: every control has a name%2").arg(view, said(unnamed)));
    check(missed.isEmpty(), QString("%1: Tab reaches all of it, %2 stops%3").arg(view).arg(stops).arg(said(missed)));
    check(back.isEmpty(), QString("%1: Tab follows the page%2").arg(view, said(back)));
    check(hidden.isEmpty(), QString("%1: the focus is in view%2").arg(view, said(hidden)));
    check(unmarked.isEmpty(), QString("%1: the focus shows%2").arg(view, said(unmarked)));
    check(cut.isEmpty(), QString("%1: no button is cut%2").arg(view, said(cut)));
}

bool level(QWidget *root)
{
    for (auto *scroll : root->findChildren<QScrollArea *>())
        if (scroll->isVisible() && scroll->horizontalScrollBar()->maximum() > 0) return false;
    return true;
}

// What moves in `root`, by the names of the owners; the engine's busy sign is not part of Learn.
QString running(QWidget *root)
{
    QStringList names;
    for (auto *a : root->findChildren<QAbstractAnimation *>())
        if (a->state() == QAbstractAnimation::Running && !(a->parent() && a->parent()->objectName() == "busyIndicator"))
            names << QString("%1 of %2").arg(a->metaObject()->className(), a->parent() ? a->parent()->metaObject()->className() + QString(" ") + a->parent()->objectName() : QString());
    return names.join("; ");
}

void scheme(Shell &shell, int theme)
{
    if (auto *a = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) a->trigger();
    QTest::qWait(80);
}

QString scaleOf(QWidget *w) { return QString::number(qRound(w->devicePixelRatioF() * 100)); }
}

void verifyLearnAccess(Shell &shell, Engine &engine, const QDir &out, const Check &check)
{
    check(waitFor([&] { return engine.haveState && !engine.busy(); }, 20000), "access: the engine is ready");
    shell.resize(1280, 720);
    QTest::qWait(200);
    const QString at = " at " + scaleOf(&shell) + "%";
    check(shell.width() <= 1280 && shell.height() <= 720, QString("the main window takes 1280 by 720: %1 by %2").arg(shell.width()).arg(shell.height()) + at);

    // A learner with one tutorial begun and one done, so that Home has all its parts.
    Learn::progress().resetAll();
    const auto record = [](const QString &id, int step, bool finished) {
        const auto *e = Learn::bundled().find(id);
        Learn::progress().save(id, QJsonObject{{"lesson", id}, {"content_version", e->contentVersion}, {"step", e->stepIds.value(step)},
                                               {"finished", finished}, {"saved_at", "2026-12-28T10:00:00.000Z"}});
    };
    record("evolve-first-run", 0, true);
    record("evolve-predict", 2, false);
    QList<QPair<QString, QString>> views;
    for (const auto &p : Learn::pages()) views << qMakePair(p.id, QString());
    views << qMakePair(QString("tools"), QString("evolve-predict")) << qMakePair(QString("problems"), QString("p5-elliptic-end-drop"))
          << qMakePair(QString("tools"), QString("evolve.refine"));
    shell.showLearn("home");
    auto *window = shell.learnWindow;
    for (int theme : {1, 2}) {
        scheme(shell, theme);
        for (int width : theme == 1 ? QList<int>{1280, 760} : QList<int>{1280}) {
            window->resize(width, width == 760 ? 520 : 720);
            for (const auto &v : views) {
                shell.showLearn(v.first, v.second);
                QTest::qWait(80);
                const QString view = QString("%1%2, %3 px, %4").arg(v.first, v.second.isEmpty() ? QString() : " " + v.second).arg(width).arg(theme == 1 ? "dark" : "light");
                audit(window, out, check, view);
                check(level(window), view + ": nothing scrolls sideways");
            }
            auto *search = window->findChild<QLineEdit *>("learnSearch");
            shell.showLearn("home");
            search->setText("volume");
            QTest::qWait(80);
            audit(window, out, check, QString("results, %1 px, %2").arg(width).arg(theme == 1 ? "dark" : "light"));
            search->clear();
            Verify::captureWindow(window, out, QString("access-learn-%1-%2-%3").arg(width).arg(theme == 1 ? "dark" : "light", scaleOf(window)));
        }
    }
    window->hide();
    scheme(shell, 1);

    // The card of each step, as it opens, over the 1280 x 720 window.
    auto *player = shell.tutorial;
    const auto asks = shell.confirmDiscard;
    shell.confirmDiscard = [](const QString &) { return true; };   // the parts before this one leave an edited design
    const auto card = [&] { return shell.findChild<QFrame *>("tutorialCard"); };
    for (const QString id : {"evolve-predict", "evolve-first-run", "evolve-transfer", "constraints", "fix-load", "foam", "cavity", "p5-elliptic-end-drop"}) {
        const auto *e = Learn::bundled().find(id);
        if (!check(e && player->openForAuthor(e->path) && card(), id + " opens")) continue;
        for (int i = 0; i < e->stepIds.size(); ++i) {
            if (!check(player->preview(i) && waitFor([&] { return card()->isVisible(); }), QString("%1 shows step %2").arg(id).arg(i + 1))) continue;
            QTest::qWait(250);
            check(shell.rect().contains(card()->geometry()), QString("%1 step %2: the card is inside the window").arg(id).arg(i + 1));
            audit(card(), out, check, QString("%1 step %2").arg(id).arg(i + 1));
        }
        Verify::captureWindow(&shell, out, "access-card-" + id + "-" + scaleOf(&shell));
        player->close();
    }

    // Reduced motion: the map stands in its place in the same turn, and the card does not travel.
    const QByteArray before = qgetenv("EVOLVER_TUTORIAL_REDUCE_MOTION");
    const auto *e = Learn::bundled().find("evolve-predict");
    qputenv("EVOLVER_TUTORIAL_REDUCE_MOTION", "1");
    check(Tutorial::Coach::reduceMotion(), "reduced motion is on");
    if (check(player->openForAuthor(e->path) && player->preview(0), "the tutorial opens with reduced motion")) {
        waitFor([&] { return card()->isVisible(); });
        for (int i = 1; i < 4; ++i) {
            player->preview(i);
            QCoreApplication::processEvents();
            const QString moves = running(&shell);
            check(moves.isEmpty(), QString("reduced motion: nothing moves on the way to step %1 %2").arg(i + 1).arg(moves).trimmed());
        }
        auto *open = card()->findChild<QToolButton *>("tutorialCardMap");
        auto *map = shell.findChild<QWidget *>("tutorialLessonMap");
        if (check(open && map, "the lesson map is there")) {
            open->click();
            check(map->isVisible() && map->geometry().right() < shell.width() && running(map).isEmpty(), "reduced motion: the map opens in place " + running(map));
            QTest::qWait(50);
            audit(map, out, check, "lesson map");
            open->click();
            check(!map->isVisible(), "and closes at once");
            qunsetenv("EVOLVER_TUTORIAL_REDUCE_MOTION");
            if (!Tutorial::Coach::reduceMotion()) {   // the system can ask for it too
                open->click();
                check(!running(map).isEmpty(), "with motion the map slides in, so the checks above can fail");
                open->click();
                waitFor([&] { return !map->isVisible(); });
            }
        }
        player->close();
    }
    if (before.isNull()) qunsetenv("EVOLVER_TUTORIAL_REDUCE_MOTION");
    else qputenv("EVOLVER_TUTORIAL_REDUCE_MOTION", before);
    shell.showLearn("home");
    check(running(window).isEmpty(), "the Learn window itself has no motion");
    window->hide();
    shell.confirmDiscard = asks;
    Learn::progress().resetAll();
}

void verifyMakerAccess(Shell &shell, Engine &engine, const QDir &out, const Check &check)
{
    check(waitFor([&] { return engine.haveState && !engine.busy(); }, 20000), "access: the engine is ready");
    const QSize was = shell.size();
    shell.resize(1280, 720);
    auto *maker = shell.maker();
    maker->make();
    if (auto *discard = shell.findChild<QAbstractButton *>("makerUnsavedDiscard")) discard->click();
    QTest::qWait(150);
    const QString scale = scaleOf(&shell);
    check(shell.width() <= 1280 && shell.height() <= 720, QString("the main window with the maker takes 1280 by 720: %1 by %2 at %3%").arg(shell.width()).arg(shell.height()).arg(scale));
    auto &draft = maker->draft();
    draft.setLessonField("title", "For all hands");
    draft.setLessonField("summary", "Every kind of step.");
    draft.setLessonField("objective", "Reach each field.");
    maker->chooseFile = [] { return QFileInfo("fe/cube.fe").absoluteFilePath(); };
    maker->findChild<QAbstractButton *>("makerPracticeChoose")->click();
    draft.setLessonField("skills", QJsonArray{Learn::bundled().skillIds().value(0)});
    draft.setLessonField("prerequisites", QJsonArray{Learn::bundled().entries()[0].id});
    const auto look = [&](const QString &view) {
        QTest::qWait(60);
        audit(maker, out, check, "maker " + view);
        check(level(maker), "maker " + view + ": nothing scrolls sideways");
    };
    maker->showTab("about");
    look("About");
    maker->showTab("steps");
    look("with no step");
    for (const auto &kind : Learn::kindInfos()) {
        maker->findChild<QAction *>("makerAdd_" + kind.id)->trigger();
        QTest::qWait(60);
        if (auto *more = maker->form()->findChild<QToolButton *>("makerStepAdvanced"); more && !more->isChecked()) more->click();
        look(kind.id);
        // Each type of question has a form of its own.
        auto *type = maker->form()->findChild<QComboBox *>("makerQuizType");
        for (int i = 1; type && type->isVisible() && i < type->count(); ++i) {
            type->setCurrentIndex(i);
            emit type->activated(i);
            QTest::qWait(60);
            look(kind.id + " " + type->itemText(i));
            type = maker->form()->findChild<QComboBox *>("makerQuizType");
        }
    }
    maker->showTab("check");
    look("Check");
    maker->showTab("steps");
    maker->selectStep(0);
    scheme(shell, 2);
    look("in Light");
    Verify::captureWindow(&shell, out, "access-maker-" + scale);
    scheme(shell, 1);
    if (auto *card = shell.findChild<QFrame *>("makerCard"); check(card && waitFor([&] { return card->isVisible(); }), "the step's card is on the app")) {
        check(shell.rect().contains(card->geometry()), "the maker's card is inside the window");
        audit(card, out, check, "maker's card");
    }

    // The question about unsaved changes, the bars of Record and Test, and Share.
    maker->make();
    QTest::qWait(80);
    if (auto *discard = shell.findChild<QAbstractButton *>("makerUnsavedDiscard"); check(discard && discard->isVisible(), "New asks about the changes")) {
        audit(discard->window(), out, check, "unsaved changes");
        discard->click();
    }
    QTest::qWait(80);
    draft.setLessonField("title", "Pass round");
    draft.setLessonField("summary", "One step.");
    draft.setLessonField("objective", "Look.");
    maker->findChild<QAbstractButton *>("makerPracticeChoose")->click();
    maker->showTab("steps");
    draft.addStep("read");
    draft.setField(0, "title", "Look");
    draft.setField(0, "text", "Look at the cube.");
    draft.setField(0, "target", "evolve.viewport");
    draft.setField(0, "workspace", "Evolve");
    maker->selectStep(0);
    QTest::qWait(80);
    if (auto *share = maker->findChild<QToolButton *>("makerShare"); check(share && share->isEnabled(), "Share can be pressed")) {
        share->click();
        QTest::qWait(80);
        auto *sheet = shell.findChild<QDialog *>("tutorialShare");
        if (check(sheet && sheet->isVisible(), "the Share sheet opens")) {
            audit(sheet, out, check, "Share sheet");
            sheet->reject();
        }
    }
    QTest::qWait(80);
    if (auto *record = maker->findChild<QAbstractButton *>("makerRecord"); check(record && record->isEnabled(), "Record can be pressed")) {
        record->click();
        auto *bar = [&] { waitFor([&] { auto *b = shell.findChild<QToolBar *>("makerRecordBar"); return b && b->isVisible(); }); return shell.findChild<QToolBar *>("makerRecordBar"); }();
        if (check(bar && bar->isVisible(), "the Record bar is there")) audit(bar, out, check, "Record bar");
        maker->stopRecord();
    }
    QTest::qWait(80);
    if (auto *test = maker->findChild<QAbstractButton *>("makerTest"); check(test && test->isEnabled(), "Test can be pressed")) {
        test->click();
        check(waitFor([&] { return shell.tutorial->testing() && shell.tutorial->active(); }, 20000), "the test plays");
        waitFor([&] { auto *b = shell.findChild<QToolBar *>("makerTestBar"); return b && b->isVisible(); });
        auto *bar = shell.findChild<QToolBar *>("makerTestBar");
        if (check(bar && bar->isVisible(), "the Test bar is there")) {
            audit(bar, out, check, "Test bar");
            bar->findChild<QAbstractButton *>("makerTestStop")->click();
            waitFor([&] { return !shell.tutorial->testing(); });
        }
    }
    maker->make();
    if (auto *discard = shell.findChild<QAbstractButton *>("makerUnsavedDiscard")) discard->click();
    maker->close();
    shell.resize(was);
    QTest::qWait(150);
}
