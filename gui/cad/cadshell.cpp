#include "cadshell.h"
#include "facespanel.h"
#include "importdialog.h"
#include "projectedges.h"
#include "refplacement.h"
#include "../shell.h"
#include "../theme.h"
#include "../fluid/sketchcontroller.h"
#include "../fluid/units.h"
#include "../viewport.h"
#include "../fluid/vecmath.h"
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMimeData>
#include <QStandardPaths>
#include <QTimer>
#include <QTreeWidget>
#include <memory>
#include <QHash>
#include <algorithm>

namespace Cad {
namespace {
struct DeviationMap { QVector<double> perVertex; double limit = 0; };
QHash<QString, DeviationMap> &deviationMaps()
{
    static QHash<QString, DeviationMap> maps;
    return maps;
}
QColor deviationColour(double value, double limit)
{
    const double t = limit > 0 ? std::clamp(value / limit, 0.0, 1.0) : 0;
    const QColor a("#0072B2"), b("#D55E00");
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t),
                            float(a.blueF() + (b.blueF() - a.blueF()) * t));
}
// Loaded caches by absolute path; a reference never reloads while shown.
QHash<QString, std::shared_ptr<RefData>> &loadedCaches()
{
    static QHash<QString, std::shared_ptr<RefData>> caches;
    return caches;
}
double designLengthSI(const Fluid::FluidDesign &d)
{
    const double s = Fluid::toSI(Fluid::Quantity::Length, Fluid::effectiveUnits(d.units).length, 1);
    return std::isfinite(s) && s > 0 ? s : 1e-3;
}
QString sourcePathForDesign(const Shell &shell, const QString &absolute)
{
    // Relative to the design file when it lies below the design's folder.
    if (shell.designPath.isEmpty())
        return absolute;
    const QDir folder = QFileInfo(shell.designPath).absoluteDir();
    const QString relative = folder.relativeFilePath(absolute);
    return relative.startsWith("..") || QDir::isAbsolutePath(relative) ? absolute : relative;
}
class DropFilter : public QObject {
public:
    DropFilter(Shell &s, QObject *parent) : QObject(parent), shell(s) {}
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove) {
            auto drag = static_cast<QDropEvent *>(event);
            if (shell.designMode && !importable(drag->mimeData()).isEmpty()) {
                drag->acceptProposedAction();
                return true;
            }
            return false;
        }
        if (event->type() == QEvent::Drop) {
            auto drop = static_cast<QDropEvent *>(event);
            const QString path = importable(drop->mimeData());
            if (!shell.designMode || path.isEmpty())
                return false;
            drop->acceptProposedAction();
            QTimer::singleShot(0, &shell, [this, path] { openImportDialog(shell, path); });
            return true;
        }
        return false;
    }
private:
    QString importable(const QMimeData *mime) const
    {
        if (!mime || !mime->hasUrls() || mime->urls().size() != 1)
            return {};
        const QString path = mime->urls().first().toLocalFile();
        return isMeshFile(path) || isCadFile(path) ? path : QString();
    }
    Shell &shell;
};
}

QString cacheFolder(const Shell &shell)
{
    if (!shell.designPath.isEmpty()) {
        const QFileInfo info(shell.designPath);
        return info.absolutePath() + "/" + info.completeBaseName() + ".refs";
    }
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/evolver-refs/" + shell.design.id;
}

QString resolveCache(const Shell &shell, const Fluid::ReferenceBody &r)
{
    const QString name = QFileInfo(r.cache).fileName();
    QStringList candidates;
    if (!shell.designPath.isEmpty()) {
        const QDir folder = QFileInfo(shell.designPath).absoluteDir();
        if (!r.cache.isEmpty())
            candidates << folder.absoluteFilePath(r.cache);
    }
    candidates << cacheFolder(shell) + "/" + name
               << QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/evolver-refs/" + shell.design.id + "/" + name;
    for (const auto &c : candidates)
        if (!name.isEmpty() && QFileInfo(c).isFile())
            return QFileInfo(c).absoluteFilePath();
    return {};
}

