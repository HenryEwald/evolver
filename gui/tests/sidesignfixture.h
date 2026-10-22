#pragma once
#include "../fluid/fluiddesign.h"
namespace Fluid {
// Physical fixtures deliberately retain SI/mm and dimensional gravity. New
// user documents start dimensionless; that default is tested independently.
inline FluidDesign siDesignFixture()
{
    auto d=FluidDesign::empty(); d.units.system="si"; d.gravity.bond.clear();
    return d;
}
}
