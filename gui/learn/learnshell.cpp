// D-297 Task 12: the main window's side of Learn: the menu item, the button,
// evolver-learn: links and the one window.
#include "actions.h"
#include "assist/chatpanel.h"
#include "automation.h"
#include "engine.h"
#include "feedback.h"
#include "learn/makerstage.h"
#include "learn/index.h"
#include "learn/learnpages.h"
#include "learn/learnresults.h"
#include "learn/learnwindow.h"
#include "learn/link.h"
#include "learn/maker.h"
#include "learn/picker.h"
#include "learn/recordstage.h"
#include "learn/share.h"
#include "fluid/gizmo.h"
#include "help/helpfilter.h"
#include "ide/editorworkspace.h"
#include "viewport.h"
#include "shell.h"
#include "theme.h"
#include "tutorial/designvalue.h"
#include "tutorial/player.h"
#include "help/controlhelp.h"
#include "help/controllocator.h"
#include "tutorial/coach.h"

#include <QAction>
#include <QFileDialog>
#include <QMenu>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>

// The Design shape at a screen position, as a step names it (feature:NAME).
static bool designShapeAt(Shell &shell, const QPoint &global, QString *name, QRect *outline)
{
    auto view = shell.viewport;
    if (shell.workspace() != Shell::Workspace::Design || !view || !view->isVisible()) return false;
    const auto &scene = view->designScene();
    const QMatrix4x4 clip = view->projectionMatrix() * view->camera.modelView();
    const QSize size = view->size();
    const auto pick = Fluid::pickDesign(scene, clip, size, QPointF(view->mapFromGlobal(global)));
    if (!pick.hit) return false;
    const Fluid::Feature *feature = nullptr;
    for (const auto &f : shell.design.features) if (f.id == pick.feature) feature = &f;
    if (!feature || feature->name.isEmpty() || feature->name != feature->name.trimmed()) return false;
    // A tutorial takes the first shape of a name.
    for (const auto &f : shell.design.features) {
        if (f.name != feature->name || f.suppressed) continue;
        if (&f != feature) return false;
        break;
    }
    QRectF box;
    for (const auto &t : scene.triangles) {
        if (!(t.feature == feature->id)) continue;
        for (const auto &p : t.p) {
            const QVector4D c = clip * QVector4D(p[0], p[1], p[2], 1.f);
            if (c.w() <= 0.f) continue;
            const QPointF at((c.x() / c.w() + 1) / 2 * size.width(), (1 - c.y() / c.w()) / 2 * size.height());
            if (box.isNull()) box = QRectF(at, QSizeF(1, 1));
            box = box.united(QRectF(at, QSizeF(1, 1)));
        }
    }
    const QRect shown = box.toAlignedRect().intersected(view->rect());
    *name = feature->name;
    *outline = QRect(view->mapToGlobal(shown.topLeft()), shown.size());
    return !shown.isEmpty();
}

void Shell::buildLearn(QMenu *help)
{
    auto open = help->addAction("&Learn");
    open->setObjectName("learnOpen");
    open->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_G));
    open->setShortcutContext(Qt::ApplicationShortcut);
    open->setToolTip("Tutorials and help for every tool");
    Theme::themed(open, "graduation-cap");
    connect(open, &QAction::triggered, this, [this] { showLearn(); });
    Learn::Share::of(*this);   // takes a dropped .evtutorial file from now on
    // After a crash the draft is named once; My tutorials offers it.
    QTimer::singleShot(2000, this, [this] {
        if (tutorial && !Learn::Autosave(tutorial->practiceRoot).left().isEmpty())
            statusBar()->showMessage("An unsaved tutorial draft was kept. Open Learn, then My tutorials.", 15000);
    });
}

QToolButton *Shell::createLearnButton()
{
    auto button = new QToolButton;
    button->setObjectName("learnButton");
    button->setAutoRaise(true);
    button->setText("Learn");
    button->setAccessibleName("Learn (Ctrl+Alt+G)");
    button->setToolTip("Tutorials and help for every tool (Ctrl+Alt+G)");
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Theme::themed(button, "graduation-cap");
    connect(button, &QToolButton::clicked, this, [this] { showLearn(); });
    return button;
}

bool Learn::startTutorial(Shell &shell, const Entry &entry, bool resume, const QString &runsOn, QString *why)
{
    const QString path = entry.path;   // closing may drop the page's entry
    if (shell.learnWindow) shell.learnWindow->hide();   // it would cover the coach card
    // When the start is refused, the first panel stays, with the reason.
    std::optional<Tutorial::RunOn> on;
    if (!runsOn.isEmpty()) on = runsOn == "own" ? Tutorial::RunOn::Own : Tutorial::RunOn::Practice;
    return shell.openTutorial(path, why) && shell.tutorial->start(resume, 0, on);
}