const RefData *referenceData(const Shell &shell, const Fluid::ReferenceBody &r)
{
    const QString path = resolveCache(shell, r);
    if (path.isEmpty())
        return nullptr;
    auto &caches = loadedCaches();
    if (auto it = caches.constFind(path); it != caches.cend())
        return it.value().get();
    QString why;
    auto data = readCache(path, &why);
    if (!data)
        return nullptr;
    return caches.insert(path, std::make_shared<RefData>(std::move(*data))).value().get();
}

bool replaceReferenceFace(Shell &shell, const Fluid::ReferenceBody &r, int face, const RefFace &fitted, QString *why)
{
    const QString path = resolveCache(shell, r);
    const RefData *current = referenceData(shell, r);
    if (!current || face < 0 || face >= current->faces.size()) {
        if (why)
            *why = "The reference cache is not loaded.";
        return false;
    }
    RefData next = *current;
    next.faces[face] = fitted;
    next.faces[face].index = face;
    if (!writeCache(path, next, why))
        return false;
    *loadedCaches()[path] = std::move(next);   // same object: the display keeps its pointer
    return true;
}

bool commitImport(Shell &shell, const RefData &data, const Fluid::ReferenceBody &placed, QString *why)
{
    Fluid::ReferenceBody r = placed;
    r.id = Authoring::newAuthorId();
    r.source.path = sourcePathForDesign(shell, placed.source.path);
    const QString folder = cacheFolder(shell);
    const QString file = r.id + ".evref";
    r.cache = shell.designPath.isEmpty() ? file : QFileInfo(folder).fileName() + "/" + file;
    // Unique display name among references.
    QStringList names;
    for (const auto &other : shell.design.references)
        names << other.name;
    for (int n = 2; names.contains(r.name); ++n)
        r.name = QFileInfo(placed.name).completeBaseName() + QString(" (%1).").arg(n) + QFileInfo(placed.name).suffix();
    // The cache is written first: a failed write changes nothing.
    if (!writeCache(folder + "/" + file, data, why))
        return false;
    loadedCaches().insert(QFileInfo(folder + "/" + file).absoluteFilePath(), std::make_shared<RefData>(data));
    auto after = shell.design;
    after.references.append(r);
    shell.applyDesignEdit(after, "Import " + QFileInfo(placed.source.path).fileName());
    return true;
}

ImportDialog *openImportDialog(Shell &shell, const QString &path)
{
    if (!shell.browser)
        shell.buildDesignWorkspace();
    auto dialog = new ImportDialog(path, designLengthSI(shell.design), &shell);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(dialog, &QDialog::accepted, &shell, [&shell, dialog] {
        QString why;
        if (!commitImport(shell, dialog->data(), dialog->body(), &why))
            shell.notify("Import failed: " + why);
    });
    dialog->show();
    return dialog;
}

bool runImportAction(Shell &shell)
{
    if (!shell.browser)
        shell.buildDesignWorkspace();
    const QString start = shell.designPath.isEmpty() ? QDir::homePath() : QFileInfo(shell.designPath).absolutePath();
    const QString path = QFileDialog::getOpenFileName(&shell, "Import CAD", start, ImportDialog::fileFilter(!cadHelperPath().isEmpty()));
    if (path.isEmpty())
        return false;
    return openImportDialog(shell, path) != nullptr;
}

void saveReferenceCaches(Shell &shell, const QString &newPath)
{
    if (shell.design.references.isEmpty())
        return;
    const QFileInfo info(newPath);
    const QString folder = info.absolutePath() + "/" + info.completeBaseName() + ".refs";
    QDir().mkpath(folder);
    for (const auto &r : shell.design.references) {
        // Look the cache up as the design was before this save named it.
        QString from;
        for (const auto &[path, data] : loadedCaches().asKeyValueRange())
            if (QFileInfo(path).fileName() == QFileInfo(r.cache).fileName())
                from = path;
        if (from.isEmpty())
            from = resolveCache(shell, r);
        const QString to = folder + "/" + QFileInfo(r.cache).fileName();
        if (from.isEmpty() || QFileInfo(from).absoluteFilePath() == QFileInfo(to).absoluteFilePath())
            continue;
        QFile::remove(to);
        if (!QFile::copy(from, to))
            shell.notify("Could not copy the reference cache " + QFileInfo(from).fileName() + " beside the design");
    }
}

