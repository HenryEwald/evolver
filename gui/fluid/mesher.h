#pragma once
#include "geometry.h"
namespace Fluid {
struct MeshVertex { Vec3 p; QVector<int> faces; };        // owning face indices (more than one on shared edges)
struct MeshTriangle { int v[3]; int face; };              // counter-clockwise about the face's outward normal
struct SurfaceMesh { QVector<MeshVertex> vertices; QVector<MeshTriangle> triangles; };
struct MeshDiagnostics { QStringList errors, warnings; int estimatedFacets = 0; double largestLength = 0; };   // largestLength: largest h every face accepts
// Meshes the listed faces of one solid conformingly: shared boundary curves are
// sampled once with spacing <= h (SI), so neighbouring faces share vertices.
enum class FaceMesh { Standard, ConvexFan };
SurfaceMesh meshFaces(const Solid &, const QVector<int> &faces, double h, MeshDiagnostics *,
                      FaceMesh = FaceMesh::Standard);
struct InterfaceMeshCache { QMap<QString,SurfaceMesh> faces; QMap<QString,Vec3> normals; };
SurfaceMesh meshFacesCached(const Solid &, const QVector<int> &, double, MeshDiagnostics *, InterfaceMeshCache &);
}
