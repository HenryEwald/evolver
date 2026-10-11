#include "unit.h"
#include "fluid/containment.h"
#include <cmath>
using namespace Fluid;

namespace {
// fe/vanetank.fe tankf: RD/RT = 1 and ZC = 0.6, written in its hand form.
double tankf(Vec3 p)
{
    const double radial = 1 - p.x * p.x - p.y * p.y;
    if (p.z > 0.6)
        return radial - 4 * (p.z - 0.6) * (p.z - 0.6);
    if (p.z < -0.6)
        return radial - 4 * (p.z + 0.6) * (p.z + 0.6);
    return radial;
}
}

UNIT_SUITE(fluidContainment)
{
    const auto tank = domedTank({0, 0, 0}, {0, 0, 1}, 1, 1.2, 0.5, 0.5);
    u.near(containmentValue(tank, {0, 0, 0}), 1, 1e-14, "origin is inside");
    u.near(containmentValue(tank, {1, 0, 0}), 0, 1e-14, "cylinder wall is zero");
    u.near(containmentValue(tank, {0, 0, 1.1}), 0, 1e-14, "high elliptic apex is zero");
    u.near(containmentValue(tank, {0, 0, -1.1}), 0, 1e-14, "low elliptic apex is zero");
    u.near(containmentValue(tank, {0, 0, 0.85}), 0.75, 1e-14, "elliptic axial value");
    u.near(containmentValue(tank, {0.9, 0, 0.6}), 0.19, 1e-14, "cylinder dome join value");
    for (const double join : {-0.6, 0.6}) {
        const double before = containmentValue(tank, {0.3, 0.4, join - 1e-12});
        const double after = containmentValue(tank, {0.3, 0.4, join + 1e-12});
        u.check(std::fabs(before - after) < 1e-10, QString("continuous at join %1").arg(join));
    }
    u.check(containmentValue(tank, {0, 0, 1.2}) < 0, "past the dome is outside");
    u.check(containmentValue(tank, {1.01, 0, 0}) < 0, "past the cylinder wall is outside");
    for (int ix = 0; ix < 9; ++ix) {
        for (int iy = 0; iy < 9; ++iy) {
            for (int iz = 0; iz < 9; ++iz) {
                const Vec3 p{-1.2 + 0.3 * ix, -1.2 + 0.3 * iy, -1.2 + 0.3 * iz};
                u.near(containmentValue(tank, p), tankf(p), 1e-13,
                       QString("hand tankf grid %1,%2,%3").arg(ix).arg(iy).arg(iz));
            }
        }
    }

    const auto flat = domedTank({0, 0, 0}, {0, 0, 1}, 1, 1.2, 0, 0);
    u.near(containmentValue(flat, {0, 0, 0.6}), 0, 1e-14, "flat high end is zero");
    u.near(containmentValue(flat, {0, 0, 0.7}), -0.2, 1e-14, "flat high end plane excludes exterior");
    u.check(containmentFormula(flat).count("minimum(") == 2, "both flat-end planes are emitted");

    const auto rotated = domedTank({1, 2, 3}, {1, 0, 0}, 2, 1, 1, 0.5);
    // The supplied test's +2 apex was on the high end, whose aspect is 0.5.
    // The hemisphere is on the low end; retain and test the asymmetric ordering.
    u.near(containmentValue(rotated, {1 - 0.5 - 2, 2, 3}), 0, 1e-14, "rotated low hemisphere apex is zero");
    u.near(containmentValue(rotated, {1 + 0.5 + 1, 2, 3}), 0, 1e-14, "rotated high elliptic apex is zero");
    u.check(containmentValue(rotated, {1 + 0.5 + 2, 2, 3}) < 0, "hemisphere radius on the elliptic end stays outside");
    for (const auto &c : {tank, flat, rotated}) {
        const auto text = containmentFormula(c);
        u.check(text.endsWith(" = 0"), "formula has the constraint equality suffix");
        u.check(!text.contains("nan", Qt::CaseInsensitive) && !text.contains("inf", Qt::CaseInsensitive),
                "formula contains only finite numbers");
    }
}
