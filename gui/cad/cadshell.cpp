#include "cadshell.h"
#include "../help/controlhelp.h"
#include "facespanel.h"
#include "importdialog.h"
#include "importjob.h"
#include "reimport.h"
#include "projectedges.h"
#include "refplacement.h"
#include "../shell.h"
#include "../theme.h"
#include "../fluid/sketchcontroller.h"
#include "../fluid/units.h"
#include "../viewport.h"
#include "../atomicwrite.h"
#include "../fluid/vecmath.h"
#include <functional>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QCheckBox>
#include <QDateTime>
#include <QDialog>
#include <QFileDialog>
#include <QFileSystemWatcher>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QFileInfo>
#include <QMenu>
#include <QMimeData>
#include <QStandardPaths>
#include <QTimer>
#include <QTreeWidget>
#include <memory>
#include <QHash>
#include <QSet>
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
// Keeps a loaded cache and drops those the open design does not use, so
// memory follows the design and not the session (FIX-086).
std::shared_ptr<RefData> keepLoaded(const Shell &shell, const QString &path, RefData data)
{
    QSet<QString> used{path};
    for (const auto &r : shell.design.references)
        used.insert(resolveCache(shell, r));
    auto &caches = loadedCaches();
    caches.removeIf([&](const auto &it) { return !used.contains(it.key()); });
    return caches.insert(path, std::make_shared<RefData>(std::move(data))).value();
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
    // F4 (FIX-086): the design's own <design>.refs comes first. The stored
    // relative path (the folder of the file the reference was imported under)
    // is only a fallback, so an older sibling cannot win after Save As. MCP
    // resolves through the same Cad::resolveCachePath.
    return Cad::resolveCachePath(shell.designPath, shell.design.id, r.cache);
}

const RefData *referenceData(const Shell &shell, const Fluid::ReferenceBody &r)
{
    return loadedReference(shell, r).get();
}

void forgetReplacedCaches(const QVector<ReferenceCopy> &copies)
{
    for (const auto &c : copies)
        if (c.written)
            loadedCaches().remove(c.to);
}

