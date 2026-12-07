#pragma once
// D-259 (CAD import, Task 9): face selection helpers and type colours of the
// Faces panel, free of the shell so unit tests can reach them.
#include "refcache.h"
#include "refplacement.h"
#include "../fluid/faceconvert.h"
#include <optional>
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
// The faces placed in the design frame (SI) for Convert face; indices out
// of range are skipped. sample is the centroid of each face's triangles.
QVector<Fluid::SourceFace> sourceFaces(const RefData &, const Placement &, const QVector<int> &faces);
// Fit as...: the face refitted as the chosen primitive (file frame, SI) with
// the fit's largest error as its residual, or nothing with the reason.
// D-259 Task 15: the placed reference cut by a design-frame plane (SI), as
// polylines in the plane's (eu, ev) coordinates (SI); points of exact
// (STEP or IGES) faces snap onto their surface.
QVector<QVector<QPointF>> referenceSection(const RefData &, const Placement &, const Fluid::PlaneFrame &);
std::optional<RefFace> fitFaceAs(const RefData &, int face, Fluid::SurfaceType, QString *why);
}
