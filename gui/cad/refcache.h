#pragma once
// D-259 (CAD import): a reference body's recognised data and its cache
// file, <design>.refs/<id>.evref: CBOR {"format":"evolver-ref","version":1}
// with the mesh, faces (surface in SI, loops, residual, area, exact,
// fingerprint), the report, the units and the source SHA-256. Written by
// the GUI for meshes and by evolver-cadimport for STEP and IGES.
#include "trimesh.h"
#include "../fluid/geometry.h"
#include <QByteArray>
#include <QStringList>
#include <optional>
namespace Cad {
struct RefFace {
    int index = 0;
    Fluid::Surface surface;                  // SI; type Plane, Cylinder, Cone, Sphere, Torus or Freeform
    QVector<Fluid::Loop> loops;              // SI, outer loop first
    QVector<int> triangles;
    double residual = 0, area = 0;           // m, m^2
    bool exact = false;                      // from a B-rep surface (residual 0)
    bool freeform = false;
    QByteArray fingerprint;
};
struct RefData {
    TriMesh mesh;                            // SI, file frame
    QVector<RefFace> faces;
    MeshReport report;
    QString units, format, sha256;           // units: the file or chosen unit
};
constexpr int RefCacheVersion = 1;
QByteArray encodeCache(const RefData &);
std::optional<RefData> decodeCache(const QByteArray &, QString *error);
bool writeCache(const QString &path, const RefData &, QString *error);
std::optional<RefData> readCache(const QString &path, QString *error);
// F4 (FIX-086): the one place a reference cache is looked up, for the
// desktop and MCP. In order: the design's own <design>.refs folder, the
// stored path relative to the design file, then the unsaved-design store
// <temp>/evolver-refs/<design id>. designPath is empty for an unsaved design.
QStringList cacheCandidates(const QString &designPath, const QString &designId, const QString &cache);
// The first candidate that exists, absolute; empty when none does.
QString resolveCachePath(const QString &designPath, const QString &designId, const QString &cache);
// One cache a Save copies into <design>.refs (prepareReferenceCaches).
// commitReferenceCaches records what it replaced for the rollback.
struct ReferenceCopy {
    QString name, from, to;
    QByteArray bytes, previous = {};
    bool existed = false, written = false;
};
// Replaces each destination atomically and reads it back. All or nothing: the
// first failure stops, puts back what was replaced, removes what was created
// and names the cache in `why`.
bool commitReferenceCaches(QVector<ReferenceCopy> &, QString *why);
// Undoes a completed commit, for a Save whose design file could not be written.
bool rollbackReferenceCaches(QVector<ReferenceCopy> &, QString *why);
// Metres per unit for m, cm, mm, um, in and ft; 0 when unknown.
double metresPerUnit(const QString &units);
}
Q_DECLARE_METATYPE(Cad::RefData)
