#pragma once
// D-259 (CAD import, Task 9): the Faces panel and face selection of a
// reference body. While a reference is the Design selection, its recognised
// faces are listed (type swatch, name, fit, residual) and drawn in
// Okabe-Ito colours by surface type, freeform hatched, unselected faces
// dimmed once any face is selected. The list and the viewport share one
// multi-selection; Same type, Tangent chain, Coplanar and Wetted side grow
// it. Face selection is view state: it is never part of the Undo stack.
#include "faceselect.h"
#include "../fluid/gizmo.h"
#include <QColor>
#include <QSet>
class Shell;
namespace Cad {
// The reference whose faces are shown ("" when the selection is no reference
// with recognised faces) and its selected face indices.
Fluid::Id activeReference(const Shell &);
QSet<int> selectedFaces(const Shell &);
// Replaces the face selection of the active reference (updates the list and
// the viewport). Indices out of range are dropped.
void selectFaces(Shell &, const QSet<int> &);
// A viewport pick on a reference triangle: makes that reference active and
// selects the face (Ctrl toggles it in the selection). False if the pick is
// not on a reference.
bool pickReferenceFace(Shell &, const Fluid::DesignPick &, bool toggle);
// Called by the reference display before drawing: activates the Faces panel
// for the selected reference, or hides it.
void syncFacesPanel(Shell &);
// Display colour of a face of a reference (metal when the reference is not
// the active one); at is a file-frame point of the triangle (freeform hatch).
QColor referenceFaceColour(const Shell &, const Fluid::Id &reference, const RefData &, int face, const Fluid::Vec3 &at);
}
