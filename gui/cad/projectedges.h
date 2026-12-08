#pragma once
// D-259 (CAD import, Task 16): reference edges for the sketch Project tool.
// Imported edges are the mesh edges where the two triangle normals differ by
// more than an angle, plus open and non-manifold edges. The silhouette is
// the outline seen along a view direction: edges between a triangle facing
// the viewer and one facing away, plus open edges. Both are projected
// orthogonally into a sketch plane, where coincident pieces merge, chains
// join at shared ends and collinear samples drop out.
#include "trimesh.h"
#include <QPointF>
#include <array>
namespace Cad {
using Segment = std::array<Fluid::Vec3, 2>;
QVector<Segment> sharpEdges(const TriMesh &, double angleDegrees);
QVector<Segment> silhouetteEdges(const TriMesh &, const Fluid::Vec3 &view);
// Polylines in sketch units ((p - origin) . eu / unit, ... ev); a closed
// polyline repeats its first point. Points closer than tolerance (sketch
// units) are one point; pieces that project to a point are dropped.
QVector<QVector<QPointF>> projectSegments(const QVector<Segment> &, const Fluid::PlaneFrame &, double unit, double tolerance);
}