void Shell::showLearn(const QString &page, const QString &id)
{
    if (!learnWindow) {
        learnWindow = new Learn::LearnWindow(this);
        learnWindow->startLesson = [this](const Learn::Entry &entry, bool resume, const QString &runsOn) {
            Learn::startTutorial(*this, entry, resume, runsOn);
        };
        learnWindow->showWhere = [this](const Help::Entry &control) {
            const auto &running = tutorial->session();
            const QString left = tutorial->active() && !tutorial->guiding() && running.state() != Tutorial::Session::State::Finished
                                     ? running.lesson().title : QString();
            learnWindow->hide();   // it would cover the control
            tutorial->showWhere(control);
            if (!left.isEmpty()) statusBar()->showMessage("Closed the tutorial \"" + left + "\". Learn can resume it.", 8000);
        };
        auto mine = learnWindow->mine();
        mine->folder = [this] { return tutorial ? tutorial->practiceRoot + "/library" : QString(); };
        mine->agentAttached = [this] { return automation && !automation->client().isEmpty(); };
        mine->askAgent = [this] {
            learnWindow->hide();   // it would cover the Agent dock
            Assist::askAgentAbout(*this, QString());
        };
        // The maker (Task 39). Learn would cover it, so it steps aside.
        const auto library = [this] { return Learn::Library(tutorial->practiceRoot + "/library"); };
        const auto inMaker = [this](auto run) { learnWindow->hide(); run(*maker()); };
        mine->make = [inMaker] { inMaker([](Learn::MakerDock &m) { m.make(); }); };
        mine->edit = [inMaker](const Learn::Entry &e) { inMaker([&](Learn::MakerDock &m) { m.edit(e.path); }); };
        mine->importFile = [this] { Learn::Share::of(*this).import(); };
        mine->share = [this](const Learn::Entry &e) { Learn::Share::of(*this).share(e); };
        mine->remove = [this](const Learn::Entry &e) { Learn::Share::of(*this).remove(e); };
        learnWindow->setAcceptDrops(true);
        mine->unfinished = [library] { return library().unfinished(); };
        mine->kept = [this] { return Learn::Autosave(tutorial->practiceRoot).left(); };
        mine->recover = [inMaker](const QString &file) { inMaker([&](Learn::MakerDock &m) { m.recover(file); }); };
        mine->discardKept = [this](const QString &file) {
            if (!askDiscard("This draft was kept when the program stopped, and it is saved nowhere else.")) return;
            Learn::Autosave::discard(file);
            learnWindow->refreshPages();
        };
        learnWindow->copyLesson = [inMaker](const Learn::Entry &e) { inMaker([&](Learn::MakerDock &m) { m.copy(e.path); }); };
        auto results = learnWindow->results();
        results->agentAttached = mine->agentAttached;
        results->askAgent = [this](const QString &text) {
            learnWindow->hide();
            Assist::askAgentAbout(*this, QString(), text);
        };
        results->loadManual(Actions::documentationRoot());
    }
    learnWindow->open(page, id);
}

void Shell::keepMakerColumn()
{
    if (!makerDock || makerDock->isHidden() || makerDock->isFloating() || dockWidgetArea(makerDock) != Qt::RightDockWidgetArea) return;
    const int width = makerDock->width();
    addDockWidget(Qt::RightDockWidgetArea, makerDock, Qt::Horizontal);
    resizeDocks({makerDock}, {width}, Qt::Horizontal);
}

Learn::AdviceApp Shell::adviceApp()
{
    Learn::AdviceApp app;
    app.found = [this](const QString &target) {
        if (const QString id = Tutorial::controlTarget(target); !id.isEmpty()) return Help::locate(this, QString(), id).widget != nullptr;
        const auto *info = Tutorial::findTarget(target);
        QWidget *hidden = nullptr;
        return !info || !info->dock.isEmpty() || Tutorial::Coach::namedTarget(this, info->objectName, false, &hidden) || hidden
            || findChild<QAction *>(info->objectName);   // a toolbar or menu command has no named widget
    };
    if (tutorial) app.published = [this](const QString &path) { return tutorial->publishedValues()(path); };
    return app;
}

