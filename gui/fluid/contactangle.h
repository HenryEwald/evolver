#pragma once
// Plan 2026-12-05 R7: second-order contact-angle estimators, ported from the
// audit script planning/fluid/validation/mesh-audit/angle_est.py and checked
// against it on the audit's plane and sphere walls (validation/2026-12-05-step-3).
// Pure geometry on a triangulated surface. Results reads it through the
// explicit listing in report.h (contactAngleCommand, parseContactAngles).
//   facet  the flat facet beside each contact edge (what fluid_report reads; O(h));
//   fit    linear meshes: least-squares quadratic fit of the free surface over
//          the two-ring of each contact vertex, through the vertex (O(h^2));
//   patch  quadratic meshes: the exact tangent of the curved six-node facet at
//          the contact edge's midpoint (O(h^2)).
// Angles are in degrees through the liquid, between the free-surface direction
// leaving the contact line and the wall direction under the liquid.
#include <QVector>
#include <array>
#include <functional>
#include <optional>

namespace Fluid {
struct AnglePoint { double x = 0, y = 0, z = 0; };
struct AngleMesh {
    QVector<AnglePoint> vertices;
    QVector<std::array<int,2>> edges;              // vertex indices
    QVector<std::array<int,3>> facets;             // edge indices, signed 1-based (+e: tail->head), a closed loop
    QVector<int> midpoints;                        // per edge: midpoint vertex (quadratic), else -1; empty when linear
    QVector<bool> edgeOnWall, vertexOnWall;        // membership of the wall's contact constraint
};
struct AngleSummary { int count = 0; double mean = 0, min = 0, max = 0; };
struct AngleEstimates { std::optional<AngleSummary> facet, fit, patch; };
// wallNormal(p): unit normal of the wall at p, pointing out of the liquid.
// interior: a point inside the liquid, used only to orient the wall direction.
AngleEstimates estimateContactAngles(const AngleMesh &mesh, const std::function<AnglePoint(const AnglePoint &)> &wallNormal,
                                     const AnglePoint &interior);
}
