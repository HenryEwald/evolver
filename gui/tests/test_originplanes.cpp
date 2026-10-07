#include "unit.h"
#include "fluid/originplanes.h"
using namespace Fluid;
UNIT_SUITE(originPlanes) {
    const double half = 1;
    u.check(hitOriginPlane({0.2, 0.3, 5}, {0, 0, -1}, half) == OriginPlane::XY, "ray down -z hits XY");
    u.check(hitOriginPlane({0.2, 5, 0.3}, {0, -1, 0}, half) == OriginPlane::XZ, "ray along -y hits XZ");
    u.check(hitOriginPlane({5, 0.2, 0.3}, {-1, 0, 0}, half) == OriginPlane::YZ, "ray along -x hits YZ");
    u.check(hitOriginPlane({-5, 0.2, 1}, {1, 0, 0}, half) != OriginPlane::XY, "ray parallel to XY at z = 1 misses XY");
    u.check(hitOriginPlane({1.5, 1.5, 5}, {0, 0, -1}, half) == OriginPlane::None, "hit outside the half-size misses");
    // From (0.5, 2, 1) along (0, -1, -1): XZ (y = 0) at t = 2 is z = -1, inside;
    // XY (z = 0) at t = 1 is y = 1, inside and nearer.
    u.check(hitOriginPlane({0.5, 2, 1}, {0, -1, -1}, half) == OriginPlane::XY, "oblique ray through two planes returns the nearer");
    u.check(hitOriginPlane({0.5, 1, 2}, {0, -1, -1}, half) == OriginPlane::XZ, "oblique ray, other order, returns the nearer");
    u.check(hitOriginPlane({0.2, 0.3, 5}, {0, 0, 1}, half) == OriginPlane::None, "ray pointing away misses");
    double t = -1;
    hitOriginPlane({0.2, 0.3, 5}, {0, 0, -2}, half, &t);
    u.near(t, 2.5, 1e-12, "ray parameter of the hit");
    QMatrix4x4 clip;
    clip.ortho(-2, 2, -2, 2, -10, 10);
    u.check(originPlaneAt(clip, {400, 400}, {250, 150}, half) == OriginPlane::XY, "pixel through the default view picks XY");
    u.check(originPlaneAt(clip, {400, 400}, {390, 10}, half) == OriginPlane::None, "pixel beyond the squares picks nothing");
}
