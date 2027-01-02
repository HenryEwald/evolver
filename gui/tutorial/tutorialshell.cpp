// Guided tutorials: the shell side (Help > Tutorials and the player's host).
// The player reaches the window only through these callbacks; a practice
// model is opened through Shell::openModel, the same route as File > Open.
#include "criticalpanel.h"
#include "shell.h"
#include "../appsettings.h"
#include "../settings/settingsstore.h"
#include "tutorial/player.h"
#include "learn/index.h"
#include "learn/learnwindow.h"
#include "assist/chatpanel.h"
#include "tutorial/catalogview.h"
#include "tutorial/designvalue.h"
#include "actions.h"
#include "theme.h"
#include "ide/problemspanel.h"
#include "engine.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "fluid/designcommands.h"
#include "fluid/datafilepanel.h"
#include "fluid/gizmo.h"
#include "workspacebar.h"
#include "viewport.h"
#include "selection.h"
#include "snapshot.h"

#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QLineF>
#include <QMatrix4x4>
#include <QMenu>
#include <QMenuBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <algorithm>

namespace {
QByteArray documentBytes(const Fluid::FluidDesign &d) { return d.serialize() + '\0' + d.userText; }
} // namespace

std::optional<QByteArray> Shell::designBytesAt(int index) const
{
    if (index == designUndo.index()) return documentBytes(design);
    if (index < 0 || index > designUndo.count()) return std::nullopt;
    // What the command after the position began from, or what the last one left.
    // An agent's plan is one macro command that holds the edits.
    const bool last = index == designUndo.count();
    const QUndoCommand *command = designUndo.command(last ? index - 1 : index);
    while (command && command->childCount() > 0) command = command->child(last ? command->childCount() - 1 : 0);
    const auto *edit = dynamic_cast<const SetDesignCommand *>(command);
    if (!edit) return std::nullopt;
    return documentBytes(last ? edit->documentAfter() : edit->documentBefore());
}

