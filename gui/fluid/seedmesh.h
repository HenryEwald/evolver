#pragma once
#include "mesher.h"
namespace Fluid {
// Explicit production seed policy. Absence preserves ordinary face meshing.
QStringList seedMeshErrors(const FluidDesign &);
SurfaceMesh cubeSeedMesh(const Solid &, const Feature &, const FluidDesign &, QStringList *errors);
}
