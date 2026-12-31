#pragma once
#include "fluiddesign.h"

namespace Fluid {
// The hand-authored zero-thickness reference has a closed gas surface and
// its own buoyancy integral. A similar file name or a BO variable isn't enough.
bool handVaneField(const QByteArray &source);
void importVaneField(FluidDesign &design);
}