void Shell::buildTutorials(QMenu *help)
{
    Tutorial::Player::Host host;
    host.window = this;
    host.workspace = [this] {
        const auto w = workspace();
        return QString(w == Workspace::Evolve ? "Evolve" : w == Workspace::Editor ? "Editor" : "Design");
    };
    host.selectWorkspace = [this](const QString &name) {
        const auto w = name == "Design" ? Workspace::Design : name == "Editor" ? Workspace::Editor : Workspace::Evolve;
        return selectWorkspace(w, WorkspaceReason::User);
    };
    host.modelPresent = [this] {
        return engine && engine->haveState && engine->stateValues.value("model_present").toBool(true)
               && engine->inputContext() != QLatin1String("file_name");
    };
    host.loadedModel = [this] { return loadedModelPath; };
    host.openModel = [this](const QString &path) {
        // The practice copy goes through the same route as File > Open; the
        // lesson only starts once the engine has taken the command.
        if (workspace() != Workspace::Evolve) selectWorkspace(Workspace::Evolve, WorkspaceReason::Programmatic);
        return openModel(path, "Tutorial practice");
    };
    // D-297 Task 21: a tutorial on the user's own model. Both are the
    // Checkpoints panel's own operations; `done` always comes in a later turn.
    host.modelName = [this] { return modelOriginText(); };
    host.modelInstance = [this] {
        return engine ? engine->session + ':' + QString::number(engine->stateGeneration) : QString();
    };
    using Done = std::function<void(bool, const QString &)>;
    auto later = [this](const Done &done) -> Done {
        return [this, done](bool ok, const QString &text) { QTimer::singleShot(0, this, [done, ok, text] { done(ok, text); }); };
    };
    host.saveCheckpoint = [this, later](const QString &label, const Done &done) {
        QString why;
        if (beginCheckpoint(label, false, &why)) pendingCheckpoint.done = later(done);
        else later(done)(false, why);
    };
    host.restoreCheckpoint = [this, later](const QString &manifest, const Done &done) {
        QString why;
        if (!beginRestore(manifest, &why)) later(done)(false, why);
        else if (restorePending) pendingRestore.done = later(done);
        else later(done)(restoreReport.loaded && restoreReport.withinFidelity, restoreReport.note);
    };
    // D-297 Task 22: a tutorial on the user's own design goes back through the
    // Design history. The bytes prove that the position still holds the design.
    host.markDesign = [this](Tutorial::DesignMark *mark, QString *why) {
        if (!browser) buildDesignWorkspace();
        if (!selectWorkspace(Workspace::Design, WorkspaceReason::User)) {
            *why = "the Design workspace did not open";
            return false;
        }
        if (datafilePanel) datafilePanel->flushPendingEdit();
        *mark = {designDocument, designUndo.index(), documentBytes(design)};
        designMergeStop = mark->index;
        return true;
    };
    host.designBack = [this](const Tutorial::DesignMark &mark, bool settle) {
        if (settle && datafilePanel) datafilePanel->flushPendingEdit();
        Tutorial::DesignBack back;
        if (mark.document != designDocument)
            back.why = "Another design was opened during the tutorial, so the tutorial's changes cannot be undone here.";
        else if (designBytesAt(mark.index) != mark.bytes)
            back.why = "The Design history no longer holds your design as it was before the tutorial, so its changes cannot be undone all at once.";
        back.changed = mark.document != designDocument || documentBytes(design) != mark.bytes;
        if (!back.changed) back.why.clear();
        return back;
    };
    host.undoDesignTo = [this, back = host.designBack](const Tutorial::DesignMark &mark, QString *why) {
        const auto can = back(mark, true);
        if (!can.changed) return true;
        *why = can.why;
        if (!can.why.isEmpty()) return false;
        designUndo.setIndex(mark.index);
        showDesignUndone();
        if (documentBytes(design) == mark.bytes) return true;
        *why = "The Design history is in use by a running plan. Try again when it has ended.";
        return false;
    };
    connect(&designUndo, &QUndoStack::indexChanged, this, [this] { if (tutorial) tutorial->designHistoryMoved(); });
    // Milestone 3: practice documents open in the real Editor as ordinary
    // documents; the exercise check uses the session engine's executable in a
    // disposable process (the Editor's preview route), never the session.
    host.openDocument = [this](const QString &path, QString *why) -> Ide::FeEditor * {
        buildEditorWorkspace();   // built on first use, as File > Open does for a source file
        if (!editorWorkspace || !editorWorkspace->openFile(path, why)) return nullptr;
        const int index = editorWorkspace->indexOfPath(path);
        if (index < 0) return nullptr;
        editorWorkspace->setCurrent(index);
        return editorWorkspace->editorAt(index);
    };
    host.documentOpen = [this](const QString &path) {
        return editorWorkspace && editorWorkspace->indexOfPath(path) >= 0;
    };
    host.engineExecutable = [this] { return engine ? engine->executablePath() : QString(); };
    // Milestone 4: the practice design opens through Open design (its
    // unsaved-changes prompt included) and is shown in Design.
    host.openDesign = [this](const QString &path) {
        if (!browser) buildDesignWorkspace();
        selectWorkspace(Workspace::Design, WorkspaceReason::FileOpen);
        QString why;
        const bool ok = openDesign(path, &why);
        if (!ok && !why.isEmpty()) notify(why, 8000);
        return ok;
    };
    host.designPath = [this] { return designPath; };
    // Show target: a Design panel is rendered only while shown, so showing
    // its dock also renders it (as showDesignPanel does).
    host.showControl = [this](const QString &object) { return Critical::showControl(*this, object); };
    host.revealDock = [this](QDockWidget *d) {
        d->show();
        d->raise();
        if (d == designFluidDock || d == designMeshDock || d == designStudyDock || d == designResultsDock || d == designResearchDock)
            refreshDesignPanels();
    };
    host.featureRect = [this](const QString &name) { return tutorialFeatureRect(name); };
    // Milestone 5: published state (read, never requested), the Editor's own
    // Problems list, and the local manual.
    host.publishedState = [this] { return engine && engine->haveState ? engine->stateValues : QJsonObject(); };
    host.stateRevision = [this] { return engine ? (engine->stateGeneration << 32) + engine->stateRevision : quint64(0); };
    host.problems = [this](const QString &path) {
        QStringList rows;
        const int index = editorWorkspace ? editorWorkspace->indexOfPath(path) : -1;
        if (index >= 0)
            for (const auto &p : editorWorkspace->problemsAt(index)) rows << p.message;
        return rows;
    };
    host.showProblem = [this](const QString &path, int row) {
        const int index = editorWorkspace ? editorWorkspace->indexOfPath(path) : -1;
        if (index < 0) return false;
        const auto all = editorWorkspace->problemsAt(index);
        if (row < 0 || row >= all.size()) return false;
        if (workspace() != Workspace::Editor) selectWorkspace(Workspace::Editor, WorkspaceReason::User);
        editorWorkspace->setCurrent(index);
        auto *panel = editorWorkspace->problemsPanel();
        for (QWidget *p = panel; p; p = p->parentWidget())
            if (auto *tabs = qobject_cast<QTabWidget *>(p)) { tabs->setCurrentWidget(panel); tabs->show(); break; }
        // The same row in the panel's filtered list, selected and activated as Enter would.
        const auto &shown = panel->shown();
        for (int i = 0; i < shown.size(); ++i)
            if (shown[i].message == all[row].message && shown[i].range.line == all[row].range.line) {
                if (auto *item = panel->tree()->topLevelItem(i)) panel->tree()->setCurrentItem(item);
                if (panel->activated) panel->activated(shown[i]);
                return true;
            }
        return false;
    };
    host.manualUrl = [](const QString &page) {
        ActionSpec spec;
        spec.manualFile = page.section('#', 0, 0);
        spec.manualAnchor = page.section('#', 1);
        return Actions::manualUrl(spec, Actions::documentationRoot());
    };
    // D-251: the workspace bar's lesson chip; a click toggles the lesson map.
    host.lessonChip = [this](const QString &title, int done, int total, bool visible) {
        if (!workspaceBar) return;
        if (!workspaceBar->lessonChipClicked)
            workspaceBar->lessonChipClicked = [this] {
                if (tutorial) tutorial->toggleMap();
            };
        workspaceBar->setLessonChip(title, done, total, visible);
    };
    // Format version 2: the Editor showing a document (nothing is opened) and
    // the hotspot regions of the Evolve view.
    host.editorFor = [this](const QString &path) -> Ide::FeEditor * {
        const int index = editorWorkspace && !path.isEmpty() ? editorWorkspace->indexOfPath(path) : -1;
        return index >= 0 ? editorWorkspace->editorAt(index) : nullptr;
    };
    host.regionAt = [this](const QString &target, const QPoint &windowPos) { return tutorialRegionAt(target, windowPos); };
    host.designValue = [this](const QString &path) {
        const auto value = Tutorial::studyValue(*this, path);
        return value ? value : Tutorial::designValue(design, path);
    };
    // D-259: the running pill reads the live progress the engine's
    // provisional frames carry; it requests nothing.
    host.liveProgress = [this] { return engine ? engine->liveProgress : QJsonObject(); };
    host.liveProgressFrames = [this] { return engine ? engine->liveProgressFrames : quint64(0); };
    tutorial = new Tutorial::Player(host, this);
    // D-258 Task 17: Ask agent opens the Agent dock's Chat tab for the step.
    tutorial->askAgent = [this] { Assist::askAgentAboutLesson(*this); };
    // D-297 Task 16: Learn opens at the tutorial just left, on the page it was
    // started from when that page still shows it.
    tutorial->backToLearn = [this](QString id) {
        if (id.startsWith("guide.")) id.remove(0, 6);   // Show me where: back to the control's quick guide
        if (learnWindow && learnWindow->currentId() == id) showLearn();
        else showLearn({}, id);
    };
    // D-275 Task 30: evolver-settings: links in a step open the Settings window.
    tutorial->openUrl = [this, browse = tutorial->openUrl](const QString &url) {
        return openSettingsLink(url) || openLearnLink(url) || (browse && browse(url));
    };
    // D-251: the coach card is the default presentation; Window > Tutorial
    // panel shows the lesson in the dock instead (for authors, screen-reader
    // users and anyone who prefers it). It sits with the other panel toggles.
    auto panel = new QAction("Tutorial panel", this);
    panel->setObjectName("tutorialPanelAction");
    panel->setCheckable(true);
    panel->setToolTip("Show lessons in the Tutorial panel instead of the coach card");
    panel->setChecked(appSettings().value("tutorials/presentation", "coach").toString() == "panel");
    // D-275 Task 11: the store carries tutorials/presentation; applySetting
    // hands it to the player, which still pins it for routes.
    connect(panel, &QAction::toggled, this, [this](bool on) { settingsStore->setValue("tutorials/presentation", on ? "panel" : "coach", "page"); });
    panel->setProperty("settingKey", "tutorials/presentation");
    tutorial->presentationChanged = [this, panel](const QString &mode) {
        const QSignalBlocker block(panel);
        panel->setChecked(mode == "panel");
        settingsStore->sync("tutorials/presentation", mode);
    };
    for (auto *a : menuBar()->actions())
        if (a->menu() && a->text() == "&Window") {
            a->menu()->addAction(panel);
            break;
        }

    auto menu = help->addMenu("&Tutorials");
    menu->setObjectName("tutorialMenu");
    auto learn = menu->addAction("Open Learn");
    learn->setObjectName("tutorialOpenLearn");
    Theme::themed(learn, "book-open-check");
    learn->setToolTip("All tutorials, by tool, problem and topic");
    connect(learn, &QAction::triggered, this, [this] { showLearn(); });
    menu->addSeparator();
    auto end = menu->addSeparator();
    // D-297 Task 19: every bundled tutorial has an action, which the action
    // search and the start card use. The menu holds only the Start here topic.
    // Task 68: made when first needed, so that the start does not read the
    // tutorials. Who needs one before the menu opens calls needTutorialActions().
    connect(menu, &QMenu::aboutToShow, this, [this, menu, end] {
        const auto &index = Learn::bundled();
        for (const auto &entry : index.entries()) {
            auto a = new QAction(entry.title, this);
            a->setObjectName(Learn::openActionName(entry));
            a->setToolTip(entry.summary);
            Theme::themed(a, "book-text");
            connect(a, &QAction::triggered, this, [this, path = entry.path] { openTutorial(path); });
        }
        for (const auto &topic : index.topics())
            if (topic.id == "start")
                for (const auto &id : topic.lessons)
                    if (const auto *entry = index.find(id)) menu->insertAction(end, findChild<QAction *>(Learn::openActionName(*entry)));
    }, Qt::SingleShotConnection);
    auto file = menu->addAction("Open lesson file...");
    file->setObjectName("tutorialOpenFile");
    Theme::themed(file, "file-input");
    connect(file, &QAction::triggered, this, [this] {
        const auto path = QFileDialog::getOpenFileName(this, "Open lesson", QDir::currentPath(),
                                                       "Tutorial lessons (*.json);;All files (*)");
        if (!path.isEmpty()) openTutorial(path);
    });
    // Milestone 5: author tools.
    auto author = menu->addAction("Validate and preview lesson...");
    author->setObjectName("tutorialValidatePreview");
    Theme::themed(author, "file-check-2");
    author->setToolTip("Checks a lesson file and starts it at any step with its practice fixtures");
    connect(author, &QAction::triggered, this, [this] {
        const auto path = QFileDialog::getOpenFileName(this, "Validate and preview lesson", QDir::currentPath(),
                                                       "Tutorial lessons (*.json);;All files (*)");
        if (!path.isEmpty()) openTutorialForAuthor(path);
    });
    auto catalog = menu->addAction("Author catalog");
    catalog->setObjectName("tutorialAuthorCatalog");
    Theme::themed(catalog, "library");
    catalog->setToolTip("Targets, events and checkers a lesson may use");
    connect(catalog, &QAction::triggered, this, [this] { showTutorialCatalog(); });
}

