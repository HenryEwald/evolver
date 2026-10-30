#pragma once
#include "prismwall.h"
#include "wallfields.h"
namespace Fluid {
// CC-4: curl(field).n = density, n liquid outward; lengths in model units.
// scale converts the SI prism to model units; Pin uses gravityUnit as d.
FieldText prismField(Density, const PrismProfile &, double scale, const Vec3 &gravityUnit,
                     bool runtimeGravity = false, const GradientField & = {});
}
