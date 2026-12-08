#include "modify.h"
#include "booleans.h"
#include "featuremods.h"
#include "evaluator.h"
#include "units.h"
#include "vecmath.h"
#include <cmath>

namespace Fluid {
using namespace cmd;
namespace {
const QStringList combineOps = {"Join", "Cut", "Intersect"};
const QStringList patternKinds = {"Linear", "Circular", "Mirror"};
const QStringList planeNames = {"XY", "XZ", "YZ"};
const QStringList keepNames = {"Positive side", "Negative side", "Both sides"};

QStringList otherNames(const FluidDesign &d, const Id &except)
{
    QStringList names;
    for (const auto &f : d.features)
        if (f.id != except)
            names << f.name;
    return names;
}
}

QVector<CommandField> modifyFields(CommandKind kind, const FluidDesign &d, const CommandContext &c)
{
    QVector<CommandField> out;
    const auto field = [&](const QString &key, const QString &label, const QString &value, CommandField::Type type = CommandField::Expression,
                           const QStringList &choices = {}) { out.append({key, label, value, type, choices}); };
    const Feature *e = d.feature(c.feature);
    switch (kind) {
    case CommandKind::Combine: {
        const QStringList others = otherNames(d, c.feature);
        field("operation", "Operation", "Cut", CommandField::Choice, combineOps);
        field("target", "Target", others.value(0), CommandField::Choice, others);
        field("rim", "Hole rim", "Seal", CommandField::Choice, {"Seal", "Pinned edge", "Bore as wall"});
        break;
    }
    case CommandKind::Pattern: {
        const QString pattern = e ? e->dims.value("pattern", "linear") : QString("linear");
        field("pattern", "Pattern", patternKinds.value(QStringList{"linear", "circular", "mirror"}.indexOf(pattern), "Linear"), CommandField::Choice, patternKinds);
        field("count", "Count (with the source)", e ? e->dims.value("pattern_count", "2") : QString("2"));
        field("dx", "Step X", e ? e->dims.value("pattern_dx", "1") : QString("1"));
        field("dy", "Step Y", e ? e->dims.value("pattern_dy", "0") : QString("0"));
        field("dz", "Step Z", e ? e->dims.value("pattern_dz", "0") : QString("0"));
        field("axis", "Axis (circular) or plane (mirror)", e ? e->dims.value("pattern_axis", "Z").toUpper() : QString("Z"), CommandField::Choice,
              {"X", "Y", "Z", "XY", "XZ", "YZ"});
        field("angle", "Total angle (degrees)", e ? e->dims.value("pattern_angle", "360") : QString("360"));
        field("offset", "Mirror plane offset", e ? e->dims.value("pattern_offset", "0") : QString("0"));
        break;
    }
    case CommandKind::Split:
        field("plane", "Plane", e ? e->dims.value("split_plane", "xy").toUpper() : QString("XY"), CommandField::Choice, planeNames);
        field("offset", "Offset", e ? e->dims.value("split_offset", "0") : QString("0"));
        field("keep", "Keep", keepNames.value(QStringList{"positive", "negative", "both"}.indexOf(e ? e->dims.value("split_keep", "positive") : QString("positive")), keepNames[0]),
              CommandField::Choice, keepNames);
        break;
    case CommandKind::OffsetFace:
        field("distance", "Distance (along the outward normal)", "1");
        field("name", "Name", e ? e->name + " offset" : QString("Offset face"));
        break;
    default: break;
    }
    return out;
}

std::optional<FluidDesign> applyCombine(const FluidDesign &d, const Values &v, const CommandContext &c, QString *why)
{
    const int at = featureIndex(d, c.feature);
    if (at < 0)
        return refuse(why, "Select the body to combine (the tool)");
    const int op = combineOps.indexOf(v.get("operation"));
    if (op < 0)
        return refuse(why, "Unknown operation " + v.get("operation"));
    const Feature *target = nullptr;
    for (const auto &f : d.features)
        if (f.name == v.get("target") && f.id != c.feature)
            target = &f;
    if (!target)
        return refuse(why, "Choose a target body other than the tool");
    FluidDesign after = d;
    auto &tool = after.features[at];
    tool.operation = QStringList{"join", "cut", "intersect"}[op];
    tool.targets = {target->id};
    const QStringList rims{"Seal", "Pinned edge", "Bore as wall"};
    const int rim = rims.indexOf(v.get("rim"));
    tool.rim = op == 1 && rim > 0 ? QStringList{"seal", "pinned", "bore"}[rim] : QString("seal");
    QStringList errors;
    evaluate(after, &errors);
    for (const auto &e : errors)
        if (e.startsWith(tool.name + ":"))
            return refuse(why, e);
    return after;
}

std::optional<FluidDesign> applyPattern(const FluidDesign &d, const Values &v, const CommandContext &c, QString *why)
{
    const int at = featureIndex(d, c.feature);
    if (at < 0)
        return refuse(why, "Select the feature to pattern or mirror");
    const int kind = patternKinds.indexOf(v.get("pattern"));
    if (kind < 0)
        return refuse(why, "Unknown pattern " + v.get("pattern"));
    const Evaluator evaluator(d);
    QString reason;
    double value = 0;
    FluidDesign after = d;
    auto &f = after.features[at];
    for (const QString key : {"pattern", "pattern_count", "pattern_dx", "pattern_dy", "pattern_dz", "pattern_axis", "pattern_angle", "pattern_offset"})
        f.dims.remove(key);
    f.dims["pattern"] = QStringList{"linear", "circular", "mirror"}[kind];
    const QString axis = v.get("axis").toLower();
    if (kind < 2) {
        if (!checkExpression(evaluator, "Count", v.get("count"), false, &reason, &value))
            return refuse(why, reason);
        if (!(value >= 2 && value <= 200 && value == std::floor(value)))
            return refuse(why, "Count must be a whole number from 2 to 200");
        f.dims["pattern_count"] = v.get("count");
    }
    if (kind == 0) {
        double length = 0;
        for (const QString key : {"dx", "dy", "dz"}) {
            if (!checkExpression(evaluator, "Step", v.get(key), true, &reason, &value))
                return refuse(why, reason);
            length += value * value;
            if (v.get(key) != "0")
                f.dims["pattern_" + key] = v.get(key);
        }
        if (!(length > 0))
            return refuse(why, "The step must not be zero");
    } else if (kind == 1) {
        if (axis.size() != 1)
            return refuse(why, "A circular pattern turns about X, Y or Z");
        if (!checkExpression(evaluator, "Total angle", v.get("angle"), false, &reason, &value))
            return refuse(why, reason);
        if (!(value > 0 && value <= 360))
            return refuse(why, "Total angle must be greater than 0 and at most 360 degrees");
        f.dims["pattern_axis"] = axis;
        f.dims["pattern_angle"] = v.get("angle");
    } else {
        if (axis.size() != 2)
            return refuse(why, "A mirror reflects across XY, XZ or YZ");
        if (!checkExpression(evaluator, "Mirror plane offset", v.get("offset"), true, &reason))
            return refuse(why, reason);
        f.dims["pattern_axis"] = axis;
        if (v.get("offset") != "0")
            f.dims["pattern_offset"] = v.get("offset");
    }
    QStringList errors;
    evaluate(after, &errors);
    for (const auto &e : errors)
        if (e.startsWith(f.name + ":"))
            return refuse(why, e);
    return after;
}

std::optional<FluidDesign> applySplit(const FluidDesign &d, const Values &v, const CommandContext &c, QString *why)
{
    const int at = featureIndex(d, c.feature);
    if (at < 0)
        return refuse(why, "Select the body to split");
    const int plane = planeNames.indexOf(v.get("plane"));
    const int keep = keepNames.indexOf(v.get("keep"));
    if (plane < 0 || keep < 0)
        return refuse(why, "Choose the plane and the side to keep");
    QString reason;
    if (!checkExpression(Evaluator(d), "Offset", v.get("offset"), true, &reason))
        return refuse(why, reason);
    FluidDesign after = d;
    auto &f = after.features[at];
    if (f.role != Role::Wall && f.role != Role::Constraint)
        return refuse(why, "Split applies to walls and constraint surfaces");
    f.dims["split_plane"] = planeNames[plane].toLower();
    f.dims["split_offset"] = v.get("offset");
    f.dims["split_keep"] = QStringList{"positive", "negative", "both"}[keep];
    QStringList errors;
    evaluate(after, &errors);
    for (const auto &e : errors)
        if (e.startsWith(f.name + ":"))
            return refuse(why, e);
    return after;
}

std::optional<FluidDesign> applyOffsetFace(const FluidDesign &d, const Values &v, const CommandContext &c, QString *why)
{
    const Feature *source = d.feature(c.feature);
    if (!source || source->kind != FeatureKind::Patch)
        return refuse(why, "Select a Patch face (a converted face) to offset");
    const Evaluator evaluator(d);
    QString reason;
    double distance = 0;
    if (!checkExpression(evaluator, "Distance", v.get("distance"), true, &reason, &distance))
        return refuse(why, reason);
    if (distance == 0)
        return refuse(why, "Distance must not be zero");
    if (v.get("name").isEmpty())
        return refuse(why, "Name is empty");
    // The evaluated face gives the outward side; work in design units.
    QStringList errors;
    const Face *face = nullptr;
    const auto solids = evaluate(d, &errors);
    for (const auto &s : solids)
        for (const auto &f : s.faces)
            if (f.feature == source->id)
                face = &f;
    if (!face)
        return refuse(why, "The face does not evaluate");
    const double unitLength = toSI(Quantity::Length, effectiveUnits(d.units).length, 1);
    const double designDistance = *evaluator.length(v.get("distance"), nullptr) / unitLength;
    const auto num = [&](const QString &key) { return evaluator.value(source->dims.value(key, "0"), nullptr).value_or(0); };
    Surface s;
    const QString type = source->dims.value("surface");
    s.type = type == "cylinder" ? SurfaceType::Cylinder : type == "cone" ? SurfaceType::Cone : type == "sphere" ? SurfaceType::Sphere
           : type == "torus" ? SurfaceType::Torus : SurfaceType::Plane;
    s.point = {num("px"), num("py"), num("pz")};
    s.axis = {num("ax"), num("ay"), num("az")};
    s.radius = num("radius");
    s.k = num("k");
    s.s0 = num("s0");
    s.minor = num("minor");
    // Along the face's outward normal: the surface's own normal or its opposite.
    const double sign = s.type == SurfaceType::Plane ? (dot(face->outward, face->surface.axis) < 0 ? -1 : 1) : (face->outwardAway ? 1 : -1);
    const auto moved = offsetSurface(s, sign * designDistance, &reason);
    if (!moved)
        return refuse(why, reason);
    Feature f = *source;
    f.id = c.newId.isEmpty() ? Authoring::newAuthorId() : c.newId;
    f.name = v.get("name");
    f.link = {};
    const auto text = [](double x) { return QString::number(std::fabs(x) < 1e-15 ? 0.0 : x, 'g', 17); };
    f.dims["px"] = text(moved->point.x);
    f.dims["py"] = text(moved->point.y);
    f.dims["pz"] = text(moved->point.z);
    if (s.type == SurfaceType::Cylinder || s.type == SurfaceType::Sphere)
        f.dims["radius"] = text(moved->radius);
    if (s.type == SurfaceType::Torus)
        f.dims["minor"] = text(moved->minor);
    if (s.type == SurfaceType::Cone)
        f.dims["s0"] = text(moved->s0);
    // Loop points move along the surface normal by the same distance.
    for (auto &loop : f.loops)
        for (auto &p : loop.points) {
            const Vec3 q{evaluator.value(p.x, nullptr).value_or(0), evaluator.value(p.y, nullptr).value_or(0), evaluator.value(p.z, nullptr).value_or(0)};
            const Vec3 n = s.type == SurfaceType::Plane ? unit(s.axis) : [&] {
                const double h = 1e-6 * std::max(1.0, norm(q));
                return unit(Vec3{surfaceLevel(s, q + Vec3{h, 0, 0}) - surfaceLevel(s, q - Vec3{h, 0, 0}),
                                 surfaceLevel(s, q + Vec3{0, h, 0}) - surfaceLevel(s, q - Vec3{0, h, 0}),
                                 surfaceLevel(s, q + Vec3{0, 0, h}) - surfaceLevel(s, q - Vec3{0, 0, h})});
            }();
            const Vec3 m = q + n * (sign * designDistance);
            p = {text(m.x), text(m.y), text(m.z)};
        }
    FluidDesign after = d;
    after.features.insert(featureIndex(d, source->id) + 1, f);
    after.angles.clear();
    for (const auto &a : d.angles) {
        after.angles << a;
        if (a.wall == source->id)
            after.angles << ContactAngle{a.fluid, f.id, a.degrees};
    }
    return after;
}
}
