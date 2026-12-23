#pragma once
// SE-FIT C1 (planning/gui/SE-FIT-PLAN.md): a mesh resolution rule for the free
// surface, evaluated after relaxation. The engine is the numerical authority:
// one command relaxes the current mesh, then lists lengths and counts from the
// same final state. Nothing here refines the mesh.
//
// Free selection: every facet that is not fixed, not on a parametric boundary
// and not on an equality constraint (a meshed wall). A facet that only carries
// a one-sided or global constraint is free. The free edges are the edges of
// free facets and the free vertices are their end points, contact lines and
// fixed rims included, because they bound the free surface.
//
// The resolution rule is a goal (maximum free-edge length or minimum free
// vertex count). The facet cap is a budget over all facets, never a goal.
#include <QJsonObject>
#include <QString>
#include <cmath>
#include <optional>

namespace Fluid {
enum class MeshRule { MaxFreeEdge, MinFreeVertices };
struct MeshTarget {
    MeshRule rule = MeshRule::MaxFreeEdge;
    double maxEdge = NAN;        // model length
    int minVertices = 0;
    int facetCap = 0;            // all engine facets
    QString problem() const;     // empty when valid
};
struct MeshMeasure {
    int facets = 0, freeFacets = 0, freeEdges = 0, freeVertices = 0;
    double maxEdge = NAN; QString maxEdgeText, longestEdge;   // engine decimal and edge id
    double energyChange = NAN, tolerance = NAN; int steps = 0;
    bool stopped = false;        // the relaxation was interrupted
};
enum class Pass { Unknown, No, Yes };
struct MeshVerdict {
    Pass energy = Pass::Unknown, resolution = Pass::Unknown, withinCap = Pass::Unknown;
    bool capBlocksRefinement = false;   // the target is missed and one more refinement exceeds the cap
    QString outcome;                    // "complete", "incomplete" or "unknown"
    QString cause;                      // "", "facet_cap", "resolution", "energy", "stopped", "empty_selection"
    QString reason;                     // one or two sentences
};
// The numbers of the equality constraints in a published state, for the free
// selection. Fails when the published list is incomplete.
std::optional<QString> meshWallCondition(const QJsonObject &state, QString *why);
// Relax with single steps until |energy change| <= tolerance or the limit, then
// list the free selection. One block, so both tests see the same final state.
// `more` adds statements that read that same state.
QString meshTargetCommand(const QString &wallCondition, double tolerance, int maxSteps, const QString &more = {});
// The listing alone, for a caller that ran its own relaxation loop with the
// same gui_converge_* variables. Statements without the surrounding braces.
QString meshMeasureCommand(const QString &wallCondition, double tolerance);
std::optional<MeshMeasure> parseMeshMeasure(const QString &text, QString *why);
MeshVerdict judgeMesh(const MeshTarget &, const MeshMeasure &);
// Actual, requested and cap as separate fields; lengths in model units.
QJsonObject meshTargetJson(const MeshTarget &, const MeshMeasure &, const MeshVerdict &);
}