bool Shell::openTutorialForAuthor(const QString &path, QString *why)
{
    if (!tutorial) return false;
    QList<Tutorial::Diagnostic> diagnostics;
    const bool ok = tutorial->openForAuthor(path, &diagnostics);
    if (!ok && why) {
        QStringList lines;
        for (const auto &d : diagnostics) lines << d.text();
        *why = lines.join("\n");
    }
    return ok;
}

void Shell::showTutorialCatalog()
{
    if (!tutorialCatalog) tutorialCatalog = new Tutorial::CatalogView(this);
    tutorialCatalog->show();
    tutorialCatalog->raise();
    tutorialCatalog->activateWindow();
}

// Milestone 4 (plan, "Text attached to highlighted targets"): the Design view
// answers where a feature is visible. A candidate is a projected triangle
// centroid of the feature, nearest the middle of its projection first; it
// counts only when the Design pick at that pixel hits the same feature and no
// other widget covers it. The pin follows the camera, the window and every
// design edit, and withdraws when the feature is gone, hidden or occluded.
QRect Shell::tutorialFeatureRect(const QString &name)
{
    if (workspace() != Workspace::Design || !viewport || !viewport->isVisible()) return QRect();
    const Fluid::Feature *feature = nullptr;
    for (const auto &f : design.features)
        if (f.name == name && !f.suppressed) { feature = &f; break; }
    if (!feature) return QRect();
    const auto &scene = viewport->designScene();
    const QMatrix4x4 clip = viewport->projectionMatrix() * viewport->camera.modelView();
    const QSize size = viewport->size();
    // The answer changes only with the camera, the window, the scene or the design.
    struct Cache { QString name, sha; QMatrix4x4 clip; QSize size; QPoint at; qsizetype triangles = -1; QRect rect; };
    static QHash<QString, Cache> caches;   // one per pinned feature
    auto &cache = caches[name];
    const QPoint origin = viewport->mapTo(this, QPoint(0, 0));
    const QString sha = design.sha256Hex();
    if (cache.name == name && cache.sha == sha && cache.clip == clip && cache.size == size && cache.at == origin
        && cache.triangles == scene.triangles.size())
        return cache.rect;
    QVector<QPointF> candidates;
    QPointF mean;
    for (const auto &t : scene.triangles) {
        if (!(t.feature == feature->id)) continue;
        const QVector4D c = clip * QVector4D((t.p[0][0] + t.p[1][0] + t.p[2][0]) / 3, (t.p[0][1] + t.p[1][1] + t.p[2][1]) / 3,
                                             (t.p[0][2] + t.p[1][2] + t.p[2][2]) / 3, 1.f);
        if (c.w() <= 0.f) continue;
        const double z = c.z() / c.w();
        const QPointF pixel((c.x() / c.w() + 1) / 2 * size.width(), (1 - c.y() / c.w()) / 2 * size.height());
        if (z < -1 || z > 1 || !QRectF(QPointF(8, 8), QSizeF(size.width() - 16, size.height() - 16)).contains(pixel)) continue;
        candidates << pixel;
        mean += pixel;
    }
    QRect rect;
    if (!candidates.isEmpty()) {
        mean /= candidates.size();
        std::sort(candidates.begin(), candidates.end(), [&](const QPointF &a, const QPointF &b) {
            return QLineF(a, mean).length() < QLineF(b, mean).length();
        });
        // Sample evenly by distance so a hidden middle does not exhaust the tries.
        const int tries = 24;
        for (int k = 0; k < tries && k < candidates.size(); ++k) {
            const QPointF pixel = candidates[candidates.size() <= tries ? k : qsizetype(k) * (candidates.size() - 1) / (tries - 1)];
            const QPoint whole = pixel.toPoint();
            const auto pick = Fluid::pickDesign(scene, clip, size, QPointF(whole));
            if (!pick.hit || !(pick.feature == feature->id)) continue;
            const QPoint inWindow = viewport->mapTo(this, whole);
            QWidget *over = childAt(inWindow);
            if (over != viewport && !(over && viewport->isAncestorOf(over))) continue;
            rect = QRect(inWindow - QPoint(6, 6), QSize(13, 13));   // centred exactly on the picked pixel
            break;
        }
    }
    cache = Cache{name, sha, clip, size, origin, scene.triangles.size(), rect};
    return rect;
}

