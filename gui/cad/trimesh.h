#pragma once
// D-259 (CAD import): the triangle mesh every reader produces, with its
// healing and inspection. Coordinates are in the file's own units until the
// import converts them to SI (refcache.h).
#include "../fluid/wallfields.h"
#include <QStringList>
#include <QVector>
#include <array>
#include <functional>
namespace Cad {
struct TriMesh {
    QVector<Fluid::Vec3> v;
    QVector<std::array<int, 3>> t;
    QVector<int> faceOf;                     // B-rep face per triangle (STEP/IGES), empty for plain meshes
};
struct MeshReport {
    int vertices = 0, triangles = 0, openEdges = 0, nonManifoldEdges = 0, flipped = 0, components = 0;
    bool watertight = false;
    Fluid::Vec3 boxMin, boxMax;
    QStringList warnings;
};
struct ReadLimits {
    qint64 maxBytes = 2LL << 30;
    int maxTriangles = 20000000;
    std::function<bool()> cancelled;          // polled while reading; true stops with "Cancelled"
};
// Welds vertices closer than weldTolerance, drops degenerate and duplicate
// triangles, and with fixOrientation makes each component's triangles agree
// across shared edges (outward for closed components). Iterative, no recursion.
MeshReport heal(TriMesh &, double weldTolerance, bool fixOrientation);
// The same report without changing the mesh; flipped counts the triangles
// the orientation repair would turn.
MeshReport inspect(const TriMesh &);
}
