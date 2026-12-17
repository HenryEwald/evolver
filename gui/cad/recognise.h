#pragma once
// D-259 (CAD import, plan 4.3): splits a reference mesh into recognised
// faces. Candidate surfaces come from least-squares fits (fit.h) of every
// type on small neighbourhoods of seed triangles; each candidate claims the
// connected triangles whose vertices lie within the tolerance of it and
// whose normals agree (refit as it grows). Each round keeps the
// non-overlapping candidates, first protecting ruled cylinders whose normals
// span more than one plane can accept unless a higher-scoring sphere covers
// their triangles, then by area, a simpler surface
// winning unless the more complex one claims 10% more per step of
// complexity; what no candidate claims becomes freeform. Neighbouring faces
// on the same surface merge. B-rep faces (TriMesh::faceOf) are the regions
// when present. Loops are the faces' boundary edges chained in triangle
// orientation, outer loop first. All lengths are the mesh's (SI in a RefData).
#include "refcache.h"
#include <functional>
namespace Cad {
struct RecogniseOptions { double angleDegrees = 8; double tolerance = 5e-5; double minArea = 0; };   // SI
// progress(percent) returning false stops (an empty result).
QVector<RefFace> recognise(const TriMesh &, const RecogniseOptions &, const std::function<bool(int)> &progress = {});
// Faces of the same surface type and size (radius, minor radius, slope) within tolerance; planes match all planes.
QVector<int> sameType(const QVector<RefFace> &, int face, double tolerance);
// Faces reached across shared edges whose dihedral angle is under angleDegrees (tangent continuity).
QVector<int> tangentChain(const TriMesh &, const QVector<RefFace> &, int face, double angleDegrees);
// Plane faces on the same plane (either orientation) within tolerance; just the face for other surfaces.
QVector<int> coplanar(const QVector<RefFace> &, int face, double tolerance);
// Faces whose outward normals hit the mesh again: they face an enclosed
// cavity, so fluid there lies along the normal (unordered, possibly empty).
QVector<int> facingCavity(const TriMesh &, const QVector<RefFace> &);
// Faces whose outward normals point into an enclosed cavity (the inner skin
// of a thick wall), the largest connected group of them; every face of a
// single-skin body (nothing faces a cavity, both sides are wetted).
QVector<int> wettedSide(const TriMesh &, const QVector<RefFace> &);
// Signed distance from p to a surface and its unit normal there (planes,
// spheres, cylinders, cones and tori; Freeform gives 0 and the axis).
double surfaceDistance(const Fluid::Surface &, const Fluid::Vec3 &p);
Fluid::Vec3 surfaceNormal(const Fluid::Surface &, const Fluid::Vec3 &p);
// "type|parameters|area" rounded so a refit after re-import gives the same bytes.
QByteArray fingerprint(const RefFace &);
// The same faces after scaling every length by factor (units change).
void scaleFaces(QVector<RefFace> &, double factor);
}
