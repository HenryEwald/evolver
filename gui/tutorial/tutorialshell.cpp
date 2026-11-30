// Guided tutorials: the shell side (Help > Tutorials and the player's host).
// The player reaches the window only through these callbacks; a practice
// model is opened through Shell::openModel, the same route as File > Open.
#include "shell.h"
#include "tutorial/player.h"
#include "engine.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "fluid/gizmo.h"

#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QLineF>
#include <QMatrix4x4>
#include <QMenu>
#include <QStatusBar>
#include <algorithm>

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
        if (!ok && !why.isEmpty()) statusBar()->showMessage(why, 8000);
        return ok;
    };
    host.designPath = [this] { return designPath; };
    // Show target: a Design panel is rendered only while shown, so showing
    // its dock also renders it (as showDesignPanel does).
    host.revealDock = [this](QDockWidget *d) {
        d->show();
        d->raise();
        if (d == designFluidDock || d == designMeshDock || d == designStudyDock || d == designResultsDock || d == designResearchDock)
            renderDesignPanels();
    };
    host.featureRect = [this](const QString &name) { return tutorialFeatureRect(name); };
    tutorial = new Tutorial::Player(host, this);

    auto menu = help->addMenu("&Tutorials");
    menu->setObjectName("tutorialMenu");
    const QStringList bundled = {":/tutorials/evolve-first-run.json", ":/tutorials/design-tour.json",
                                  ":/tutorials/editor-first-datafile.json", ":/tutorials/tube-first-step.json"};
    for (const auto &path : bundled) {
        const auto lesson = Tutorial::load(path, nullptr);
        auto a = menu->addAction(lesson.valid() ? lesson.title : QFileInfo(path).completeBaseName());
        a->setObjectName("tutorialOpen." + QFileInfo(path).completeBaseName());
        if (!lesson.summary.isEmpty()) a->setToolTip(lesson.summary);
        connect(a, &QAction::triggered, this, [this, path] { openTutorial(path); });
    }
    menu->addSeparator();
    auto file = menu->addAction("Open lesson file...");
    file->setObjectName("tutorialOpenFile");
    connect(file, &QAction::triggered, this, [this] {
        const auto path = QFileDialog::getOpenFileName(this, "Open lesson", QDir::currentPath(),
                                                       "Tutorial lessons (*.json);;All files (*)");
        if (!path.isEmpty()) openTutorial(path);
    });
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