void addBrowserRows(Shell &shell, QTreeWidget *tree)
{
    if (shell.design.references.isEmpty())
        return;
    auto group = new QTreeWidgetItem(tree, {"References"});
    group->setFlags(group->flags() & ~Qt::ItemIsDragEnabled);
    group->setIcon(0, Theme::icon("ev-reference"));
    for (const auto &r : shell.design.references) {
        auto item = new QTreeWidgetItem(group, {r.name});
        item->setData(0, Qt::UserRole, r.id);
        item->setData(0, Qt::UserRole + 1, "reference");
        item->setFlags(item->flags() & ~Qt::ItemIsDragEnabled);
        auto font = item->font(0);
        font.setItalic(true);
        item->setFont(0, font);
        item->setIcon(0, Theme::icon("ev-reference"));
        item->setCheckState(0, r.hidden ? Qt::Unchecked : Qt::Checked);
        const bool cached = !resolveCache(shell, r).isEmpty();
        item->setToolTip(0, r.source.path + (cached ? QString() : "\nThe reference cache is missing; re-import the file"));
        if (r.id == shell.designSelection)
            tree->setCurrentItem(item);
    }
}

bool referenceItemChanged(Shell &shell, QTreeWidgetItem *item)
{
    if (item->data(0, Qt::UserRole + 1).toString() != "reference")
        return false;
    const auto id = item->data(0, Qt::UserRole).toString();
    const bool hidden = item->checkState(0) != Qt::Checked;
    auto after = shell.design;
    for (auto &r : after.references)
        if (r.id == id)
            r.hidden = hidden;
    QTimer::singleShot(0, &shell, [&shell, after, hidden] { shell.applyDesignEdit(after, hidden ? "Hide reference" : "Show reference"); });
    return true;
}

bool referenceContextMenu(Shell &shell, QTreeWidget *tree, QTreeWidgetItem *item, const QPoint &pos)
{
    if (!item || item->data(0, Qt::UserRole + 1).toString() != "reference")
        return false;
    const auto id = item->data(0, Qt::UserRole).toString();
    const auto *r = shell.design.reference(id);
    if (!r)
        return true;
    QMenu menu;
    auto show = menu.addAction(r->hidden ? "Show" : "Hide");
    show->setObjectName("referenceShowHide");
    auto remove = menu.addAction("Remove");
    remove->setObjectName("referenceRemove");
    const auto chosen = menu.exec(tree->mapToGlobal(pos));
    auto after = shell.design;
    if (chosen == show) {
        for (auto &x : after.references)
            if (x.id == id)
                x.hidden = !x.hidden;
        shell.applyDesignEdit(after, r->hidden ? "Show reference" : "Hide reference");
    } else if (chosen == remove) {
        after.references.erase(std::remove_if(after.references.begin(), after.references.end(), [&](const auto &x) { return x.id == id; }), after.references.end());
        shell.applyDesignEdit(after, "Remove reference");
    }
    return true;
}

