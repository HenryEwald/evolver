#pragma once
// D-259 (CAD import, Task 9): face selection helpers and type colours of the
// Faces panel, free of the shell so unit tests can reach them.
#include "refcache.h"
#include <QColor>
#include <QSet>
namespace Cad {
// Triangle face codes in the Design scene: ReferenceFace (-3, cadshell.h) is
// a reference triangle outside every recognised face; face k is -4 - k.
constexpr int faceCode(int face) { return -4 - face; }
constexpr int faceFromCode(int code) { return -4 - code; }
enum class Helper { SameType, TangentChain, Coplanar, WettedSide };
// The selection a helper button makes from the current one: Same type,
// Tangent chain and Coplanar add to it; Wetted side replaces it.
QSet<int> helperSelection(const RefData &, const QSet<int> &selection, Helper);
// Okabe-Ito type colour of the mockup (plane orange, cylinder blue, torus
// sky blue, sphere reddish purple, cone bluish green, freeform vermillion).
QColor faceTypeColour(Fluid::SurfaceType, bool freeform);
// The recognised face of each triangle of the mesh (-1: none).
QVector<int> triangleFaces(const RefData &);
}
