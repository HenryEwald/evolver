// D-258 Task 8: the control help card (Task 7) in a real window against the
// real engine. Mouse and keyboard events are sent through Qt.
//
//   1. Hover shows the name and leaves the card closed.
//   2. Holding right click shows a charging ring, then opens the card.
//   3. The card's title, id line and sections match the catalog entry.
//   4. The card lies inside the window and clear of its control.
//   5. F1 on the focused control opens the card with focus in it; Escape
//      closes it and gives focus back.
//   6. A right click on a control with an entry offers "Help on this
//      control"; a line edit keeps its standard items; the viewport menu
//      helper adds the item. A shared object name resolves per workspace.
//   7. Copy command puts the command on the clipboard (restored afterwards);
//      Ask agent and Report broken call back with the id; Open manual hands
//      over the local manual URL.
//   8. Motion Off places the card in the same turn; Full animates it.
//   9. Scales: the route runs itself again at QT_SCALE_FACTOR 1.5 and 2 and
//      reads their results. The factors are total device pixel ratios: the
//      display's own scale is divided out, or the window would outgrow the screen.
#include "engine.h"
#include "shell.h"
#include "help/controlhelp.h"
#include "help/helpcard.h"
#include "help/helpfilter.h"
#include "verifyhistory.h"
#include "motion.h"
#include "verifycapture.h"
#include "verifyclipboard.h"
#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
constexpr const char *ChildVariable = "EVOLVER_CONTROL_HELP_SCALE_CHILD";

QRect inWindow(QWidget *w)
{
    return QRect(w->mapTo(w->window(), QPoint(0, 0)), w->size());
}

QMenu *openMenu(const QString &name)
{
    for (QWidget *top : QApplication::topLevelWidgets())
        if (auto menu = qobject_cast<QMenu *>(top); menu && menu->isVisible() && menu->objectName() == name)
            return menu;
    return nullptr;
}
} // namespace

