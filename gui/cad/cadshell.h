#pragma once
// D-259 (CAD import): the Design workspace side of reference bodies: the
// Import CAD action and drop target, the cache beside the design, the
// Browser rows (italic, Show/Hide, Remove) and the reference display.
// Every document change goes through Shell::applyDesignEdit (one Undo step).
#include "refcache.h"
#include "../fluid/designscene.h"
#include <QByteArray>
#include <QPoint>
#include <QStringList>
#include <QVector>
#include <memory>
class Shell;
class QTreeWidget;
class QTreeWidgetItem;
class QWidget;
class QDialog;
namespace Cad {
class ImportDialog;
struct RefFace;
// Design > Insert > Import CAD: a file dialog, then the Import dialog.
bool runImportAction(Shell &);
// The Import dialog for one file, non-modal; OK commits "Import <file>".
// Routes drive this directly. Null when the shell refuses (no design).
ImportDialog *openImportDialog(Shell &, const QString &path);
// Fit as...: replaces one recognised face in the reference's cache (file and
// memory). The cache is derived data, not the design: no Undo step.
bool replaceReferenceFace(Shell &, const Fluid::ReferenceBody &, int face, const RefFace &, QString *why);
// Adds the reference to the design in one Undo step and writes its cache.
// With `with`, that design is committed with the reference in the same step
// (SE-FIT D2: walls that link to it), under the Undo text `what`; the body's
// id, when set, is kept.
bool commitImport(Shell &, const RefData &, const Fluid::ReferenceBody &, QString *why,
                  const Fluid::FluidDesign *with = nullptr, const QString &what = {});
// The folder caches live in: <design>.refs beside a saved design, a
// per-design temporary folder before the first save.
QString cacheFolder(const Shell &);
// The cache file of a reference, or "" when none is found.
QString resolveCache(const Shell &, const Fluid::ReferenceBody &);
// The loaded cache of a reference (kept in memory by cache path).
// Only the caches the open design uses stay loaded: loading another drops the
// rest. Use the pointer at once; hold loadedReference to keep the data.
const RefData *referenceData(const Shell &, const Fluid::ReferenceBody &);
std::shared_ptr<const RefData> loadedReference(const Shell &, const Fluid::ReferenceBody &);
// Drops the loaded data of caches a Save replaced, so they are read again.
void forgetReplacedCaches(const QVector<ReferenceCopy> &);
// F4 (FIX-086): the reference caches a Save or Save As copies into
// <newPath>.refs. prepareReferenceCaches resolves each cache from the design
// as it is now (its own file, never a same-named cache of another document),
// reads and checks it; call it before shell.designPath changes. Refuses a
// target cache that a design with the other suffix (x.fe beside x.evfd) uses
// with different bytes. Nothing is
// written. `notes` lists references that have no cache (they stay missing).
bool prepareReferenceCaches(const Shell &, const QString &newPath, QVector<ReferenceCopy> *, QStringList *notes, QString *why);
// Browser rows under "References" (only when the design has references).
void addBrowserRows(Shell &, QTreeWidget *);
// Browser check box and context menu; true when the item was a reference.
bool referenceItemChanged(Shell &, QTreeWidgetItem *);
bool referenceContextMenu(Shell &, QTreeWidget *, QTreeWidgetItem *, const QPoint &);
// Appends the visible references as metal-shaded display triangles
// (feature = reference id, face -3); never part of evaluate().
void appendReferenceScene(Shell &, Fluid::DesignScene &, const Fluid::FluidDesign &shown);
// Accepts dropped STL, OBJ, PLY (and STEP and IGES) files on the viewport.
void installDropTarget(Shell &, QWidget *viewport);
// D-259 Task 16: the sketch being edited gains the visible references'
// sharp edges (more than 8 degrees between normals, plus open edges) or
// their silhouette along the sketch normal, as fixed projected geometry in
// one Undo step.
bool projectReferenceEdges(Shell &, bool silhouette, QString *why);
// D-259 Task 23: Inspect > Deviation colours the reference by each vertex's
// distance from its converted wall, blue at 0 to vermillion at the limit and
// beyond, until cleared (empty perVertex).
void setDeviationMap(Shell &, const Fluid::Id &reference, const QVector<double> &perVertex, double limit);
// D-259 Task 28: re-import and links. The absolute path of a reference's
// source file (relative paths are beside the saved design).
QString sourceFile(const Shell &, const Fluid::ReferenceBody &);
// References whose source exists and hashes differently from the import,
// excluding hashes dismissed with Ignore.
QStringList changedReferences(Shell &);
// Watches the source files (QFileSystemWatcher) and checks the hashes after
// a change and when a design opens; shows or hides the viewport banner.
void watchReferences(Shell &);
// The Re-import review for one reference: reads the file off the GUI thread,
// lists each linked value (Now, File; kept when edited since import) with a
// check box, and applies the accepted ones in one Undo step.
QDialog *openReimportReview(Shell &, const Fluid::Id &);
// Points the reference at another file (one Undo step); the banner follows.
bool relinkReference(Shell &, const Fluid::Id &, const QString &path, QString *why);
// Every converted feature of the reference made plain (one Undo step).
bool unlinkReferenceFeatures(Shell &, const Fluid::Id &);
constexpr int ReferenceFace = -3;
}