std::shared_ptr<const RefData> loadedReference(const Shell &shell, const Fluid::ReferenceBody &r)
{
    const QString path = resolveCache(shell, r);
    if (path.isEmpty())
        return nullptr;
    auto &caches = loadedCaches();
    if (auto it = caches.constFind(path); it != caches.cend())
        return it.value();
    QString why;
    auto data = readCache(path, &why);
    if (!data)
        return nullptr;
    return keepLoaded(shell, path, std::move(*data));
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

bool commitImport(Shell &shell, const RefData &data, const Fluid::ReferenceBody &placed, QString *why,
                  const Fluid::FluidDesign *with, const QString &what)
{
    Fluid::ReferenceBody r = placed;
    if (r.id.isEmpty())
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
    keepLoaded(shell, QFileInfo(folder + "/" + file).absoluteFilePath(), data);
    auto after = with ? *with : shell.design;
    after.references.append(r);
    shell.applyDesignEdit(after, what.isEmpty() ? "Import " + QFileInfo(placed.source.path).fileName() : what);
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

bool prepareReferenceCaches(const Shell &shell, const QString &newPath, QVector<ReferenceCopy> *copies, QStringList *notes, QString *why)
{
    copies->clear();
    if (shell.design.references.isEmpty())
        return true;
    const QFileInfo info(newPath);
    const QString folder = info.absolutePath() + "/" + info.completeBaseName() + ".refs";
    QSet<QString> targets;
    for (const auto &r : shell.design.references) {
        // F4 (FIX-086): this design's own cache, resolved from the file it was
        // last saved as; a loaded cache of another document with the same
        // file name is never a candidate.
        const QString from = resolveCache(shell, r);
        const QString to = QFileInfo(folder + "/" + QFileInfo(r.cache).fileName()).absoluteFilePath();
        if (from.isEmpty()) {
            if (notes && !QFileInfo(to).isFile())
                notes->append(r.name + " has no reference cache; it stays missing");
            continue;
        }
        if (QFileInfo(from).absoluteFilePath() == to)
            continue;
        if (targets.contains(to.toCaseFolded())) {
            if (why)
                *why = "Not saved: two references use the cache name " + QFileInfo(to).fileName() + ".";
            return false;
        }
        targets.insert(to.toCaseFolded());
        QFile in(from);
        if (!in.open(QIODevice::ReadOnly)) {
            if (why)
                *why = "Not saved: the reference cache of " + r.name + " cannot be read (" + QDir::toNativeSeparators(from) + ": " +
                       in.errorString() + "). Nothing was written.";
            return false;
        }
        const QByteArray bytes = in.readAll();
        in.close();
        QString bad;
        if (!readCache(from, &bad)) {
            if (why)
                *why = "Not saved: the reference cache of " + r.name + " is not a valid cache (" + bad + "). Nothing was written.";
            return false;
        }
        // x.fe and x.evfd in one folder share x.refs. The other design's copy
        // of this reference is not this Save's to replace.
        const QString other = info.absolutePath() + "/" + info.completeBaseName() + (info.suffix().toLower() == "fe" ? ".evfd" : ".fe");
        QFile present(to), sibling(other);
        if (present.open(QIODevice::ReadOnly) && present.readAll() != bytes && sibling.open(QIODevice::ReadOnly)
            && sibling.readAll().contains(r.id.toUtf8())) {
            if (why)
                *why = "Not saved: " + QFileInfo(other).fileName() + " in the same folder uses a different version of the reference " + r.name +
                       ". Choose another file name with Save As.";
            return false;
        }
        copies->append({r.name, from, to, bytes});
    }
    return true;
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
        const bool present = QFileInfo(sourceFile(shell, r)).isFile();
        item->setToolTip(0, r.source.path + (cached ? QString() : "\nThe reference cache is missing; re-import the file")
                                + (present ? QString() : "\nThe source file is missing; the cached tessellation is shown (Relink... in the context menu)"));
        if (!present)
            item->setText(0, r.name + " (missing)");
        if (r.id == shell.designSelection)
            tree->setCurrentItem(item);
    }
    watchReferences(shell);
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
    // D-259 Task 28: Re-import, Unlink, and Relink for a moved or missing file.
    const bool present = QFileInfo(sourceFile(shell, *r)).isFile();
    auto reimport = menu.addAction("Re-import...");
    reimport->setObjectName("referenceReimport");
    reimport->setEnabled(present);
    auto relink = menu.addAction(present ? "Relink..." : "Relink missing file...");
    relink->setObjectName("referenceRelink");
    auto unlink = menu.addAction("Unlink converted features");
    unlink->setObjectName("referenceUnlink");
    auto remove = menu.addAction("Remove");
    remove->setObjectName("referenceRemove");
    const auto chosen = menu.exec(tree->mapToGlobal(pos));
    if (chosen == reimport) {
        openReimportReview(shell, id);
        return true;
    }
    if (chosen == relink) {
        const QString path = QFileDialog::getOpenFileName(&shell, "Relink " + r->name, QFileInfo(sourceFile(shell, *r)).absolutePath());
        QString why;
        if (!path.isEmpty() && !relinkReference(shell, id, path, &why))
            shell.notify("Relink failed: " + why);
        return true;
    }
    if (chosen == unlink) {
        unlinkReferenceFeatures(shell, id);
        return true;
    }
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

// D-259 Task 28: re-import and links.
namespace {
struct SourceState { qint64 size = -1; QDateTime modified; QString sha256; };
QHash<QString, SourceState> &sourceStates()
{
    static QHash<QString, SourceState> states;
    return states;
}
// Hashes Ignore has dismissed, per reference.
QHash<QString, QString> &ignoredHashes()
{
    static QHash<QString, QString> ignored;
    return ignored;
}
// The source file's SHA-256, recomputed only when its size or time changes.
QString currentSha(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile())
        return {};
    auto &state = sourceStates()[path];
    if (state.size != info.size() || state.modified != info.lastModified() || state.sha256.isEmpty())
        state = {info.size(), info.lastModified(), fileSha256(path)};
    return state.sha256;
}
void showBanner(Shell &shell, const QStringList &changed)
{
    if (!shell.viewport)
        return;
    auto banner = shell.viewport->findChild<QFrame *>("referenceBanner");
    if (changed.isEmpty()) {
        if (banner)
            banner->hide();
        return;
    }
    if (!banner) {
        banner = new QFrame(shell.viewport);
        banner->setObjectName("referenceBanner");
        banner->setFrameShape(QFrame::StyledPanel);
        banner->setAutoFillBackground(true);
        auto line = new QHBoxLayout(banner);
        line->setContentsMargins(12, 6, 8, 6);
        auto text = new QLabel(banner);
        text->setObjectName("referenceBannerText");
        line->addWidget(text, 1);
        auto review = new QPushButton("Review", banner);
        review->setObjectName("referenceBannerReview");
        Theme::setRole(review, "primary");
        auto ignore = new QPushButton("Ignore", banner);
        ignore->setObjectName("referenceBannerIgnore");
        Theme::setRole(ignore, "command");
        line->addWidget(review);
        line->addWidget(ignore);
        QObject::connect(review, &QPushButton::clicked, &shell, [&shell, banner] {
            const QString id = banner->property("reference").toString();
            if (!id.isEmpty())
                openReimportReview(shell, id);
        });
        QObject::connect(ignore, &QPushButton::clicked, &shell, [&shell, banner] {
            for (const auto &id : banner->property("references").toStringList())
                if (const auto *r = shell.design.reference(id))
                    ignoredHashes()[id] = currentSha(sourceFile(shell, *r));
            banner->hide();
        });
    }
    QPalette palette = banner->palette();
    palette.setColor(QPalette::Window, Theme::tokens(Theme::current()).raised);
    banner->setPalette(palette);
    const auto *r = shell.design.reference(changed.first());
    int linked = 0;
    for (const auto &f : shell.design.features)
        linked += changed.contains(f.link.reference);
    QString text = (r ? QFileInfo(r->source.path).fileName() : QString("A reference")) + " changed on disk.";
    if (changed.size() > 1)
        text = QString("%1 reference files changed on disk.").arg(changed.size());
    text += QString(" %1 linked feature%2.").arg(linked).arg(linked == 1 ? "" : "s");
    banner->findChild<QLabel *>("referenceBannerText")->setText(text);
    banner->setProperty("reference", changed.first());
    banner->setProperty("references", changed);
    banner->adjustSize();
    banner->move(std::max(8, (shell.viewport->width() - banner->width()) / 2), 8);
    banner->show();
    banner->raise();
}
void checkSoon(Shell &shell)
{
    auto timer = shell.findChild<QTimer *>("referenceCheckTimer");
    if (!timer) {
        timer = new QTimer(&shell);
        timer->setObjectName("referenceCheckTimer");
        timer->setSingleShot(true);
        timer->setInterval(300);
        QObject::connect(timer, &QTimer::timeout, &shell, [&shell] { showBanner(shell, changedReferences(shell)); });
    }
    timer->start();
}
}

QString sourceFile(const Shell &shell, const Fluid::ReferenceBody &r)
{
    if (QDir::isAbsolutePath(r.source.path) || shell.designPath.isEmpty())
        return QFileInfo(r.source.path).absoluteFilePath();
    return QFileInfo(shell.designPath).absoluteDir().absoluteFilePath(r.source.path);
}

QStringList changedReferences(Shell &shell)
{
    QStringList out;
    for (const auto &r : shell.design.references) {
        const QString sha = currentSha(sourceFile(shell, r));
        if (!sha.isEmpty() && !r.source.sha256.isEmpty() && sha != r.source.sha256 && ignoredHashes().value(r.id) != sha)
            out << r.id;
    }
    return out;
}

void watchReferences(Shell &shell)
{
    auto watcher = shell.findChild<QFileSystemWatcher *>("referenceWatcher");
    if (!watcher) {
        watcher = new QFileSystemWatcher(&shell);
        watcher->setObjectName("referenceWatcher");
        QObject::connect(watcher, &QFileSystemWatcher::fileChanged, &shell, [&shell, watcher](const QString &path) {
            // Editors often replace the file; watch the new one.
            if (QFileInfo(path).isFile() && !watcher->files().contains(path))
                watcher->addPath(path);
            checkSoon(shell);
        });
    }
    QStringList wanted;
    for (const auto &r : shell.design.references) {
        const QString path = sourceFile(shell, r);
        if (QFileInfo(path).isFile())
            wanted << path;
    }
    const QStringList watched = watcher->files();
    for (const auto &path : watched)
        if (!wanted.contains(path))
            watcher->removePath(path);
    for (const auto &path : wanted)
        if (!watched.contains(path))
            watcher->addPath(path);
    checkSoon(shell);   // also covers a design just opened
}

bool relinkReference(Shell &shell, const Fluid::Id &id, const QString &path, QString *why)
{
    const auto *r = shell.design.reference(id);
    if (!r || !QFileInfo(path).isFile()) {
        if (why)
            *why = r ? "the file does not exist" : "no such reference";
        return false;
    }
    auto after = shell.design;
    for (auto &x : after.references)
        if (x.id == id)
            x.source.path = sourcePathForDesign(shell, QFileInfo(path).absoluteFilePath());
    shell.applyDesignEdit(after, "Relink " + r->name);
    return true;
}

bool unlinkReferenceFeatures(Shell &shell, const Fluid::Id &id)
{
    const auto after = unlinkReference(shell.design, id);
    if (after.serialize() == shell.design.serialize())
        return false;
    shell.applyDesignEdit(after, "Unlink converted features");
    return true;
}

QDialog *openReimportReview(Shell &shell, const Fluid::Id &id)
{
    const auto *r = shell.design.reference(id);
    const RefData *before = r ? referenceData(shell, *r) : nullptr;
    if (!r || !before) {
        shell.notify("The reference cache is missing; Re-import needs it to compare the faces.");
        return nullptr;
    }
    const QString path = sourceFile(shell, *r);
    auto dialog = new QDialog(&shell);
    dialog->setObjectName("reimportReview");
    dialog->setWindowTitle("Re-import " + QFileInfo(path).fileName());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto column = new QVBoxLayout(dialog);
    auto status = new QLabel("Reading " + QFileInfo(path).fileName() + "...", dialog);
    status->setObjectName("reimportStatus");
    status->setWordWrap(true);
    column->addWidget(status);
    auto table = new QTableWidget(0, 4, dialog);
    table->setObjectName("reimportTable");
    table->setHorizontalHeaderLabels({"", "Value", "Now", "File"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    column->addWidget(table, 1);
    auto notes = new QLabel(dialog);
    notes->setObjectName("reimportNotes");
    notes->setWordWrap(true);
    column->addWidget(notes);
    auto buttons = new QHBoxLayout;
    auto apply = new QPushButton("Apply", dialog);
    apply->setObjectName("reimportApply");
    apply->setEnabled(false);
    Theme::setRole(apply, "primary");
    auto unlink = new QPushButton("Unlink all", dialog);
    unlink->setObjectName("reimportUnlink");
    Theme::setRole(unlink, "command");
    auto cancel = new QPushButton("Cancel", dialog);
    cancel->setObjectName("reimportCancel");
    Theme::setRole(cancel, "command");
    buttons->addStretch(1);
    buttons->addWidget(apply);
    buttons->addWidget(unlink);
    buttons->addWidget(cancel);
    column->addLayout(buttons);
    QObject::connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
    QObject::connect(unlink, &QPushButton::clicked, dialog, [&shell, id, dialog] {
        unlinkReferenceFeatures(shell, id);
        dialog->accept();
    });
    auto job = new ImportJob(dialog);
    auto review = std::make_shared<ReimportReview>();
    auto fresh = std::make_shared<RefData>();
    const auto refresh = [apply, table] {
        int accepted = 0;
        for (int i = 0; i < table->rowCount(); ++i)
            if (auto box = qobject_cast<QCheckBox *>(table->cellWidget(i, 0)))
                accepted += box->isChecked();
        apply->setText(accepted ? QString("Apply %1 change%2").arg(accepted).arg(accepted == 1 ? "" : "s") : QString("Update the link"));
        apply->setEnabled(true);
    };
    // U3 step 3: the review belongs to one document and one design state. Apply refuses a
    // review made against an earlier state and shows it again against the current one.
    const QString document = shell.designPath;
    auto reviewed = std::make_shared<Fluid::FluidDesign>();
    auto show = std::make_shared<std::function<void(const RefData &)>>();
    *show = [&shell, id, path, status, table, notes, review, fresh, refresh, reviewed](const RefData &data) {
        const auto *r = shell.design.reference(id);
        const RefData *before = r ? referenceData(shell, *r) : nullptr;
        if (!r || !before) {
            status->setText("The reference was removed.");
            return;
        }
        if (sourceFile(shell, *r) != path) {
            status->setText("The reference now points to another file; close and review again.");
            return;
        }
        *fresh = data;
        *reviewed = shell.design;
        *review = reviewReimport(shell.design, *r, *before, data);
        status->setText(QString("%1 linked feature%2, %3 value%4 differ%5.")
                            .arg(review->linked).arg(review->linked == 1 ? "" : "s")
                            .arg(review->differences).arg(review->differences == 1 ? "" : "s").arg(review->differences == 1 ? "s" : ""));
        table->setRowCount(review->values.size());
        for (int i = 0; i < review->values.size(); ++i) {
            const auto &v = review->values[i];
            auto box = new QCheckBox(table);
            box->setObjectName(QString("reimportAccept_%1").arg(i));
            box->setProperty(Help::HelpObjectProperty, "reimportAccept");
            box->setChecked(v.changed && !v.kept);
            box->setEnabled(v.changed);
            box->setAccessibleName("Accept " + v.featureName + " " + v.key);
            table->setCellWidget(i, 0, box);
            QObject::connect(box, &QCheckBox::toggled, table, refresh);
            table->setItem(i, 1, new QTableWidgetItem(v.featureName + "  " + v.key));
            table->setItem(i, 2, new QTableWidgetItem(v.kept ? v.now + "  (kept)" : v.now));
            auto file = new QTableWidgetItem(v.file);
            if (v.changed) {
                auto font = file->font();
                font.setBold(true);
                file->setFont(font);
                file->setForeground(Theme::tokens(Theme::current()).warning);
            }
            table->setItem(i, 3, file);
        }
        notes->setText((review->notes + QStringList{"A value edited by hand since import is unchecked and marked kept."}).join(QChar('\n')));
        refresh();
    };
    QObject::connect(job, &ImportJob::finished, dialog, [&shell, document, status, show](const RefData &data) {
        if (shell.designPath != document) {
            status->setText("Another document is open; this re-import no longer applies.");
            return;
        }
        (*show)(data);
    });
    QObject::connect(job, &ImportJob::failed, dialog, [status](const QString &why) { status->setText("Re-import failed: " + why); });
    QObject::connect(apply, &QPushButton::clicked, dialog, [&shell, id, dialog, status, table, review, fresh, reviewed, document, show] {
        const auto *r = shell.design.reference(id);
        if (!r || shell.designPath != document) {
            status->setText("Another document is open or the reference was removed; nothing was applied.");
            return;
        }
        if (!shell.design.sameDocument(*reviewed)) {
            const RefData data = *fresh;
            (*show)(data);
            status->setText("The design changed since this review; nothing was applied. Check the values again. " + status->text());
            return;
        }
        QVector<bool> accept;
        for (int i = 0; i < table->rowCount(); ++i) {
            auto box = qobject_cast<QCheckBox *>(table->cellWidget(i, 0));
            accept << (box && box->isChecked());
        }
        // A new cache file, so Undo returns to the old one.
        const QString folder = cacheFolder(shell);
        const QString file = r->id + "-" + fresh->sha256.left(12) + ".evref";
        QString why;
        if (!QDir().mkpath(folder) || !writeCache(folder + "/" + file, *fresh, &why)) {
            shell.notify("Re-import failed: " + why);
            return;
        }
        keepLoaded(shell, QFileInfo(folder + "/" + file).absoluteFilePath(), *fresh);
        const QString cache = shell.designPath.isEmpty() ? file : QFileInfo(folder).fileName() + "/" + file;
        const QString name = QFileInfo(r->source.path).fileName();
        shell.applyDesignEdit(applyReimport(shell.design, id, *review, accept, fresh->sha256, cache), "Re-import " + name);
        if (auto banner = shell.viewport ? shell.viewport->findChild<QFrame *>("referenceBanner") : nullptr)
            banner->hide();
        dialog->accept();
    });
    QObject::connect(dialog, &QDialog::rejected, job, &ImportJob::cancel);
    const ImportJob::Request request{path, r->source.units.isEmpty() ? QString("mm") : r->source.units, "+z", 0.05, true, true};
    if (isCadFile(path))
        job->startHelper(cadHelperPath(), {}, request);
    else
        job->start(request);
    dialog->resize(640, 420);
    dialog->show();
    return dialog;
}
}
