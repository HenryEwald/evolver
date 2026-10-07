// gui/fluid/sketchselect.cpp (stub until Task 17)
#include "sketchcontroller.h"
namespace Fluid {
void SketchController::selectPress(QPointF) {}
void SketchController::selectMove(QPointF p) { hoverSnap = Snap{}; hoverSnap.point = p; }
void SketchController::selectRelease(QPointF) {}
bool SketchController::deleteSelection() { return false; }
bool SketchController::applyConstraint(ConstraintKind) { return false; }
bool SketchController::toggleConstruction() { return false; }
}
