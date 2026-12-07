#pragma once
// D-259 (CAD import, Task 14): plane sections of a reference mesh. Each
// triangle that straddles the plane gives one segment between the points
// where two of its edges cross; segments are chained through the edges they
// share into closed and open curves. Vertex signs use one rule (distance
// >= 0 is above), so a vertex lying on the plane never splits a curve.
// With recognised faces, points of exact faces are moved onto the face's
// surface inside the plane. Lengths are the mesh's (SI in a RefData).
#include "refcache.h"
#include <QPointF>
namespace Cad {
struct SectionCurve {
    QVector<Fluid::Vec3> points;             // closed curves do not repeat the first point
    bool closed = false;
    QVector<int> face;                       // recognised face (or TriMesh::faceOf) per point, -1 when none
};
// Points closer than weldTolerance along a curve are merged, and an open
// chain whose ends meet within it is closed.
QVector<SectionCurve> sectionMesh(const TriMesh &, const Fluid::PlaneFrame &, double weldTolerance);
// face is the recognised face index. Points of exact faces snap onto the
// surface; with snapFitted, points of every non-freeform face do (a fitted
// face then gives its true curve, not the tessellation's chords).
QVector<SectionCurve> sectionMesh(const TriMesh &, const QVector<RefFace> &, const Fluid::PlaneFrame &, double weldTolerance,
                                  bool snapFitted = false);
// Sketch coordinates: (u, v) along the frame's eu and ev from its origin;
// a closed curve's polyline ends with its first point again.
QVector<QVector<QPointF>> toPlane(const QVector<SectionCurve> &, const Fluid::PlaneFrame &);
}
