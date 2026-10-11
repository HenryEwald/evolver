#include "unit.h"
#include "fluid/tankvolume.h"
#include <limits>
using namespace Fluid;
UNIT_SUITE(fluidTankVolume)
{
    const auto symmetric = domedTankMoments(1, 1.2, 0.5, 0.5, {}, {0, 0, 1});
    u.check(symmetric.has_value(), "symmetric tank moments exist");
    if (symmetric) {
        u.near(symmetric->volume, (28.0 / 15) * M_PI, 1e-14, "cylinder plus elliptic domes exact volume");
        u.near(norm(symmetric->moment), 0, 1e-14, "symmetric tank first moment is zero");
    }
    const auto asymmetric = domedTankMoments(1, 1.2, 0.5, 0, {}, {0, 0, 1});
    u.check(asymmetric.has_value(), "asymmetric tank moments exist");
    if (asymmetric) {
        u.near(asymmetric->volume, (23.0 / 15) * M_PI, 1e-14, "flat high end contributes no dome volume");
        u.near(asymmetric->moment.z, -(21.0 / 80) * M_PI, 1e-14, "half-ellipsoid first moment");
        u.near(asymmetric->moment.z / asymmetric->volume, -63.0 / 368, 1e-14, "asymmetric axial centroid");
    }
    const auto placed = domedTankMoments(2, 1, 1, 0.5, {1, 2, 3}, {4, 0, 0});
    u.check(placed.has_value(), "placed moments accept a scaled axis");
    if (placed) {
        u.near(placed->volume, 12 * M_PI, 1e-14, "placed volume is unchanged");
        u.near(placed->moment.x / placed->volume, 23.0 / 36, 1e-14, "placed axial centroid uses normalized axis");
        u.near(placed->moment.y / placed->volume, 2, 1e-14, "placed centroid y");
        u.near(placed->moment.z / placed->volume, 3, 1e-14, "placed centroid z");
    }
    const auto sphere = domedTankMoments(1, 0, 1, 1, {}, {0, 0, 1});
    u.check(sphere.has_value(), "zero cylinder length with domes is valid");
    if (sphere)
        u.near(sphere->volume, 4 * M_PI / 3, 1e-14, "two hemispheres have sphere volume");
    const auto prolate = domedTankMoments(1, 0, 0, 2, {}, {0, 0, 1});
    u.check(prolate.has_value(), "prolate dome aspect above one is valid");
    if (prolate) {
        u.near(prolate->volume, 4 * M_PI / 3, 1e-14, "half prolate ellipsoid volume");
        u.near(prolate->moment.z / prolate->volume, 0.75, 1e-14, "half prolate ellipsoid centroid");
    }
    const auto tinyAxis = domedTankMoments(1, 1.2, 0.5, 0, {}, {0, 0, 1e-320});
    u.check(tinyAxis && asymmetric && tinyAxis->moment.z == asymmetric->moment.z,
            "subnormal nonzero axis normalizes without reciprocal overflow");
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    u.check(!domedTankMoments(0, 1, 1, 1, {}, {0, 0, 1}), "zero radius refused");
    u.check(!domedTankMoments(-1, 1, 1, 1, {}, {0, 0, 1}), "negative radius refused");
    u.check(!domedTankMoments(1, -1, 1, 1, {}, {0, 0, 1}), "negative length refused");
    u.check(!domedTankMoments(1, 1, -1, 1, {}, {0, 0, 1}), "negative low aspect refused");
    u.check(!domedTankMoments(1, 1, 1, -1, {}, {0, 0, 1}), "negative high aspect refused");
    u.check(!domedTankMoments(nan, 1, 1, 1, {}, {0, 0, 1}), "NaN radius refused");
    u.check(!domedTankMoments(1, inf, 1, 1, {}, {0, 0, 1}), "infinite length refused");
    u.check(!domedTankMoments(1, 1, nan, 1, {}, {0, 0, 1}), "NaN low aspect refused");
    u.check(!domedTankMoments(1, 1, 1, inf, {}, {0, 0, 1}), "infinite high aspect refused");
    u.check(!domedTankMoments(1, 1, 1, 1, {nan, 0, 0}, {0, 0, 1}), "nonfinite origin refused");
    u.check(!domedTankMoments(1, 1, 1, 1, {}, {}), "zero axis refused");
    u.check(!domedTankMoments(1, 1, 1, 1, {}, {inf, 0, 0}), "infinite axis refused");
    u.check(!domedTankMoments(1, 1, 1, 1, {}, {0, nan, 0}), "NaN axis refused");
    u.check(!domedTankMoments(1e200, 1, 1, 1, {}, {0, 0, 1}), "overflowing volume refused");
    u.check(!domedTankMoments(1, 1, 1, 1, {1e308, 0, 0}, {0, 0, 1}), "overflowing first moment refused");
}