Learn::MakerDock *Shell::maker()
{
    if (!makerDock) {
        makerDock = new Learn::MakerDock(tutorial->practiceRoot, this);
        Learn::Picker::Host pick;
        pick.window = this;
        pick.help = controlHelp;
        pick.editor = [this]() -> Ide::FeEditor * {
            return editorWorkspace && workspace() == Workspace::Editor ? editorWorkspace->currentEditor() : nullptr;
        };
        pick.shapeAt = [this](const QPoint &global, QString *name, QRect *outline) { return designShapeAt(*this, global, name, outline); };
        makerDock->picker = new Learn::Picker(pick, makerDock);
        makerDock->picker->leaveOut = makerDock;
        makerDock->published = [this] { return engine && engine->haveState ? engine->stateValues : QJsonObject(); };
        makerDock->app = adviceApp();
        makerDock->goals.designPaths = [this] { return Tutorial::designPaths(design) + Tutorial::studyPaths(*this); };
        makerDock->goals.designValue = [this](const QString &path) {
            const auto value = Tutorial::studyValue(*this, path);
            return value ? value : Tutorial::designValue(design, path);
        };
        auto &desk = makerDock->desk;
        const auto at = [this](const QString &path) { return editorWorkspace ? editorWorkspace->indexOfPath(path) : -1; };
        desk.folder = tutorial->practiceRoot + "/making";
        desk.open = [this, at](const QString &path, QString *why) -> Ide::FeEditor * {
            selectWorkspace(Workspace::Editor, WorkspaceReason::User);   // it is built on first use
            if (!editorWorkspace || !editorWorkspace->openFile(path, why)) return nullptr;
            editorWorkspace->setCurrent(at(path));
            return editorWorkspace->currentEditor();
        };
        desk.shown = [this, at](const QString &path) { return at(path) < 0 ? nullptr : editorWorkspace->editorAt(at(path)); };
        desk.save = [this, at](const QString &path) { if (at(path) >= 0) editorWorkspace->save(at(path)); };
        desk.problems = [this, at](const QString &path) {
            QStringList errors;
            if (at(path) >= 0)
                for (const auto &p : editorWorkspace->problemsAt(at(path))) if (p.severity == Ide::LintError) errors << p.message;
            return errors;
        };
        desk.engineExecutable = [this] { return engine ? engine->executablePath() : QString(); };
        desk.chooseFile = [this] {
            return makerDock->chooseFile ? makerDock->chooseFile() : QFileDialog::getOpenFileName(makerDock, "Choose a datafile", {}, "Datafiles (*.fe)");
        };
        new Learn::MakerStage(*this, *makerDock);
        recordStage = new Learn::RecordStage(*this, *makerDock);
        // Ctrl+Alt+T without a tutorial: to the maker, or to Stop while it records.
        tutorial->focusOther = [this] {
            if (!makerDock->isVisible()) return false;
            if (!makerDock->recording()) return makerDock->takeFocus(), true;
            auto stop = findChild<QWidget *>("makerRecordStop");
            if (stop) stop->setFocus(Qt::ShortcutFocusReason);
            return stop != nullptr;
        };
        makerDock->share = [this] { Learn::Share::of(*this).share(makerDock->draft()); };
        makerDock->saved = [this] { if (learnWindow && learnWindow->isVisible()) learnWindow->refreshPages(); };
        // A column of its own, so that the Inspector or Properties stays in view.
        addDockWidget(Qt::RightDockWidgetArea, makerDock, Qt::Horizontal);
        makerDock->hide();
    }
    return makerDock;
}

void Shell::makerCommandFinished(const QString &outcome)
{
    if (recordStage) recordStage->commandFinished(outcome);
    if (makerDock && outcome == "ok") makerDock->commandDone(makerCommand);
    makerCommand.clear();
}

std::function<void()> Shell::fixGuide(const QString &source, const QString &text)
{
    const auto *found = Learn::fixFor(fixGuides ? *fixGuides : Learn::bundled(), source, text);
    if (!found) return {};
    return [this, entry = *found] {
        showLearn("fix");
        learnWindow->showEntry(entry);
    };
}

void Shell::offerWarningGuide(const QString &code, const QString &text)
{
    if (offeredWarnings.contains(code)) return;   // a run repeats it at every step
    const auto guide = fixGuide("engine-warning", text);
    if (!guide) return;
    offeredWarnings.insert(code);
    notify(text, 4000, int(Feedback::Kind::Warning), "Fix guide", guide);
}

bool Shell::openLearnLink(const QString &url)
{
    if (!url.startsWith("evolver-learn:", Qt::CaseInsensitive)) return false;
    const auto link = Learn::parseLink(url);
    // The scheme is ours alone: an unknown target never reaches the desktop.
    if (link.valid()) showLearn(link.page, link.id());
    else statusBar()->showMessage("Nothing in Learn matches " + url, 4000);
    return true;
}
