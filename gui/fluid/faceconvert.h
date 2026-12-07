#pragma once
// D-259 (CAD import, Task 10): Convert face. Recognised reference faces,
// already placed in the design frame (SI), become design records: a Patch
// Wall, Constraint or Pinned edge per face (plan 4.5), a Plate obstacle from
// a parallel plane pair (mid-surface and thickness), or a construction plane
// or axis. Each created feature carries its FeatureLink to the reference
// face. Pure: no widget, no cache, no engine.
#include "fluiddesign.h"
#include "geometry.h"
#include <optional>
namespace Fluid {
enum class ConvertTarget { Wall, Constraint, PinnedEdge, PlateObstacle, ConstructionPlane, ConstructionAxis };
// Display names in ConvertTarget order (the Convert dialog's choices).
QStringList convertTargetNames();
std::optional<ConvertTarget> convertTarget(const QString &name);
// One recognised face in the design frame, SI. sample is a point inside the
// face (the centroid of its triangles); key is its fingerprint.
struct SourceFace {
    Face face;
    int index = -1;
    QString key;
    Vec3 sample;
    bool freeform = false;
    // The fluid lies on the side the CAD normal points to (the inner skin of
    // a thick wall). Otherwise the face bounds a fluid-volume solid and the
    // fluid lies against its normal.
    bool fluidAlongNormal = false;
};
// A Patch feature for the face in design units: canonical axis (largest
// component positive for cylinders and tori), the axis point nearest the
// origin, axis components below 1e-7 and point coordinates below 1e-7 of the
// face's size snapped to 0, a sphere's axis from its rim to the cap, and loops that are
// circles snapped onto the circle and stored as arcs. A Wall or Constraint
// is oriented with its outward side toward the fluid (fluidAlongNormal).
Feature patchFromFace(const SourceFace &, double perUnit, Role, const QString &name);
// The design with the faces converted, or nothing with the reason. name is
// the base name (repeats get _1, _2, ...); contactAngle (degrees, may be
// empty) is set for every liquid fluid on each new wall.
std::optional<FluidDesign> convertFaces(const FluidDesign &, const Id &reference, const QVector<SourceFace> &, ConvertTarget,
                                        const QString &name, const QString &contactAngle, QString *why);
}
