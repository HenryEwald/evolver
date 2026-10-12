#include "designcommandinternal.h"
#include "gizmo.h"
#include "units.h"
#include "vecmath.h"
namespace Fluid {
using namespace cmd;
namespace cmd {
std::optional<FluidDesign> applyMove(const FluidDesign &d, const Values &v, const CommandContext &c, QString *why)
{
    const int at = featureIndex(d, c.feature);
    if (at < 0) {
        return refuse(why, "Select a feature to move");
    }
    const Evaluator evaluator(d);
    QString reason;
    FluidDesign after = d;
    QString *origin[3] = { &after.features[at].origin.x, &after.features[at].origin.y, &after.features[at].origin.z };
    const QString keys[3] = { "dx", "dy", "dz" };
    for (int i = 0; i < 3; ++i) {
        const QString delta = v.get(keys[i]);
        if (!checkExpression(evaluator, "Move", delta, true, &reason)) {
            return refuse(why, reason);
        }
        if (delta == "0") {
            continue;
        }
        const QString old = origin[i]->trimmed();
        *origin[i] = old.isEmpty() || old == "0" ? delta : "(" + old + ")+(" + delta + ")";
    }
    return after;
}
std::optional<FluidDesign> applyRotate(const FluidDesign &d, const Values &v, const CommandContext &c, QString *why)
{
    const int at = featureIndex(d, c.feature);
    if (at < 0) {
        return refuse(why, "Select a feature to rotate");
    }
    const Evaluator evaluator(d);
    QString reason;
    double a[3] = {};
    double degrees = 0;
    const QString keys[3] = { "axis_x", "axis_y", "axis_z" };
    for (int i = 0; i < 3; ++i) {
        if (!checkExpression(evaluator, "Axis", v.get(keys[i]), false, &reason, &a[i])) {
            return refuse(why, reason);
        }
    }
    if (!checkExpression(evaluator, "Angle", v.get("degrees"), false, &reason, &degrees)) {
        return refuse(why, reason);
    }
    if (norm(Vec3{ a[0], a[1], a[2] }) == 0) {
        return refuse(why, "Rotation axis must be nonzero");
    }
    FluidDesign after = d;
    Feature &f = after.features[at];
    double oldDegrees = 0;
    if (!checkExpression(evaluator, "Existing rotation", f.rotationDegrees, false, &reason, &oldDegrees)) {
        return refuse(why, reason);
    }
    if (oldDegrees == 0) {
        f.rotationAxis = { v.get("axis_x"), v.get("axis_y"), v.get("axis_z") };
        f.rotationDegrees = v.get("degrees");
        return after;
    }
    // Compose as quaternions: the new turn is applied after the existing one.
    double o[3] = {};
    const QString oldKeys[3] = { f.rotationAxis.x, f.rotationAxis.y, f.rotationAxis.z };
    for (int i = 0; i < 3; ++i) {
        if (!checkExpression(evaluator, "Existing rotation axis", oldKeys[i], false, &reason, &o[i])) {
            return refuse(why, reason);
        }
    }
    const Vec3 nv = unit({ a[0], a[1], a[2] });
    const Vec3 ov = unit({ o[0], o[1], o[2] });
    const double hn = qDegreesToRadians(degrees) / 2;
    const double ho = qDegreesToRadians(oldDegrees) / 2;
    const Vec3 qn = nv * std::sin(hn);
    const Vec3 qo = ov * std::sin(ho);
    const double w = std::cos(hn) * std::cos(ho) - dot(qn, qo);
    const Vec3 q = qo * std::cos(hn) + qn * std::cos(ho) + cross(qn, qo);
    const double sine = norm(q);
    const Vec3 axis = sine > 1e-14 ? q * (1 / sine) : Vec3{ 0, 0, 1 };
    f.rotationAxis = { number(axis.x), number(axis.y), number(axis.z) };
    f.rotationDegrees = number(2 * std::atan2(sine, w) * 180 / M_PI);
    return after;
}
std::optional<FluidDesign> applyPlace(const FluidDesign &d, const CommandContext &c, QString *why)
{
    const int at = featureIndex(d, c.feature);
    if (at < 0) {
        return refuse(why, "Select the feature to place");
    }
    if (c.faces.size() < 2 || c.faces[0].index < 0 || c.faces[1].index < 0) {
        return refuse(why, "Pick the moving face, then the target face");
    }
    if (c.faces[0].feature != c.feature) {
        return refuse(why, "The moving face must belong to the selected feature");
    }
    QStringList problems;
    const auto solids = evaluate(d, &problems);
    const Face *moving = nullptr;
    const Face *target = nullptr;
    for (const auto &s : solids) {
        for (const auto &f : s.faces) {
            if (f.feature == c.faces[0].feature && f.index == c.faces[0].index) {
                moving = &f;
            }
            if (f.feature == c.faces[1].feature && f.index == c.faces[1].index) {
                target = &f;
            }
        }
    }
    if (!moving || !target) {
        return refuse(why, "A picked face is not in the evaluated design");
    }
    if (moving->surface.type != SurfaceType::Plane || target->surface.type != SurfaceType::Plane || target->loops.isEmpty()) {
        return refuse(why, "Place on face needs two planar faces");
    }
    if (c.faces[0].feature == c.faces[1].feature) {
        return refuse(why, "Pick a target face on another feature");
    }
    const Evaluator evaluator(d);
    Feature f = d.features[at];
    // placeOnFace works on evaluated numbers; the result is written back in design units.
    QString reason;
    double o[3] = {};
    double r[3] = {};
    double degrees = 0;
    const QString oldOrigin[3] = { f.origin.x, f.origin.y, f.origin.z };
    const QString oldAxis[3] = { f.rotationAxis.x, f.rotationAxis.y, f.rotationAxis.z };
    for (int i = 0; i < 3; ++i) {
        if (!checkExpression(evaluator, "Origin", oldOrigin[i], true, &reason, &o[i])
            || !checkExpression(evaluator, "Rotation axis", oldAxis[i], false, &reason, &r[i])) {
            return refuse(why, reason);
        }
    }
    if (!checkExpression(evaluator, "Rotation", f.rotationDegrees, false, &reason, &degrees)) {
        return refuse(why, reason);
    }
    Feature numeric = f;
    // Evaluator::length answers in SI, the unit of the evaluated faces.
    numeric.origin = { number(o[0]), number(o[1]), number(o[2]) };
    numeric.rotationAxis = { number(r[0]), number(r[1]), number(r[2]) };
    numeric.rotationDegrees = number(degrees);
    const auto &outer = target->loops[0].points;
    Vec3 centre;
    for (const auto &p : outer) {
        centre = centre + p;
    }
    centre = centre * (1.0 / outer.size());
    const Placement placed = placeOnFace(numeric, *moving, *target, centre);
    auto length = [&](double si) { return number(fromSI(Quantity::Length, Fluid::effectiveUnits(d.units).length, si)); };
    FluidDesign after = d;
    Feature &g = after.features[at];
    g.origin = { length(placed.origin.x), length(placed.origin.y), length(placed.origin.z) };
    g.rotationAxis = { number(placed.axis.x), number(placed.axis.y), number(placed.axis.z) };
    g.rotationDegrees = number(placed.degrees);
    return after;
}
std::optional<FluidDesign> applyFill(const FluidDesign &d, const Values &v, const CommandContext &c, QString *why)
{
    Id fluid;
    if (!findFluid(d, v.get("fluid"), &fluid)) {
        return refuse(why, "Choose a fluid");
    }
    QString reason;
    auto fill = tankFill(d, c.feature, fluid, v.get("height"), v.get("fraction") == "true", &reason);
    if (!fill) {
        return refuse(why, reason);
    }
    FluidDesign after = d;
    const int at = c.edited.isEmpty() ? -1 : featureIndex(d, c.edited);
    if (!c.edited.isEmpty() && at < 0) {
        return refuse(why, "The feature being edited no longer exists");
    }
    if (at >= 0) {
        fill->id = c.edited;
        after.features[at] = *fill;
    } else {
        if (!c.newId.isEmpty()) {
            fill->id = c.newId;
        }
        after.features.append(*fill);
    }
    return after;
}
std::optional<FluidDesign> applyPlane(const FluidDesign &d, const Values &v, const CommandContext &c, QString *why)
{
    ConstructionPlane plane;
    plane.name = v.get("name");
    plane.base = v.get("base");
    plane.offset = v.get("offset");
    if (plane.name.isEmpty()) {
        return refuse(why, "Name is empty");
    }
    if (plane.base != "xy" && plane.base != "xz" && plane.base != "yz") {
        return refuse(why, "Plane must be parallel to xy, xz or yz");
    }
    QString reason;
    if (!checkExpression(Evaluator(d), "Offset", plane.offset, true, &reason)) {
        return refuse(why, reason);
    }
    FluidDesign after = d;
    int at = -1;
    for (int i = 0; i < d.planes.size(); ++i) {
        if (d.planes[i].id == c.edited) {
            at = i;
        }
    }
    if (!c.edited.isEmpty() && at < 0) {
        return refuse(why, "The plane being edited no longer exists");
    }
    plane.id = at >= 0 ? c.edited : c.newId.isEmpty() ? Authoring::newAuthorId() : c.newId;
    if (at >= 0) {
        after.planes[at] = plane;
    } else {
        after.planes.append(plane);
    }
    return after;
}
std::optional<FluidDesign> applyAxis(const FluidDesign &d, const Values &v, const CommandContext &c, QString *why)
{
    ConstructionAxis axis;
    axis.name = v.get("name");
    if (axis.name.isEmpty()) {
        return refuse(why, "Name is empty");
    }
    axis.point = { v.get("point_x"), v.get("point_y"), v.get("point_z") };
    axis.direction = { v.get("direction_x"), v.get("direction_y"), v.get("direction_z") };
    const Evaluator evaluator(d);
    QString reason;
    const QString p[3] = { axis.point.x, axis.point.y, axis.point.z };
    for (int i = 0; i < 3; ++i) {
        if (!checkExpression(evaluator, "Point", p[i], true, &reason)) {
            return refuse(why, reason);
        }
    }
    double dir[3] = {};
    const QString q[3] = { axis.direction.x, axis.direction.y, axis.direction.z };
    for (int i = 0; i < 3; ++i) {
        if (!checkExpression(evaluator, "Direction", q[i], false, &reason, &dir[i])) {
            return refuse(why, reason);
        }
    }
    if (norm(Vec3{ dir[0], dir[1], dir[2] }) == 0) {
        return refuse(why, "Axis direction must be nonzero");
    }
    FluidDesign after = d;
    int at = -1;
    for (int i = 0; i < d.axes.size(); ++i) {
        if (d.axes[i].id == c.edited) {
            at = i;
        }
    }
    if (!c.edited.isEmpty() && at < 0) {
        return refuse(why, "The axis being edited no longer exists");
    }
    axis.id = at >= 0 ? c.edited : c.newId.isEmpty() ? Authoring::newAuthorId() : c.newId;
    if (at >= 0) {
        after.axes[at] = axis;
    } else {
        after.axes.append(axis);
    }
    return after;
}
}
}
