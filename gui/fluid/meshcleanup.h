#pragma once
// SE-FIT C2 (planning/gui/SE-FIT-PLAN.md): trial cleanup of short edges and poor
// triangles. This file only reads one engine listing, chooses eligible edges and
// judges a trial. The engine measures and changes the mesh; the case that saves
// checkpoints and restores them is in gui/mcp/meshcleanup.cpp.
//
// Metric, declared before any change and counted over the free facets of C1:
// free edges shorter than a length, and free triangles whose smallest angle is
// below a limit. A trial is kept only if the total falls, neither count rises
// and the smallest angle does not get smaller.
//
// Protected elements are never operated on, and a trial that changes one is
// rejected: fixed, on an equality or global constraint, on a parametric boundary,
// or touching a one-sided constraint. Edges without exactly two facets are
// not eligible either.
#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QVector>
#include <cmath>
#include <optional>

namespace Fluid {
enum class CleanupOp { Collapse = 0, Swap = 1 };
struct CleanupRule {
    double shortEdge = NAN;             // model length; NaN: not part of the metric
    double poorAngle = NAN;             // degrees; NaN: not part of the metric
    bool collapse = true, swap = true;  // approved operations
    double volumeTolerance = 1e-3;      // relative, fixed volumes and fixed quantities
    double constraintTolerance = 1e-8;  // value of the constraint function
    QString problem() const;            // empty when valid
};
struct CleanConstraint { int number = 0; bool nonnegative = false, nonpositive = false, global = false; };
struct CleanModel { QString freeFacet; QVector<CleanConstraint> constraints; QVector<int> boundaries; QStringList fixedQuantities; QString invalidate; };   // invalidate: see convergenceReset()
struct CleanMesh {
    struct Vertex { qint64 id = 0; double p[3] = {0, 0, 0}; bool fixed = false; QVector<int> on, hits, boundaries; bool isProtected = false, touches = false; };
    struct Edge { qint64 id = 0, v[2] = {0, 0}; double length = 0; bool isProtected = false; };
    struct Facet { qint64 id = 0, v[3] = {0, 0, 0}, e[3] = {0, 0, 0}, front = 0, back = 0; double area = 0; bool free = false; };
    struct Body { qint64 id = 0; double volume = 0, target = 0; bool fixed = false; double offset = 0; };   // offset: volconst
    struct Quantity { QString name; double value = 0, target = 0; };
    double energy = 0, violation = 0;   // largest constraint violation
    QVector<Vertex> vertices; QVector<Edge> edges; QVector<Facet> facets; QVector<Body> bodies; QVector<Quantity> quantities;
};
struct CleanupMetric {
    int shortEdges = 0, poorTriangles = 0;
    double shortestEdge = NAN, minAngle = NAN;   // degrees
    int total() const { return shortEdges + poorTriangles; }
};
// SE-FIT C3: assignments, each after "; ", that withdraw a convergence flag or
// counter left by an earlier solve. Only variables the engine already has are
// named; empty when there are none. Every mesh change sends them with it.
QString convergenceReset(const QJsonObject &state);
// Fails for models whose cleanup is not supported or not fully published.
std::optional<CleanModel> cleanModel(const QJsonObject &state, QString *why);
// Recalculates, then lists the whole mesh in engine order.
QString cleanListCommand(const CleanModel &);
std::optional<CleanMesh> parseCleanMesh(const QString &text, const CleanModel &, QString *why);
CleanupMetric cleanupMetric(const CleanMesh &, const CleanupRule &);
// Indexes into edges. No two chosen edges share a neighbouring vertex.
QVector<int> cleanupCandidates(const CleanMesh &, const CleanupRule &, CleanupOp, const QSet<int> &rejected, int limit);
QString cleanupCommand(const CleanMesh &, CleanupOp, const QVector<int> &edges);
// Largest relative error of fixed volumes, fixed quantities and, against the
// first mesh, the volumes of other bodies.
double cleanVolumeError(const CleanMesh &, const CleanMesh &first);
// After a verified restore: gives the first mesh's bodies their new numbers, so
// the volume baseline follows each body.
void followBodies(CleanMesh &first, const CleanMesh &saved, const CleanMesh &restored);
// Empty when within tolerance.
QString cleanToleranceProblem(const CleanMesh &, const CleanMesh &first, const CleanupRule &);
struct CleanupVerdict { bool accepted = false; QString cause, reason; };
CleanupVerdict judgeCleanup(const CleanMesh &before, const CleanMesh &after, const CleanMesh &first, const CleanupRule &);
// The engine declined the operation: the same mesh, protected state and volumes,
// still within tolerance.
bool unchangedMesh(const CleanMesh &before, const CleanMesh &after, const CleanMesh &first, const CleanupRule &);
bool identicalMesh(const CleanMesh &, const CleanMesh &);
// Compares a reloaded checkpoint with the listing taken when it was saved. A
// reload renumbers elements but keeps their order; recomputed values can differ in the last digits.
QString restoreProblem(const CleanMesh &saved, const CleanMesh &restored);
QJsonObject cleanupMetricJson(const CleanMesh &, const CleanMesh &first, const CleanupRule &);
}
