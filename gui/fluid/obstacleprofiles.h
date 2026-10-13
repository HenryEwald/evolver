#pragma once
#include "fluiddesign.h"
#include "obstacle.h"
#include <optional>
namespace Fluid {
// Each selected disconnected loop is convex-decomposed independently.
std::optional<PlateObstacle> sketchObstaclePlate(const FluidDesign &, const Feature &,
    double scale, double lengthUnit, QStringList *errors);
}