int verifyControlHelp(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    int number = 0;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << ++number << ". " << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto note = [&](const QString &text) {
        log << "     " << text << '\n';
        log.flush();
    };
    auto wait = [&](auto condition, int limit = 30000) {
        QElapsedTimer t;
        t.start();
        while (!condition() && t.elapsed() < limit) QTest::qWait(20);
        return condition();
    };
    auto finish = [&] {
        log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
        log.flush();
        return passed ? 0 : 1;
    };
    const bool child = qEnvironmentVariableIsSet(ChildVariable);

    check(wait([&] { return engine.ready && !engine.busy() && engine.haveState; }), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR");
    const qreal ratio = shell.devicePixelRatioF();
    note(QString("window %1x%2 of 1600x960").arg(shell.width()).arg(shell.height()));
    note(QString("device pixel ratio %1, QT_SCALE_FACTOR=%2").arg(ratio).arg(scale.isEmpty() ? QString("(unset)") : scale));
    check(scale.isEmpty() || qAbs(ratio - scale.toDouble() * Verify::systemScale(&shell)) < 0.01,
          "the window runs at the requested display scale");
    Help::HelpFilter *filter = shell.controlHelp;
    check(filter && filter->card() && Help::catalog().size() > 1000,
          QString("help filter installed and the catalog loaded (%1 entries)").arg(Help::catalog().size()));
    if (!filter || !filter->card()) return finish();
    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(300);
    Help::HelpCard *card = filter->card();
    const auto *runCount = Help::find("evolve.runCount");
    check(runCount && runCount->act=="set", "the Run count catalog exposes an editable value");

    // The help target: a visible button whose entry has a manual page,
    // Refine first. Copy command is checked on the Refine ribbon entry below.
    // The Mesh panel is opened when nothing visible qualifies.
    QWidget *control = nullptr;
    const Help::Entry *entry = nullptr;
    auto pick = [&] {
        for (const QString &want : {QString("refine"), QString("meshRefineWhole"), QString()})
            for (auto *b : shell.findChildren<QAbstractButton *>()) {
                if (!b->isVisible() || b->window() != &shell || card->isAncestorOf(b)) continue;
                const Help::Entry *e = filter->entryFor(b, false);
                if (e && !e->manual.isEmpty() && !e->what.isEmpty() && (want.isEmpty() || e->object == want)) {
                    control = b;
                    entry = e;
                    return;
                }
            }
    };
    int described = 0, buttons = 0;
    QStringList missing;
    for (auto *b : shell.findChildren<QAbstractButton *>())
        if (b->isVisible() && b->window() == &shell && !card->isAncestorOf(b)) {
            ++buttons;
            const Help::Entry *e = filter->entryFor(b, false);
            if (e) ++described;
            else missing << b->objectName() + (qobject_cast<QToolButton *>(b) && static_cast<QToolButton *>(b)->defaultAction()
                                                   ? "/" + static_cast<QToolButton *>(b)->defaultAction()->objectName() : QString());
        }
    note(QString("visible Evolve buttons with an entry: %1 of %2").arg(described).arg(buttons));
    note("without an entry: " + missing.join(", "));
    // FIX-016: the toolbar Step, Run and Refine buttons carry the commands they send.
    for (const auto &want : {std::pair<QString, QString>{"stepAction", "go 1"}, {"runAction", "go {count}"}, {"refineAction", "'r'"}}) {
        const Help::Entry *e = nullptr;
        auto shown = [&] {
            for (auto *b : shell.findChildren<QToolButton *>())
                if (b->isVisible() && b->window() == &shell && b->defaultAction() && b->defaultAction()->objectName() == want.first)
                    if ((e = filter->entryFor(b, false))) break;
            return e != nullptr;
        };
        // FIX-349: a small window at a high scale keeps the last buttons
        // behind the arrow of the toolbar; open it as a user does.
        QToolButton *more = nullptr;
        if (!shown())
            for (auto *bar : shell.findChildren<QToolBar *>())
                for (auto *a : bar->actions())
                    if (a->objectName() == want.first && !more) more = bar->findChild<QToolButton *>("qt_toolbar_ext_button");
        if (more && more->isVisible()) {
            more->click();
            wait(shown, 2000);
            note(want.first + " is behind the toolbar's arrow");
            more->click();
            QTest::qWait(300);
        }
        check(e && e->command == want.second, "the toolbar " + want.first + " card shows " + want.second + ": "
                                                   + (e ? e->id + " " + e->command : QString("no visible button")));
    }
    // FIX-068: a generated-id field resolves through its helpObject property.
    {
        QLineEdit probe(&shell);
        probe.setObjectName("design_theta_probeWall_probeFluid");
        probe.setProperty(Help::HelpObjectProperty, "design_theta");
        const Help::Entry *e = filter->entryFor(&probe, false);
        check(e && e->id == "design.design_theta",
              "a generated contact angle field resolves to " + (e ? e->id : QString("nothing")));
    }
    pick();
    if (!control)
        if (auto mesh = shell.findChild<QAbstractButton *>("panelSelector_mesh")) {
            mesh->click();
            QTest::qWait(400);
            pick();
        }
    check(control && entry, "a visible Evolve control resolves to an entry: "
                                + (entry ? entry->id + " on " + control->objectName() : QString("none")));
    if (!control || !entry) return finish();

    // 1. Hover.
    Motion::setMode(Motion::Mode::Off);
    const QPoint centre = control->rect().center();
    const QPoint global = control->mapToGlobal(centre);
    QEnterEvent enter(centre, control->mapTo(&shell, centre), global);
    QApplication::sendEvent(control, &enter);
    QHelpEvent tip(QEvent::ToolTip, centre, global);
    const bool tooltipHandled = QApplication::sendEvent(control, &tip);
    // The route places every window off the desktop, including Qt's tooltip.
    check(tooltipHandled && QToolTip::text() == entry->title,
          "hover sends only the control name to the native tooltip: " + QToolTip::text());
    QTest::qWait(Help::HelpFilter::HoldDuration + 150);
    check(!card->isShowing(), "hover alone leaves the details closed");

    // 2. Mouse events stay within the Qt window and leave the OS cursor alone.
    auto rightButton = [&](QEvent::Type type) {
        QMouseEvent mouse(type, centre, global, Qt::RightButton,
                          type == QEvent::MouseButtonPress ? Qt::RightButton : Qt::NoButton,
                          Qt::NoModifier);
        QApplication::sendEvent(control, &mouse);
    };
    auto rightClick = [&] {
        QContextMenuEvent click(QContextMenuEvent::Mouse, centre, global);
        QApplication::sendEvent(control, &click);
    };
    auto ring = [&] { return shell.findChild<QWidget *>("controlHelpHoldIndicator"); };
    rightButton(QEvent::MouseButtonPress);
    check(ring() && ring()->isVisible(), "right press shows the charge indicator");
    rightButton(QEvent::MouseButtonRelease);
    check(ring() && !ring()->isVisible() && !card->isShowing(),
          "early release cancels the charge");
    rightButton(QEvent::MouseButtonPress);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(control, &leave);
    check(!ring()->isVisible() && !card->isShowing(), "leaving cancels the charge");
    rightButton(QEvent::MouseButtonRelease);
    rightClick();
    check(!openMenu("controlHelpContextMenu"), "release after leaving does not open the menu");

    rightButton(QEvent::MouseButtonPress);
    const auto startRing = ring()->grab().toImage();
    QTest::qWait(300);
    check(ring()->isVisible() && !card->isShowing() && ring()->grab().toImage() != startRing,
          "the ring charges while the details stay closed");
    Verify::captureWindow(&shell, out, "card-charge");
    check(wait([&] { return card->isShowing(); }, 1500) && card->entryId() == entry->id,
          "holding opens the full details for the control");
    rightButton(QEvent::MouseButtonRelease);
    rightClick();
    check(!ring()->isVisible() && card->isShowing() && !openMenu("controlHelpContextMenu"),
          "releasing after a full hold leaves the card open without a competing menu");
    Verify::captureWindow(&shell, out, "card-hold");

    // 3. Contents.
    auto label = [&](const char *name) {
        auto l = card->findChild<QLabel *>(name);
        return l && l->isVisibleTo(card) ? l->text() : QString();
    };
    check(label("helpCardTitle") == entry->title, "title matches: " + entry->title);
    check(label("helpCardMeta").startsWith(entry->id)
              && (entry->command.isEmpty() || label("helpCardMeta").contains(entry->command)),
          "id line names the id and command: " + label("helpCardMeta"));
    check(label("helpCardText_what") == Help::HelpCard::richText(entry->what), "What it does matches the catalog");
    check(label("helpCardText_how") == Help::HelpCard::richText(entry->how), "How it works matches the catalog");
    check(label("helpCardText_when") == Help::HelpCard::richText(entry->when), "When to use matches the catalog");
    bool relatedOk = entry->related.isEmpty() == label("helpCardText_related").isEmpty();
    for (const QString &id : entry->related)
        if (const Help::Entry *r = Help::find(id)) relatedOk &= label("helpCardText_related").contains(r->title.toHtmlEscaped());
    check(relatedOk, "Related lists the related entries' titles");
    check(Help::HelpCard::richText("Sends `r` & <b>") == "Sends <code>r</code> &amp; &lt;b&gt;",
          "catalog text is escaped and backticks become code");

    // 4. Placement.
    const QRect cardRect = card->geometry(), controlRect = inWindow(control);
    note("control " + QString("%1,%2 %3x%4").arg(controlRect.x()).arg(controlRect.y()).arg(controlRect.width()).arg(controlRect.height())
         + ", card " + QString("%1,%2 %3x%4").arg(cardRect.x()).arg(cardRect.y()).arg(cardRect.width()).arg(cardRect.height()));
    check(shell.rect().contains(cardRect), "the card lies inside the window");
    check(!cardRect.intersects(controlRect), "the card does not cover its control");
    bool labelsFit = true;
    for (auto *b : card->findChildren<QPushButton *>())
        if (b->isVisibleTo(card) && b->width() < b->sizeHint().width()) {
            labelsFit = false;
            note(QString("%1 is %2 px wide, needs %3").arg(b->objectName()).arg(b->width()).arg(b->sizeHint().width()));
        }
    check(labelsFit, "every footer label fits its button");
    if (auto *body = card->findChild<QWidget *>("helpCardBody"))
        check(body->height() >= body->layout()->totalHeightForWidth(body->width()) - 1
                  && card->findChild<QWidget *>("helpCardScroll")->height() <= body->height() + 1,
              QString("the body fills the card with no gap (body %1 px)").arg(body->height()));

    // The card remains available while the pointer crosses to its contents.
    QApplication::sendEvent(control, &leave);
    QTest::qWait(400);
    check(card->isShowing(), "the opened card stays available after moving off the control");
    card->dismiss();

    // 5. F1 and Escape.
    control->setFocus(Qt::OtherFocusReason);
    QCoreApplication::postEvent(control, new QKeyEvent(QEvent::KeyPress, Qt::Key_F1, Qt::NoModifier));
    check(wait([&] { return card->isShowing(); }, 1000) && card->entryId() == entry->id, "F1 on the focused control opens its card");
    check(card->isAncestorOf(shell.focusWidget()), "the card takes keyboard focus after F1");
    if (QWidget *f = shell.focusWidget())
        QCoreApplication::postEvent(f, new QKeyEvent(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier));
    check(wait([&] { return !card->isShowing(); }, 1000), "Escape closes the card");
    check(shell.focusWidget() == control, "focus returns to the control");

    // 6. Context menu.
    rightButton(QEvent::MouseButtonPress);
    rightButton(QEvent::MouseButtonRelease);
    rightClick();
    QMenu *menu = nullptr;
    check(wait([&] { return (menu = openMenu("controlHelpContextMenu")) != nullptr; }, 1000),
          "right click on the control opens a menu");
    QAction *help = menu ? menu->findChild<QAction *>("helpOnControlAction") : nullptr;
    check(help && help->text() == "Help on this control", "the menu offers Help on this control");
    if (help) help->trigger();
    if (menu) menu->close();
    check(wait([&] { return card->isShowing(); }, 1000) && card->entryId() == entry->id, "Help on this control opens the card");
    Verify::captureWindow(&shell, out, "card-context");
    card->dismiss();
    QLineEdit *field = nullptr;
    for (auto *e : shell.findChildren<QLineEdit *>())
        if (e->isVisible() && e->window() == &shell && e->contextMenuPolicy() == Qt::DefaultContextMenu
            && !qobject_cast<QAbstractSpinBox *>(e->parentWidget()) && filter->entryFor(e, false)) { field = e; break; }
    if (field) {
        note("line edit " + field->objectName() + " in " + (field->parentWidget() ? field->parentWidget()->metaObject()->className() : "none"));
        // A menu run modally by the widget itself would block the route;
        // close any popup still open after 3 s.
        QTimer::singleShot(3000, &shell, [] { if (QWidget *p = QApplication::activePopupWidget()) p->close(); });
        const QPoint at = field->rect().center();
        QContextMenuEvent fieldClick(QContextMenuEvent::Mouse, at, field->mapToGlobal(at));
        const bool taken = QApplication::sendEvent(field, &fieldClick);
        note(QString("context event returned %1").arg(taken));
        QMenu *fieldMenu = nullptr;
        wait([&] { return (fieldMenu = openMenu("controlHelpContextMenu")) != nullptr; }, 1000);
        int standard = 0;
        if (fieldMenu) for (QAction *a : fieldMenu->actions()) if (!a->isSeparator() && a->objectName() != "helpOnControlAction") ++standard;
        check(fieldMenu && fieldMenu->findChild<QAction *>("helpOnControlAction") && standard >= 4,
              QString("a line edit (%1) keeps %2 standard items and adds the help item").arg(field->objectName()).arg(standard));
        if (fieldMenu) fieldMenu->close();
    } else {
        check(false, "a visible line edit with an entry exists in Evolve");
    }
    {
        QMenu viewportMenu;
        check(filter->addHelpItem(&viewportMenu, shell.findChild<QWidget *>("modelViewport")) != nullptr,
              "the viewport menu helper adds Help on this control");
    }
    // FIX-497, FIX-498: what the camera and the section plane send, compared
    // with History and with their entries. After a visit to Design, which must
    // not leave Section plane disabled (FIX-745).
    {
        auto *section = shell.findChild<QAction *>("actionSectionPlane");
        shell.selectWorkspace(Shell::Workspace::Design, Shell::WorkspaceReason::User);
        const bool designOff = section && !section->isEnabled();
        shell.selectWorkspace(Shell::Workspace::Evolve, Shell::WorkspaceReason::User);
        check(designOff && section->isEnabled(), "Section plane is off in Design and can be used at once back in Evolve");
        auto sent = [&](int start) {
            QStringList out;
            for (const auto &r : Verify::commandsSince(shell.historyRecords, start)) out << r.command;
            return out;
        };
        auto settle = [&] { return wait([&] { return engine.ready && !engine.busy() && !shell.viewport->navigation.animating(); }); };
        QStringList wrong;
        int moved = 0;
        for (const char *id : {"viewport.front", "viewport.isometric", "viewport.roll_left", "viewport.home"}) {
            const Help::Entry *e = Help::find(id);
            QAction *a = nullptr;
            for (auto *x : shell.findChildren<QAction *>())
                if (x->objectName() == id || x->property("navigationId").toString() == id) { a = x; break; }
            const int start = shell.historyRecords.size();
            if (a) a->trigger();
            settle();
            moved += a != nullptr;
            if (!a || !e || !sent(start).isEmpty() || !e->how.contains("Nothing is sent") || !e->command.startsWith("//")
                || e->effects != QStringList{"none"}) wrong << id + QString(": ") + sent(start).join("; ");
        }
        check(moved == 4 && wrong.isEmpty(), "camera controls send nothing and their help says so " + wrong.join(", "));
        const Help::Entry *e = Help::find("evolve.actionSectionPlane");
        QAction *plane = shell.findChild<QAction *>("actionSectionPlane"), *x = shell.findChild<QAction *>("sectionChoice0");
        note("section plane: " + (shell.viewport->sectionRefusal().isEmpty() ? QString("available") : shell.viewport->sectionRefusal()));
        int start = shell.historyRecords.size();
        if (plane) plane->trigger();
        settle();
        check(plane && plane->isChecked() && sent(start).isEmpty() && e && e->how.contains("nothing is sent and nothing is cut yet"),
              "Section plane on sends nothing yet, as its help says: " + sent(start).join("; "));
        start = shell.historyRecords.size();
        if (x) x->trigger();
        settle();
        const QString cut = sent(start).join("; ");
        check(cut.contains("clip_coeff[") && cut.endsWith("clip_view on") && e && e->how.contains("when you choose X, Y or Z"),
              "the direction starts the cut, as the help says: " + cut);
        start = shell.historyRecords.size();
        if (plane) plane->trigger();
        settle();
        check(sent(start) == QStringList{"clip_view off"} && e && e->how.contains("Turning it off sends `clip_view off`"),
              "Section plane off sends " + sent(start).join("; "));
    }

    QWidget *viewport = shell.findChild<QWidget *>("modelViewport");
    const Help::Entry *evolveView = filter->entryFor(viewport, false);
    shell.selectWorkspace(Shell::Workspace::Design);
    QTest::qWait(300);
    const Help::Entry *designView = filter->entryFor(viewport, false);
    check(evolveView && designView && evolveView->workspace == "evolve" && designView->workspace == "design",
          "modelViewport resolves per workspace: " + (evolveView ? evolveView->id : QString("none")) + ", "
              + (designView ? designView->id : QString("none")));
    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(300);

    // 7. Footer.
    QString asked, reported, opened;
    const auto askBefore = filter->onAskAgent;
    const auto reportBefore = filter->onReportBroken;
    // D-258 Task 10: Shell's Report broken opens the ledger dialog for the
    // control. The dialog is cancelled, so the user's ledger is not written.
    check(bool(reportBefore), "Shell connects Report broken");
    QString dialogTarget;
    bool dialogReady = false;
    QTimer reportPoll;
    reportPoll.setInterval(20);
    QObject::connect(&reportPoll, &QTimer::timeout, &shell, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog || dialog->objectName() != "reportBroken") return;
        auto *target = dialog->findChild<QLabel *>("reportTarget");
        auto *observed = dialog->findChild<QPlainTextEdit *>("reportObserved");
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        auto *ok = buttons ? buttons->button(QDialogButtonBox::Ok) : nullptr;
        dialogTarget = target ? target->text() : QString();
        const bool disabledEmpty = ok && !ok->isEnabled();
        if (observed) observed->setPlainText("route check");
        dialogReady = disabledEmpty && ok && ok->isEnabled() && dialog->findChild<QComboBox *>("reportKind");
        reportPoll.stop();
        dialog->reject();
    });
    if (reportBefore) {
        reportPoll.start();
        reportBefore(entry->id);
        reportPoll.stop();
    }
    check(dialogTarget == entry->id && dialogReady,
          "Report broken opens the ledger dialog for the control; Record waits for what happened: " + dialogTarget);
    filter->onAskAgent = [&](const QString &id) { asked = id; };
    filter->onReportBroken = [&](const QString &id) { reported = id; };
    filter->openUrl = [&](const QString &url) { opened = url; return true; };
    check(filter->showHelp(control, true) && card->isShowing(), "showHelp opens the card");
    auto button = [&](const char *name) { return card->findChild<QPushButton *>(name); };
    QClipboard *clipboard = QGuiApplication::clipboard();
    const QString savedClipboard = clipboard->text();
    check(button("helpCardCopy") && button("helpCardCopy")->isEnabled() == !entry->command.isEmpty(),
          "Copy command is enabled only when the entry has a command");
    const Help::Entry *refine = Help::find("evolve.ribbon.refine");
    if (refine) card->showFor(*refine, control, false);
    const QString copiedCommand = Verify::copiedText([&] { if (button("helpCardCopy")) button("helpCardCopy")->click(); });
    check(refine && !refine->command.isEmpty() && copiedCommand == refine->command,
          "Copy command puts " + (refine ? refine->command : QString()) + " on the clipboard");
    clipboard->setText(savedClipboard);
    filter->showHelp(control, true);
    check(button("helpCardAsk") && button("helpCardAsk")->isVisibleTo(card), "Ask agent is shown");
    if (button("helpCardAsk")) button("helpCardAsk")->click();
    check(asked == entry->id, "Ask agent calls back with the id: " + asked);
    // D-297 Task 18: Quick guide comes last, so the order of keyboard focus is as before.
    QStringList order;
    for (QWidget *w = button("helpCardManual"); w && card->isAncestorOf(w) && order.size() < 8; w = w->nextInFocusChain())
        if (w->objectName().startsWith("helpCard") && qobject_cast<QPushButton *>(w) && !order.contains(w->objectName())) order << w->objectName();
    check(order == QStringList({"helpCardManual", "helpCardCopy", "helpCardAsk", "helpCardReport", "helpCardGuide"}) && card->width() == 340,
          "the card keeps its width and its order of focus: " + order.join(", "));
    QString guided;
    const auto learnBefore = filter->onLearn;
    filter->onLearn = [&](const QString &id) { guided = id; };
    filter->showHelp(control, true);
    if (button("helpCardGuide")) button("helpCardGuide")->click();
    check(guided == entry->id, "Quick guide calls back with the id: " + guided);
    filter->onLearn = learnBefore;
    check(button("helpCardReport") && button("helpCardReport")->isVisibleTo(card), "Report broken is shown once connected");
    if (button("helpCardReport")) button("helpCardReport")->click();
    check(reported == entry->id, "Report broken calls back with the id: " + reported);
    if (button("helpCardManual")) button("helpCardManual")->click();
    const QUrl manual(opened);
    check(!opened.isEmpty() && manual.isLocalFile() && QFileInfo::exists(manual.toLocalFile())
              && manual.fragment() == entry->manual.section('#', 1),
          "Open manual hands over the installed page: " + opened);
    card->dismiss();
    filter->onAskAgent = askBefore;
    filter->onReportBroken = nullptr;
    filter->openUrl = nullptr;
    filter->showHelp(control, false);
    check(!button("helpCardReport")->isVisibleTo(card), "Report broken is hidden while nothing handles it");
    card->dismiss();
    filter->onReportBroken = reportBefore;
    QTest::qWait(100);

    // FIX-504: the inputs of the Sweep dialog and of the regime map, as built.
    {
        auto inputs = [&](QWidget *form, const QString &opens) {
            QStringList bare;
            int n = 0;
            for (auto *w : form ? form->findChildren<QWidget *>() : QList<QWidget *>()) {
                if (w->objectName().startsWith("qt_") || qobject_cast<QAbstractSpinBox *>(w->parentWidget()) || qobject_cast<QComboBox *>(w->parentWidget())) continue;
                const bool button = qobject_cast<QAbstractButton *>(w) && !w->objectName().isEmpty();
                if (!button && !qobject_cast<QLineEdit *>(w) && !qobject_cast<QComboBox *>(w) && !qobject_cast<QAbstractSpinBox *>(w)
                    && !qobject_cast<QListWidget *>(w)) continue;
                ++n;
                const Help::Entry *e = filter->entryFor(w, false);
                if (!e || Help::opens(*e) != opens) bare << w->objectName();
            }
            return std::pair<int, QStringList>{n, bare};
        };
        shell.selectWorkspace(Shell::Workspace::Design);
        QTest::qWait(300);
        shell.runDesignAction("design.study_sweep");
        auto *sweep = shell.findChild<QDialog *>("designSweepDialog");
        const auto a = inputs(sweep, "Sweep dialog");
        check(a.first == 11 && a.second.isEmpty(), QString("Sweep opens the dialog and each of its %1 inputs has help %2").arg(a.first).arg(a.second.join(", ")));
        if (sweep) sweep->reject();
        QTest::qWait(200);
        shell.runDesignAction("design.regime_map");
        QTest::qWait(300);
        const auto b = inputs(shell.findChild<QWidget *>("regimePanel"), "Regime map form");
        check(b.first >= 17 && b.second.isEmpty(), QString("Regime map opens the form and each of its %1 controls has help %2").arg(b.first).arg(b.second.join(", ")));
        shell.selectWorkspace(Shell::Workspace::Evolve);
        QTest::qWait(300);
    }

    // 8. Motion.
    filter->showHelp(control, false);
    auto opacity = static_cast<QGraphicsOpacityEffect *>(card->graphicsEffect());
    check(card->isVisible() && opacity && qFuzzyCompare(opacity->opacity(), 1.0) && !Motion::running(card, "helpCard"),
          "motion Off: the card is in place in the same turn");
    card->dismiss();
    check(!card->isVisible(), "motion Off: the card hides in the same turn");
    Motion::setMode(Motion::Mode::Full);
    filter->showHelp(control, false);
    check(Motion::running(card, "helpCard") != nullptr, "motion Full: the card fades in");
    check(wait([&] { return !Motion::running(card, "helpCard"); }, 2000) && opacity && qFuzzyCompare(opacity->opacity(), 1.0)
              && !card->geometry().intersects(inWindow(control)),
          "motion Full: the card settles clear of its control");
    card->dismiss();
    wait([&] { return !card->isVisible(); }, 2000);
    Motion::setMode(Motion::Mode::Off);

    // 9. Scales, as child processes of this route.
    if (!child) {
        for (const QString &factor : {QString("1.5"), QString("2")}) {
            const QString sub = out.filePath("scale-" + QString(factor).remove('.'));
            QDir(sub).removeRecursively();
            QStringList args = QCoreApplication::arguments().mid(1);
            const int at = args.indexOf("--verify-control-help");
            if (at < 0 || at + 1 >= args.size()) { check(false, "the route can restart itself at scale " + factor); continue; }
            args[at + 1] = sub;
            QProcess run;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert("QT_SCALE_FACTOR", QString::number(factor.toDouble() / Verify::systemScale(&shell), 'g', 17));
            env.insert(ChildVariable, "1");
            run.setProcessEnvironment(env);
            run.setStandardOutputFile(QDir(sub).filePath("stdout.txt"));
            run.setStandardErrorFile(QDir(sub).filePath("stderr.txt"));
            QDir().mkpath(sub);
            run.start(QCoreApplication::applicationFilePath(), args);
            // Keep this window's event loop running: a blocked parent stalled
            // the child's popup menus at 150% and 200%.
            const bool done = run.waitForStarted(20000)
                              && wait([&] { return run.state() == QProcess::NotRunning; }, 240000);
            if (!done) run.kill();
            QFile result(QDir(sub).filePath("checks.txt"));
            QString text;
            if (result.open(QIODevice::ReadOnly | QIODevice::Text)) text = QString::fromUtf8(result.readAll());
            for (const QString &line : text.split('\n'))
                if (line.startsWith("FAIL")) note("scale " + factor + ": " + line);
            check(done && run.exitCode() == 0 && text.contains("RESULT PASS"),
                  QString("scale %1: %2 checks pass in a child window").arg(factor).arg(text.count("\nPASS ") + text.startsWith("PASS ")));
        }
    }
    return finish();
}