// Format version 2 (D-251): which hotspot region of the Evolve view a click
// at a window position hits. The view's own projection (projectPoint) and
// pick (pickAt) answer it on the current snapshot, within 6 px; nothing is
// selected and nothing is sent.
//   contact-line: an edge whose edge-type bits include CONSTRAINT_EDGE
//                 (an explicit edge, or the facet edge nearest the click),
//                 or a facet edge of valence 1 or on a boundary that is not
//                 fixed: the engine leaves CONSTRAINT_EDGE off every edge of
//                 a facet that is itself on a constraint (geomsnap.c, D-146),
//                 such as the one-sided guard on the Problem 5 free surface,
//                 and an unmeshed wall leaves the surface's rim at valence 1;
//   wall:         a fixed edge, or a constraint surface the display draws;
//   free-surface: a facet of the model (constraintNumber < 0);
//   none:         anything else.
QString Shell::tutorialRegionAt(const QString &target, const QPoint &windowPos)
{
    if (target != "evolve.viewport" || !viewport || !viewport->isVisible() || !viewport->hasSnapshot()) return "none";
    const QPoint pixel = viewport->mapFrom(this, windowPos);
    if (!viewport->rect().contains(pixel)) return "none";
    const auto &scene = viewport->snapshot();
    const QPointF at(pixel);
    constexpr double tolerance = 6;
    double nearest = tolerance + 1, nearestRegion = tolerance + 1;
    qint32 regionType = 0;
    constexpr qint32 regionEdges = EvolverDisplay::constraintEdge | EvolverDisplay::fixedEdge
                                  | EvolverDisplay::singleEdge | EvolverDisplay::boundaryEdge;
    auto segment = [&](const double a[3], const double b[3], qint32 type) {
        QPointF pa, pb;
        if (!viewport->projectPoint(a, &pa) || !viewport->projectPoint(b, &pb)) return;
        const QPointF d = pb - pa;
        const double len2 = QPointF::dotProduct(d, d);
        const double t = len2 > 0 ? qBound(0.0, QPointF::dotProduct(at - pa, d) / len2, 1.0) : 0.0;
        const double dist = QLineF(at, pa + t * d).length();
        nearest = qMin(nearest, dist);
        // Interior mesh edges have no hotspot region. They must not block
        // a nearby contact line when the learner clicks beside the rim.
        if ((type & regionEdges) && dist < nearestRegion) { nearestRegion = dist; regionType = type; }
    };
    for (const auto &e : scene.edges) segment(e.point[0], e.point[1], e.type);
    for (const auto &f : scene.facets)
        for (int i = 0; i < 3; ++i) segment(f.point[i], f.point[(i + 1) % 3], f.edgeType[i]);
    if (nearestRegion <= tolerance) {
        if (regionType & EvolverDisplay::constraintEdge) return "contact-line";
        if (regionType & EvolverDisplay::fixedEdge) return "wall";
        return "contact-line";
    }
    // A constraint surface in front of the picked facet is the wall.
    const auto pick = viewport->pickAt(pixel);
    double wallDepth = 2;
    for (const auto &f : scene.constraintFacets) {
        QPointF p[3];
        double z[3];
        bool ok = true;
        for (int i = 0; i < 3 && ok; ++i) ok = viewport->projectPoint(f.point[i], &p[i], &z[i]);
        if (!ok) continue;
        const double den = (p[1].y() - p[2].y()) * (p[0].x() - p[2].x()) + (p[2].x() - p[1].x()) * (p[0].y() - p[2].y());
        if (qFuzzyIsNull(den)) continue;
        const double l0 = ((p[1].y() - p[2].y()) * (at.x() - p[2].x()) + (p[2].x() - p[1].x()) * (at.y() - p[2].y())) / den;
        const double l1 = ((p[2].y() - p[0].y()) * (at.x() - p[2].x()) + (p[0].x() - p[2].x()) * (at.y() - p[2].y())) / den;
        const double l2 = 1 - l0 - l1;
        if (l0 < 0 || l1 < 0 || l2 < 0) continue;
        wallDepth = qMin(wallDepth, l0 * z[0] + l1 * z[1] + l2 * z[2]);
    }
    const bool facet = pick.hit && pick.type == ElementKey::Facet;
    if (wallDepth <= 1 && (!pick.hit || wallDepth < pick.depth)) return "wall";
    if (facet || (pick.hit && nearest <= tolerance)) return "free-surface";
    return "none";
}

bool Shell::openTutorial(const QString &path, QString *why)
{
    if (!tutorial) return false;
    QList<Tutorial::Diagnostic> diagnostics;
    const bool ok = tutorial->open(path, &diagnostics);
    if (!ok && why) {
        QStringList lines;
        for (const auto &d : diagnostics) lines << d.text();
        *why = lines.join("\n");
    }
    return ok;
}
