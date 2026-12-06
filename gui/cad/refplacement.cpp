#include "refplacement.h"
#include "../fluid/evaluator.h"
#include "../fluid/vecmath.h"
#include <cmath>

namespace Cad {
using Fluid::Vec3;
Vec3 turnUp(const QString &up, const Vec3 &p)
{
    // Each is a proper rotation (determinant +1) taking the named axis to +z.
    if (up == "+x") return {-p.z, p.y, p.x};      // about +y by -90 degrees
    if (up == "-x") return {p.z, p.y, -p.x};      // about +y by +90 degrees
    if (up == "+y") return {p.x, -p.z, p.y};      // about +x by +90 degrees
    if (up == "-y") return {p.x, p.z, -p.y};      // about +x by -90 degrees
    if (up == "-z") return {p.x, -p.y, -p.z};     // about +x by 180 degrees
    return p;
}

std::optional<Placement> placement(const Fluid::FluidDesign &design, const Fluid::ReferenceBody &r, QString *why)
{
    Fluid::Evaluator e(design);
    Placement out;
    out.up = r.up;
    QString reason;
    const auto fail = [&](const QString &field) -> std::optional<Placement> {
        if (why)
            *why = r.name + ": " + field + ": " + reason;
        return std::nullopt;
    };
    const auto scale = e.value(r.scale, &reason);
    if (!scale || !(*scale > 0) || !std::isfinite(*scale)) {
        if (reason.isEmpty())
            reason = "must be a positive number";
        return fail("scale");
    }
    out.scale = *scale;
    const auto degrees = e.value(r.rotationDegrees, &reason);
    if (!degrees || !std::isfinite(*degrees))
        return fail("rotation");
    out.radians = *degrees * M_PI / 180;
    double axis[3], origin[3];
    const QString axisText[3] = {r.rotationAxis.x, r.rotationAxis.y, r.rotationAxis.z};
    const QString originText[3] = {r.origin.x, r.origin.y, r.origin.z};
    for (int k = 0; k < 3; ++k) {
        const auto a = e.value(axisText[k], &reason);
        if (!a || !std::isfinite(*a))
            return fail("rotation axis");
        axis[k] = *a;
        const auto o = e.length(originText[k], &reason);
        if (!o || !std::isfinite(*o))
            return fail("origin");
        origin[k] = *o;
    }
    out.axis = Fluid::unit({axis[0], axis[1], axis[2]});
    if (Fluid::norm(out.axis) == 0) {
        if (out.radians != 0) {
            reason = "must be nonzero";
            return fail("rotation axis");
        }
        out.axis = {0, 0, 1};
    }
    out.origin = {origin[0], origin[1], origin[2]};
    return out;
}

Vec3 place(const Placement &p, const Vec3 &file)
{
    const Vec3 q = turnUp(p.up, file) * p.scale;
    const double c = std::cos(p.radians), s = std::sin(p.radians);
    const Vec3 &a = p.axis;
    const Vec3 rotated = q * c + Fluid::cross(a, q) * s + a * (Fluid::dot(a, q) * (1 - c));
    return rotated + p.origin;
}
}
