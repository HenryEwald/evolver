// gui/fluid/paramwall.h
#pragma once
#include "revolvedprofile.h"
#include "wallfields.h"
#include <optional>

namespace Fluid {
// R6 (RD-11): the design section 8 wall fields on a surface of revolution
// whose radius rho = f(s) is a revolved profile (lines, arcs, splines) in
// place of a closed-form f. Only c0, a, e1, e2 and liquidOutside of the frame
// are used; the profile's (s, rho) are measured along a and from it.
//
// The density times the area element is a polynomial in
// (s, F, F', sqrt(1 + F'^2), G, g_a, g_1, g_2) with trigonometric modes in
// phi. For each mode and gravity monomial the s-coefficient (A integrated in
// s from the wetted range's low end, B pointwise) is a Chebyshev fit per
// smooth profile piece (degree <= 16, 1e-10 relative at 64 Gauss-Legendre
// points) and the text selects the piece with ?: on s. With runtimeGravity
// the gravity components stay symbolic (gx, gy, gz). `evaluate` uses the
// exact profile, not the fits, with the numeric gravityUnit.
//
// Nothing is returned, and `errors` says why, when the profile is not
// monotone in s, a piece has no extent in s, or a coefficient does not fit.
std::optional<FieldText> splineRevolutionField(Density, const RevolvedProfile &, const RevolutionFrame &,
                                               const Vec3 &gravityUnit, bool runtimeGravity, QStringList *errors, const GradientField & = {});
}