void appendReferenceScene(Shell &shell, Fluid::DesignScene &scene, const Fluid::FluidDesign &shown)
{
    syncFacesPanel(shell);   // D-259 Task 9: the selected reference shows its faces
    bool bounds = !scene.triangles.isEmpty() || !scene.lines.isEmpty();
    for (const auto &r : shown.references) {
        if (r.hidden)
            continue;
        const RefData *data = referenceData(shell, r);
        if (!data)
            continue;
        QString why;
        const auto place = placement(shown, r, &why);
        if (!place)
            continue;
        // Brushed metal of the mockup, lit by the viewport; the active
        // reference is coloured by face type (facespanel.h).
        const auto faceOf = triangleFaces(*data);
        const auto devMap = deviationMaps().value(r.id);
        const bool deviated = !devMap.perVertex.isEmpty() && devMap.perVertex.size() == data->mesh.v.size();
        const int stride = std::max(1, int(data->mesh.t.size() / 2000000));
        for (int i = 0; i < data->mesh.t.size(); i += stride) {
            Fluid::Vec3 c[3];
            for (int k = 0; k < 3; ++k)
                c[k] = Cad::place(*place, data->mesh.v[data->mesh.t[i][k]]);
            const Fluid::Vec3 n = Fluid::unit(Fluid::cross(c[1] - c[0], c[2] - c[0]));
            Fluid::DesignTriangle t{};
            t.feature = r.id;
            const int face = faceOf[i];
            t.face = face < 0 ? ReferenceFace : faceCode(face);
            const auto &m = data->mesh;
            const QColor metal = deviated
                ? deviationColour(std::max({devMap.perVertex[m.t[i][0]], devMap.perVertex[m.t[i][1]], devMap.perVertex[m.t[i][2]]}), devMap.limit)
                : referenceFaceColour(shell, r.id, *data, face, (m.v[m.t[i][0]] + m.v[m.t[i][1]] + m.v[m.t[i][2]]) * (1.0 / 3));
            for (int k = 0; k < 3; ++k) {
                const double v[] = {c[k].x, c[k].y, c[k].z};
                for (int j = 0; j < 3; ++j) {
                    t.p[k][j] = float(v[j]);
                    if (!bounds) {
                        scene.low[j] = scene.high[j] = v[j];
                    } else {
                        scene.low[j] = std::min(scene.low[j], v[j]);
                        scene.high[j] = std::max(scene.high[j], v[j]);
                    }
                }
                bounds = true;
            }
            t.n[0] = float(n.x);
            t.n[1] = float(n.y);
            t.n[2] = float(n.z);
            t.rgba[0] = float(metal.redF());
            t.rgba[1] = float(metal.greenF());
            t.rgba[2] = float(metal.blueF());
            t.rgba[3] = 1.f;
            scene.triangles << t;
        }
    }
}

bool projectReferenceEdges(Shell &shell, bool silhouette, QString *why)
{
    const auto refuse = [&](const QString &text) { if (why) *why = text; return false; };
    if (!shell.sketchController)
        return refuse("Edit a sketch, then project the reference edges into it.");
    const auto &frame = shell.viewport->sketchFrame;
    const double unit = shell.viewport->sketchUnit > 0 ? shell.viewport->sketchUnit : 1e-3;
    QVector<Segment> segments;
    double extent = 0;
    for (const auto &r : shell.design.references) {
        if (r.hidden)
            continue;
        const RefData *data = referenceData(shell, r);
        QString placeWhy;
        const auto place = placement(shell.design, r, &placeWhy);
        if (!data || !place)
            continue;
        TriMesh mesh = data->mesh;
        for (auto &p : mesh.v)
            p = Cad::place(*place, p);
        extent = std::max(extent, Fluid::norm(Cad::place(*place, data->report.boxMax) - Cad::place(*place, data->report.boxMin)));
        // The viewer looks at the sketch plane from its normal side.
        segments += silhouette ? silhouetteEdges(mesh, frame.n) : sharpEdges(mesh, 8);
    }
    if (segments.isEmpty())
        return refuse(silhouette ? "No visible reference has a silhouette in this plane." : "No visible reference has sharp edges.");
    const auto lines = projectSegments(segments, frame, unit, 1e-9 * std::max(extent / unit, 1.0));
    if (lines.isEmpty())
        return refuse("The reference edges project to points in this plane.");
    if (!shell.sketchController->projectPolylines(lines))
        return refuse(shell.sketchController->view().message);
    return true;
}

void installDropTarget(Shell &shell, QWidget *viewport)
{
    if (!viewport || viewport->findChild<QObject *>("cadDropFilter"))
        return;
    auto filter = new DropFilter(shell, viewport);
    filter->setObjectName("cadDropFilter");
    viewport->setAcceptDrops(true);
    viewport->installEventFilter(filter);
}
}

namespace Cad {
void setDeviationMap(Shell &shell, const Fluid::Id &reference, const QVector<double> &perVertex, double limit)
{
    if (perVertex.isEmpty())
        deviationMaps().remove(reference);
    else
        deviationMaps()[reference] = {perVertex, limit};
    shell.renderDesign();
}
}
