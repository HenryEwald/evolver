#pragma once
#include "fluiddesign.h"
#include "vecmath.h"
#include "containment.h"
#include <optional>
namespace Fluid {
// D-187: exact inner volume and first moment, in the feature's placed frame.
// Obstacles are not subtracted.
struct ContainerMoments { double volume = 0; Vec3 moment; };
std::optional<ContainerMoments> domedTankMoments(double R, double L, double lowAspect, double highAspect,
                                               Vec3 c0, Vec3 axis);
std::optional<ContainerMoments> containmentMoments(const Containment &);
}
