// gui/fluid/sketchdimension.cpp (stub until Task 16)
#include "sketchcontroller.h"
namespace Fluid {
void SketchController::dimensionClick(QPointF) {}
std::optional<SketchConstraint> SketchController::dimensionConstraint(const QString &) const { return std::nullopt; }
double SketchController::measuredDimension() const { return 0; }
bool SketchController::commitDimension(bool) { return false; }
bool SketchController::makeDriven() { return false; }
}
