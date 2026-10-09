#pragma once
#include "generator.h"

namespace Fluid {
// RD-13: only Film bodies; their boundary curves carry no content integrals.
GeneratedStudy generateFilms(const FluidDesign &);
}
