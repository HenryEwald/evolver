#include "designcommandinternal.h"
#include "modify.h"
#include "commandwiring.h"
#include "gizmo.h"
#include "profiles.h"
#include "units.h"
#include "vecmath.h"
#include "wallrepresentation.h"
#include "../cad/curvefit.h"
#include <QtMath>
namespace Fluid {
using namespace cmd;
namespace {
using Field = CommandField;
struct DimSpec {
    QString key, label, value;
};
const QString sketchLineChoice = "Sketch line";
QString globalAxisLabel(const FluidDesign &d, const ConstructionAxis &axis)
{
    QString label = axis.name;
    QStringList names;
    for (const auto &named : d.axes)
        names.append(named.name);
    while (names.contains(label))
        label += " (built-in)";
    return label;
}
QString kindLabel(CommandKind kind)
{
    switch (kind) {
    case CommandKind::Extrude: return "Extrude";
    case CommandKind::Revolve: return "Revolve";
    case CommandKind::Box: return "Box";
    case CommandKind::Cylinder: return "Cylinder";
    case CommandKind::Sphere: return "Sphere";
    case CommandKind::SphericalCap: return "Spherical cap";
    case CommandKind::Plate: return "Plate";
    case CommandKind::Rod: return "Rod";
    case CommandKind::Ring: return "Ring";
    case CommandKind::CylinderTank: return "Cylindrical tank";
    case CommandKind::BoxTank: return "Box tank";
    case CommandKind::DomedTank: return "Domed tank";
    case CommandKind::Move: return "Move";
    case CommandKind::Rotate: return "Rotate";
    case CommandKind::PlaceOnFace: return "Place on face";
    case CommandKind::FillTank: return "Fill tank";
    case CommandKind::OffsetPlane: return "Offset plane";
    case CommandKind::Axis: return "Axis";
    case CommandKind::Measure: return "Measure";
    case CommandKind::ConvertFace: return "Convert face";
    case CommandKind::FitFace: return "Fit as";
    case CommandKind::SectionToSketch: return "Section to sketch";
    case CommandKind::ConvertBody: return "Convert body";
    case CommandKind::Combine: return "Combine";
    case CommandKind::Pattern: return "Pattern";
    case CommandKind::Split: return "Split body";
    case CommandKind::OffsetFace: return "Offset face";
    }
    return {};
}
bool isFeatureKind(CommandKind kind)
{
    return kind <= CommandKind::BoxTank || kind == CommandKind::DomedTank;
}
FeatureKind featureKind(CommandKind kind)
{
    if (kind == CommandKind::DomedTank)
        return FeatureKind::DomedTank;
    static const FeatureKind map[] = { FeatureKind::Extrude, FeatureKind::Revolve, FeatureKind::Box, FeatureKind::Cylinder,
        FeatureKind::Sphere, FeatureKind::SphericalCap, FeatureKind::Plate, FeatureKind::Rod, FeatureKind::Ring,
        FeatureKind::CylinderTank, FeatureKind::BoxTank };
    return map[int(kind)];
}
QVector<DimSpec> dimSpecs(CommandKind kind)
{
    const DimSpec width{ "width", "Width", "1" };
    const DimSpec depth{ "depth", "Depth", "1" };
    const DimSpec height{ "height", "Height", "1" };
    const DimSpec radius{ "radius", "Radius", "0.5" };
    const DimSpec wall{ "wall", "Wall thickness", "0.1" };
    switch (kind) {
    case CommandKind::Box: return { width, depth, height };
    case CommandKind::Cylinder:
    case CommandKind::Rod: return { radius, height };
    case CommandKind::Sphere:
    case CommandKind::Ring: return { radius };
    case CommandKind::SphericalCap: return { radius, { "contact_angle", "Contact angle (degrees)", "90" } };
    case CommandKind::Plate: return { width, depth, { "thickness", "Thickness", "0.1" } };
    case CommandKind::CylinderTank: return { radius, height, wall };
    case CommandKind::BoxTank: return { width, depth, height, wall };
    case CommandKind::DomedTank:
        return {{"radius", "Radius", "1"}, {"length", "Cylinder length", "1.2"},
                {"low_aspect", "Bottom aspect", "0.5"},
                {"high_aspect", "Top aspect", "0.5"},
                {"wall", "Wall thickness", "0.05"}};
    default: return {};
    }
}
bool hasRoleChoice(CommandKind kind)
{
    switch (kind) {
    case CommandKind::Box: case CommandKind::Cylinder: case CommandKind::Sphere: case CommandKind::SphericalCap:
    case CommandKind::Extrude: case CommandKind::Revolve:
        return true;
    default:
        return false;
    }
}
Role fixedRole(CommandKind kind)
{
    switch (kind) {
    case CommandKind::Plate: case CommandKind::CylinderTank: case CommandKind::BoxTank:
    case CommandKind::DomedTank: return Role::Wall;
    case CommandKind::Ring: return Role::PinnedEdge;
    default: return Role::Liquid;
    }
}
QString roleName(Role role)
{
    return roleNames.value(int(role));
}
Field field(QString key, QString label, QString value, Field::Type type = Field::Expression, QStringList choices = {})
{
    Field f;
    f.key = key;
    f.label = label;
    f.value = value;
    f.type = type;
    f.choices = choices;
    return f;
}
QStringList fluidNames(const FluidDesign &d)
{
    QStringList names;
    for (const auto &f : d.fluids) {
        names.append(f.name);
    }
    return names;
}
QString defaultFluidName(const FluidDesign &d)
{
    for (const auto &f : d.fluids) {
        if (!f.ambient) {
            return f.name;
        }
    }
    return d.fluids.isEmpty() ? QString() : d.fluids[0].name;
}
const Feature *editedFeature(const FluidDesign &d, const CommandContext &c)
{
    return c.edited.isEmpty() ? nullptr : d.feature(c.edited);
}
QString sketchName(const FluidDesign &d, const Id &id)
{
    const auto *s = byId(d.sketches, id);
    return s ? (s->name.isEmpty() ? QString("Sketch") : s->name) : QString();
}
QString fluidNameFor(const FluidDesign &d, const Id &id)
{
    const auto *f = d.fluid(id);
    return f ? f->name : QString();
}
void appendCommon(QVector<Field> &out, CommandKind kind, const FluidDesign &d, const Feature *e)
{
    if (kind == CommandKind::DomedTank)
        out.append(field("role", "Role", "Wall", Field::Choice, {"Wall"}));
    if (hasRoleChoice(kind)) {
        const Role role = e ? e->role : Role::Liquid;
        out.append(field("role", "Role", roleName(role), Field::Choice, roleNames));
    }
    const QString fluid = e && !e->fluid.isEmpty() ? fluidNameFor(d, e->fluid) : defaultFluidName(d);
    if (kind != CommandKind::Plate && kind != CommandKind::CylinderTank && kind != CommandKind::BoxTank
        && kind != CommandKind::Ring && kind != CommandKind::DomedTank) {
        out.append(field("fluid", "Fluid", fluid, Field::Choice, fluidNames(d)));
    }
}
// Extrude extent modes (D-207), in the order of the Extent choice. Saved as
// dims extent/extent_value only when not Distance. CommandSession keeps the same
// labels and defaults.
// CC-5 (Task 36): Through all exists only for a Tube wall; it has no value row.
// D-259 Task 17: Two sides (distance each way), Up to face and Up to next.
const QStringList extentKeys = {"distance", "volume", "fill", "infinite", "two", "face", "next"};
QStringList extentChoices() { return {"Distance", "Volume", "Liquid fill fraction", "Through all (infinite)", "Two sides", "Up to face", "Up to next"}; }
QStringList extentValueLabels() { return {"Distance", "Gas volume", "Liquid fill fraction", "Display length", "Distance each side", "Distance", "Distance"}; }
// D-259 Task 17: design booleans on Extrude and Revolve.
const QStringList operationChoices = {"New", "Join", "Cut", "Intersect"};
const QStringList operationKeys = {"new", "join", "cut", "intersect"};
const QStringList rimChoices = {"Seal", "Pinned edge", "Bore as wall"};
const QStringList rimKeys = {"seal", "pinned", "bore"};
// "name:face" for a face reference stored as "id:face".
QString faceReferenceText(const FluidDesign &d, const QString &stored)
{
    const auto *f = d.feature(Id(stored.section(':', 0, 0)));
    return f ? f->name + ":" + stored.section(':', 1) : stored;
}
QString targetNames(const FluidDesign &d, const QVector<Id> &ids)
{
    QStringList names;
    for (const auto &id : ids)
        if (const auto *f = d.feature(id))
            names << f->name;
    return names.join(", ");
}
// CommandSession shows Target only for Join, Cut and Intersect, the rim rows
// only for Cut, and Up to face only for that extent.
void appendOperation(QVector<Field> &out, const FluidDesign &d, const Feature *e, bool extrude)
{
    out.append(field("operation", "Operation", operationChoices.value(operationKeys.indexOf(e ? e->operation : QString("new")), "New"), Field::Choice, operationChoices));
    out.append(field("targets", "Target", e ? targetNames(d, e->targets) : QString()));
    out.append(field("rim", "Hole rim", rimChoices.value(rimKeys.indexOf(e ? e->rim : QString("seal")), "Seal"), Field::Choice, rimChoices));
    out.append(field("bore_angle", "Bore contact angle (degrees)", e ? e->dims.value("bore_angle", "90") : QString("90")));
    if (extrude)
        out.append(field("extent_to", "Up to face (feature:face)", e ? faceReferenceText(d, e->extentTo) : QString()));
}
const QStringList extrudeResults = {"Solid", "Tube wall (fluid inside)"};
bool isTube(const Feature *e) { return e && e->kind == FeatureKind::Extrude && e->role == Role::Wall && e->dims.value("tube") == "inside"; }
int extentIndex(const Feature *e)
{
    return e ? qMax(0, extentKeys.indexOf(e->dims.value("extent", "distance"))) : 0;
}
// The value row's text for a mode: the record's own value for its saved mode,
// the saved distance for Distance, otherwise a starting value.
QString extentDefault(const Feature *e, int mode)
{
    if (e && mode == extentIndex(e))
        return mode == 0 || mode >= 4 ? e->distance : e->dims.value("extent_value");
    if (mode == 0 || mode >= 4)
        return e ? e->distance : "1";
    return mode == 1 ? "1" : "0.5";
}
void appendOrigin(QVector<Field> &out, const Feature *e)
{
    out.append(field("origin_x", "Origin X", e ? e->origin.x : "0"));
    out.append(field("origin_y", "Origin Y", e ? e->origin.y : "0"));
    out.append(field("origin_z", "Origin Z", e ? e->origin.z : "0"));
}
}

QString commandLabel(CommandKind kind)
{
    return kindLabel(kind);
}

Id revolveAxisRef(const FluidDesign &d, const QString &choice)
{
    for (const auto &axis : globalRevolveAxes())
        if (globalAxisLabel(d, axis) == choice)
            return axis.id;
    Id ref;
    for (const auto &axis : d.axes)
        if (axis.name == choice)
            ref = axis.id;
    return ref;
}

QVector<CommandField> commandFields(CommandKind kind, const FluidDesign &d, const CommandContext &c)
{
    QVector<Field> out;
    const Feature *e = editedFeature(d, c);
    if (isFeatureKind(kind)) {
        out.append(field("name", "Name", e ? e->name : kindLabel(kind) + " " + QString::number(d.features.size() + 1)));
    }
    if (kind == CommandKind::Extrude || kind == CommandKind::Revolve) {
        // A sketch picked in the context wins over the edited record's, so an edit can choose another profile.
        const bool picked = !c.sketch.isEmpty();
        const Id sketch = picked || !e ? c.sketch : e->sketch;
        const bool open = picked || !e ? c.profileOpen : e->profileOpen;
        const int profile = picked || !e ? c.profileIndex : e->dims.value("profile_index", "0").toInt();
        out.append(field("sketch", "Sketch", sketchName(d, sketch), Field::Selection));
        out.append(field("profile", open ? "Open profile" : "Profile", QString::number(profile), Field::Selection));
        // CC-5: a closed profile extrudes as a capped solid or as a Tube wall around the fluid.
        if (kind == CommandKind::Extrude && !open)
            out.append(field("result", "Result", extrudeResults[isTube(e) ? 1 : 0], Field::Choice, extrudeResults));
        appendCommon(out, kind, d, e);
        if (kind == CommandKind::Extrude) {
            // D-207: a closed profile chooses its extent; the value row keeps the "distance" key.
            const int saved = extentIndex(e);
            if (!open)
                out.append(field("extent", "Extent", extentChoices()[saved], Field::Choice, extentChoices()));
            out.append(field("distance", extentValueLabels()[saved], extentDefault(e, saved)));
            out.append(field("symmetric", "Symmetric", e && e->symmetric ? "true" : "false", Field::Check));
            if (!open) {
                // Tube wall rows; CommandSession shows them only for that result.
                QString angle = "90";
                for (const auto &a : d.angles)
                    if (e && a.wall == e->id && fluidNameFor(d, a.fluid) == defaultFluidName(d))
                        angle = a.degrees;
                const QString gap = e ? e->dims.value("gap_constant", "1") : QString("1");
                out.append(field("display_length", "Display length", e ? e->dims.value("display_length") : QString()));
                out.append(field("contact_angle", "Contact angle (degrees)", angle));
                out.append(field("gap_energy", "Gap energy", gap.trimmed() == "0" ? "false" : "true", Field::Check));
                out.append(field("gap_constant", "Gap constant", gap.trimmed() == "0" ? QString("1") : gap));
            }
        } else {
            out.append(field("angle", "Angle (degrees)", e ? e->revolveDegrees : "360"));
            const bool pickedAxis = c.axisEntity >= 0 || !c.axisRef.isEmpty();
            const int axisEntity = pickedAxis || !e ? c.axisEntity : e->axisEntity;
            const Id ref = pickedAxis || !e ? c.axisRef : e->axisRef;
            const bool refAxis = axisEntity < 0 && !ref.isEmpty();
            const auto *axis = revolveAxis(d, ref);
            QStringList axisChoices = { sketchLineChoice };
            QString axisLabel;
            for (const auto &global : globalRevolveAxes()) {
                const QString label = globalAxisLabel(d, global);
                axisChoices.append(label);
                if (refAxis && axis == &global)
                    axisLabel = label;
            }
            for (const auto &a : d.axes) {
                axisChoices.append(a.name);
                if (refAxis && axis == &a)
                    axisLabel = a.name;
            }
            const QString choice = axisLabel.isEmpty() ? sketchLineChoice : axisLabel;
            const auto *source = byId(d.sketches, sketch);
            if (!refAxis && source)
                axisLabel = sketchLineDescription(*source, axisEntity).section(", ", 1);
            out.append(field("axis_source", "Axis", choice, Field::Choice, axisChoices));
            out.append(field("axis", "Pick in view", axisLabel, Field::Selection));
            const QStringList representations = wallRepresentationKeys();
            const QStringList choices = wallRepresentationLabels(isSplineSketch(d, sketch));
            const int selected = representations.indexOf(e ? e->wallSurface : QString("auto"));
            out.append(field("wall_representation", "Wall representation", choices.value(selected, choices.first()), Field::Choice, choices));
        }
        if (!open)
            appendOperation(out, d, e, kind == CommandKind::Extrude);
        appendOrigin(out, e);
        return out;
    }
    if (isFeatureKind(kind)) {
        for (const auto &spec : dimSpecs(kind)) {
            out.append(field(spec.key, spec.label, e ? e->dims.value(spec.key, spec.value) : spec.value));
        }
        appendCommon(out, kind, d, e);
        appendOrigin(out, e);
        return out;
    }
    switch (kind) {
    case CommandKind::Move:
        out.append(field("dx", "Move X", "0"));
        out.append(field("dy", "Move Y", "0"));
        out.append(field("dz", "Move Z", "0"));
        break;
    case CommandKind::Rotate:
        out.append(field("axis_x", "Axis X", "0"));
        out.append(field("axis_y", "Axis Y", "0"));
        out.append(field("axis_z", "Axis Z", "1"));
        out.append(field("degrees", "Angle (degrees)", "90"));
        break;
    case CommandKind::PlaceOnFace:
        out.append(field("moving", "Moving face", c.faces.size() > 0 ? QString::number(c.faces[0].index) : QString(), Field::Selection));
        out.append(field("target", "Target face", c.faces.size() > 1 ? QString::number(c.faces[1].index) : QString(), Field::Selection));
        break;
    case CommandKind::FillTank: {
        const Feature *tank = d.feature(c.feature);
        // FIX-012: editing a Revolve wall's fill starts from its values.
        const Feature *fill = d.feature(c.edited);
        const bool refill = fill && fill->dims.contains("fill_of");
        const FluidSpec *liquid = refill ? d.fluid(fill->fluid) : nullptr;
        out.append(field("tank", "Tank", tank ? tank->name : QString(), Field::Selection));
        out.append(field("fluid", "Fluid", liquid ? liquid->name : defaultFluidName(d), Field::Choice, fluidNames(d)));
        out.append(field("height", "Fill height", refill ? fill->dims.value("fill_height") : QString("0.5")));
        out.append(field("fraction", "Height is a fraction of the tank", refill && fill->dims.value("fill_fraction") != "true" ? "false" : "true", Field::Check));
        break;
    }
    case CommandKind::OffsetPlane: {
        const auto *p = byId(d.planes, c.edited);
        out.append(field("name", "Name", p ? p->name : QString("Plane %1").arg(d.planes.size() + 1)));
        out.append(field("base", "Parallel to", p ? p->base : "xy", Field::Choice, { "xy", "xz", "yz" }));
        out.append(field("offset", "Offset", p ? p->offset : "0"));
        break;
    }
    case CommandKind::Combine:
    case CommandKind::Pattern:
    case CommandKind::Split:
    case CommandKind::OffsetFace:
        out += modifyFields(kind, d, c);   // D-259 Tasks 24-27
        break;
    case CommandKind::Measure:
        out.append(field("first", "First face", c.faces.size() > 0 && c.faces[0].index >= 0 ? QString::number(c.faces[0].index) : QString(), Field::Selection));
        out.append(field("second", "Second face", c.faces.size() > 1 && c.faces[1].index >= 0 ? QString::number(c.faces[1].index) : QString(), Field::Selection));
        break;
    case CommandKind::ConvertFace: {
        // D-259: a freeform face offers only Fit as...
        out.append(field("target", "Convert to", convertTargetNames().value(0), Field::Choice, convertTargetNames()));
        out.append(field("name", "Name", "Face"));
        out.append(field("contact_angle", "Contact angle (degrees, walls)", "90"));
        break;
    }
    case CommandKind::FitFace:
        out.append(field("surface", "Fit as", "Plane", Field::Choice, {"Plane", "Cylinder", "Sphere", "Cone", "Torus"}));
        break;
    case CommandKind::SectionToSketch: {
        // D-259 Task 15: lengths in design units; the default tolerance is 0.05 mm, the snap 0.1 of the length unit.
        QStringList planes{"XY", "XZ", "YZ"};
        for (const auto &p : d.planes)
            planes << p.name;
        const double perUnit = toSI(Quantity::Length, effectiveUnits(d.units).length, 1);
        out.append(field("name", "Name", QString("Section %1").arg(d.sketches.size() + 1)));
        out.append(field("plane", "Plane", "XY", Field::Choice, planes));
        out.append(field("offset", "Offset", "0"));
        out.append(field("tolerance", "Fit tolerance", QString::number(5e-5 / perUnit, 'g', 6)));
        out.append(field("fit", "Fit to", "Lines and arcs", Field::Choice, {"Lines and arcs", "Lines, arcs and splines"}));
        out.append(field("snap", "Snap to", "0.1"));
        out.append(field("constraints", "Add constraints", "true", Field::Check));
        break;
    }
    case CommandKind::ConvertBody: {
        // D-259 Task 22: the default tolerance is 0.05 mm in design units.
        const double perUnit = toSI(Quantity::Length, effectiveUnits(d.units).length, 1);
        out.append(field("classify", "Classify as", "Detected", Field::Choice, {"Detected", "Axisymmetric", "Prismatic"}));
        out.append(field("surface", "Use surface", "Wetted", Field::Choice, {"Wetted", "Outer"}));
        out.append(field("tolerance", "Fit tolerance", QString::number(5e-5 / perUnit, 'g', 6)));
        out.append(field("name", "Name", "Converted wall"));
        break;
    }
    case CommandKind::Axis: {
        const auto *a = byId(d.axes, c.edited);
        out.append(field("name", "Name", a ? a->name : QString("Axis %1").arg(d.axes.size() + 1)));
        out.append(field("point_x", "Point X", a ? a->point.x : "0"));
        out.append(field("point_y", "Point Y", a ? a->point.y : "0"));
        out.append(field("point_z", "Point Z", a ? a->point.z : "0"));
        out.append(field("direction_x", "Direction X", a ? a->direction.x : "0"));
        out.append(field("direction_y", "Direction Y", a ? a->direction.y : "0"));
        out.append(field("direction_z", "Direction Z", a ? a->direction.z : "1"));
        break;
    }
    default:
        break;
    }
    return out;
}

namespace {
// D-259 Task 15: a plane section of the reference, fitted into a new sketch on that plane.
std::optional<FluidDesign> applySection(const FluidDesign &d, const Values &v, const CommandContext &c, QString *why)
{
    if (!c.section)
        return refuse(why, "Select a reference body to section");
    if (v.get("name").isEmpty())
        return refuse(why, "Name is empty");
    Sketch s;
    const QString plane = v.get("plane");
    if (plane == "XY" || plane == "XZ" || plane == "YZ") {
        s.plane = plane == "XY" ? SketchPlane::XY : plane == "XZ" ? SketchPlane::XZ : SketchPlane::YZ;
    } else {
        const ConstructionPlane *named = nullptr;
        for (const auto &p : d.planes)
            if (p.name == plane)
                named = &p;
        if (!named)
            return refuse(why, "Choose a plane");
        s.plane = named->base == "xz" ? SketchPlane::XZ : named->base == "yz" ? SketchPlane::YZ : SketchPlane::XY;
        s.planeRef = named->id;
    }
    s.offset = v.get("offset").isEmpty() ? QString("0") : v.get("offset");
    QString reason;
    const auto frame = sketchPlaneFrame(d, s, &reason);
    if (!frame)
        return refuse(why, "Offset: " + reason);
    Evaluator e(d);
    double tolerance = 0, snap = 0;
    if (!checkExpression(e, "Fit tolerance", v.get("tolerance"), false, &reason, &tolerance))
        return refuse(why, reason);
    if (!(tolerance > 0))
        return refuse(why, "Fit tolerance must be positive");
    if (!v.get("snap").isEmpty() && !checkExpression(e, "Snap to", v.get("snap"), false, &reason, &snap))
        return refuse(why, reason);
    if (snap < 0)
        return refuse(why, "Snap must be 0 (off) or positive");
    const double perUnit = toSI(Quantity::Length, effectiveUnits(d.units).length, 1);
    auto curves = c.section(*frame);
    for (auto &curve : curves)
        for (auto &p : curve)
            p /= perUnit;
    if (curves.isEmpty())
        return refuse(why, "The plane does not cut the reference");
    Cad::FitOptions options;
    options.tolerance = tolerance;
    options.splines = v.get("fit") == "Lines, arcs and splines";
    options.snap = snap;
    options.constraints = v.get("constraints") != "false";
    QString report;
    const Sketch fitted = Cad::fitSketch(curves, options, &report);
    if (fitted.entities.isEmpty())
        return refuse(why, "The section has no curve to fit");
    s.id = c.newId.isEmpty() ? fitted.id : c.newId;
    s.name = v.get("name");
    s.points = fitted.points;
    s.entities = fitted.entities;
    s.constraints = fitted.constraints;
    s.source = {c.feature, "section", plane};
    auto after = d;
    after.sketches << s;
    return after;
}
Values merged(const QVector<CommandField> &fields, const QMap<QString, QString> &given)
{
    Values v;
    for (const auto &f : fields) {
        v.map[f.key] = given.contains(f.key) ? given.value(f.key) : f.value;
    }
    return v;
}
std::optional<FluidDesign> finishFeature(const FluidDesign &before, FluidDesign after, Feature made, const CommandContext &c, QString *why)
{
    const int at = c.edited.isEmpty() ? -1 : [&] {
        for (int i = 0; i < after.features.size(); ++i) {
            if (after.features[i].id == c.edited) {
                return i;
            }
        }
        return -1;
    }();
    if (!c.edited.isEmpty() && at < 0) {
        return refuse(why, "The feature being edited no longer exists");
    }
    if (at >= 0) {
        made.id = after.features[at].id;
        after.features[at] = made;
    } else {
        made.id = c.newId.isEmpty() ? Authoring::newAuthorId() : c.newId;
        after.features.append(made);
    }
    QStringList problems;
    evaluate(after, &problems);
    const QString prefix = made.name + ":";
    for (const auto &p : problems) {
        if (p.startsWith(prefix)) {
            return refuse(why, p);
        }
    }
    Q_UNUSED(before);
    return after;
}
std::optional<FluidDesign> applyFeature(const FluidDesign &d, CommandKind kind, const Values &v, const CommandContext &c, QString *why)
{
    const Feature *old = editedFeature(d, c);
    Feature f = old ? *old : Feature();
    f.kind = featureKind(kind);
    f.name = v.get("name");
    if (f.name.isEmpty()) {
        return refuse(why, "Name is empty");
    }
    QString reason;
    const Evaluator evaluator(d);
    for (const auto &spec : dimSpecs(kind)) {
        const QString text = v.get(spec.key);
        const bool length = spec.key != "contact_angle" && spec.key != "low_aspect" && spec.key != "high_aspect";
        if (!checkExpression(evaluator, spec.label, text, length, &reason)) {
            return refuse(why, reason);
        }
        f.dims[spec.key] = text;
    }
    f.role = old && old->role == Role::Obstacle ? Role::Obstacle : fixedRole(kind);
    // A new curved tank wall needs CONVEX gap energy, or a wetting contact
    // line bunches and winds around the wall (doc/energies.htm, gap energy).
    if (!old && (kind == CommandKind::CylinderTank || kind == CommandKind::DomedTank))
        f.convex = true;
    if (hasRoleChoice(kind) && !findRole(v.get("role"), &f.role)) {
        return refuse(why, "Unknown role " + v.get("role"));
    }
    if (v.map.contains("fluid")) {
        if (f.role == Role::Liquid || f.role == Role::Gas) {
            if (!findFluid(d, v.get("fluid"), &f.fluid)) {
                return refuse(why, "Choose a fluid");
            }
        } else {
            f.fluid = Id();
        }
    }
    const QString keys[3] = { "origin_x", "origin_y", "origin_z" };
    QString* targets[3] = { &f.origin.x, &f.origin.y, &f.origin.z };
    for (int i = 0; i < 3; ++i) {
        if (!checkExpression(evaluator, "Origin", v.get(keys[i]), true, &reason)) {
            return refuse(why, reason);
        }
        *targets[i] = v.get(keys[i]);
    }
    return finishFeature(d, d, f, c, why);
}
std::optional<FluidDesign> applySweep(const FluidDesign &d, CommandKind kind, const Values &v, const CommandContext &c, QString *why)
{
    const Feature *old = editedFeature(d, c);
    Feature f = old ? *old : Feature();
    f.kind = featureKind(kind);
    f.name = v.get("name");
    if (f.name.isEmpty()) {
        return refuse(why, "Name is empty");
    }
    if (!old || !c.sketch.isEmpty()) {
        f.sketch = c.sketch;
        f.dims["profile_index"] = QString::number(c.profileIndex);
        f.profileOpen = c.profileOpen;
    }
    if (!old) {
        f.axisEntity = c.axisEntity;
        f.axisRef = c.axisRef;
    }
    if (kind == CommandKind::Revolve) {
        const QString representation = wallRepresentationKey(v.get("wall_representation"));
        if (representation.isEmpty())
            return refuse(why, "Unknown wall representation");
        f.wallSurface = representation;
        f.axisRef = revolveAxisRef(d, v.get("axis_source"));
        if (!f.axisRef.isEmpty()) {
            f.axisEntity = -1;
        } else {
            f.axisEntity = c.axisEntity >= 0 ? c.axisEntity : old ? old->axisEntity : -1;
        }
    }
    if (!byId(d.sketches, f.sketch)) {
        return refuse(why, "Choose a sketch profile");
    }
    if (!findRole(v.get("role"), &f.role)) {
        return refuse(why, "Unknown role " + v.get("role"));
    }
    if (f.role == Role::Liquid || f.role == Role::Gas) {
        if (!findFluid(d, v.get("fluid"), &f.fluid)) {
            return refuse(why, "Choose a fluid");
        }
    } else {
        f.fluid = Id();
    }
    const bool tube = kind == CommandKind::Extrude && !f.profileOpen && v.get("result") == extrudeResults[1];
    if (kind == CommandKind::Extrude && !f.profileOpen && !extrudeResults.contains(v.get("result")))
        return refuse(why, "Unknown result " + v.get("result"));
    if (tube) {
        f.role = Role::Wall;
        f.fluid = Id();
        f.dims["tube"] = "inside";
    } else if (kind == CommandKind::Extrude) {
        for (const QString key : {"tube", "display_length", "gap_constant"})
            f.dims.remove(key);
    }
    if (f.profileOpen && !openProfileRole(f.role)) {
        return refuse(why, "An open profile makes a surface; use Wall or Pinned edge");
    }
    QString reason;
    const Evaluator evaluator(d);
    double value = 0;
    if (kind == CommandKind::Extrude) {
        const int mode = v.map.contains("extent") ? extentChoices().indexOf(v.get("extent")) : 0;
        if (mode < 0) {
            return refuse(why, "Unknown extent " + v.get("extent"));
        }
        if (mode == 3 && !tube)
            return refuse(why, "Through all needs the Tube wall result");
        if (tube && mode >= 5)
            return refuse(why, "A Tube wall cannot extend up to a face");
        if (tube && (mode == 1 || mode == 2))
            return refuse(why, "A Tube wall extends by a distance or through all");
        if (mode == 3) {
            f.dims["extent"] = "infinite";
            f.dims.remove("extent_value");
            const QString length = v.get("display_length").trimmed();
            if (length.isEmpty()) {
                f.dims.remove("display_length");
            } else {
                if (!checkExpression(evaluator, "Display length", length, true, &reason, &value))
                    return refuse(why, reason);
                if (!(value > 0))
                    return refuse(why, "Display length must be positive");
                f.dims["display_length"] = length;
            }
        } else if (mode == 0 || mode == 4) {
            if (!checkExpression(evaluator, "Distance", v.get("distance"), true, &reason, &value)) {
                return refuse(why, reason);
            }
            if (value == 0 || (mode == 4 && !(value > 0))) {
                return refuse(why, mode == 4 ? "Distance each side must be positive" : "Distance must not be zero");
            }
            f.distance = v.get("distance");
            f.dims.remove("extent_value");
            if (mode == 4)
                f.dims["extent"] = "two";
            else
                f.dims.remove("extent");
        } else if (mode == 5 || mode == 6) {
            // D-259 Task 17: the extent ends on a planar face, resolved when evaluated.
            if (f.profileOpen)
                return refuse(why, extentChoices()[mode] + " needs a closed profile");
            f.dims["extent"] = extentKeys[mode];
            f.dims.remove("extent_value");
            if (mode == 5) {
                const QString text = v.get("extent_to").trimmed();
                const QString name = text.section(':', 0, -2).trimmed();
                bool number = false;
                const int face = text.section(':', -1).trimmed().toInt(&number);
                const Feature *target = nullptr;
                for (const auto &g : d.features)
                    if (g.name == name && g.id != f.id)
                        target = &g;
                if (!target || !number || face < 0)
                    return refuse(why, "Up to face needs a face as feature:index, for example Tank:0");
                f.extentTo = target->id + ":" + QString::number(face);
            }
        } else {
            // Volume and fill never go into Feature::distance; no silent conversion to Distance.
            const QString label = extentValueLabels()[mode];
            if (f.profileOpen) {
                return refuse(why, label + " needs a closed profile; choose Distance");
            }
            if (f.role != Role::Gas) {
                return refuse(why, extentChoices()[mode] + " extent needs the Gas role; set Role to Gas or choose Distance");
            }
            if (!checkExpression(evaluator, label, v.get("distance"), false, &reason, &value)) {
                return refuse(why, reason);
            }
            if (mode == 1 && !(value > 0 && std::isfinite(value))) {
                return refuse(why, "Gas volume must be positive and finite");
            }
            if (mode == 2 && !(value > 0 && value < 1)) {
                return refuse(why, "Liquid fill fraction must be strictly between 0 and 1");
            }
            f.dims["extent"] = extentKeys[mode];
            f.dims["extent_value"] = v.get("distance");
        }
        if (mode != 3)
            f.dims.remove("display_length");
        if (mode != 5)
            f.extentTo.clear();
        f.symmetric = v.get("symmetric") == "true";
        if (tube) {
            // CC-21: off writes 0 (the gap_off warning); the default 1 is not written.
            if (v.get("gap_energy") != "true") {
                f.dims["gap_constant"] = "0";
            } else {
                if (!checkExpression(evaluator, "Gap constant", v.get("gap_constant"), false, &reason, &value))
                    return refuse(why, reason);
                if (!(value > 0))
                    return refuse(why, "Gap constant must be positive; clear Gap energy to switch it off");
                if (v.get("gap_constant").trimmed() == "1") f.dims.remove("gap_constant"); else f.dims["gap_constant"] = v.get("gap_constant").trimmed();
            }
            if (!checkExpression(evaluator, "Contact angle", v.get("contact_angle"), false, &reason, &value))
                return refuse(why, reason);
            if (!(value >= 0 && value <= 180))
                return refuse(why, "Contact angle must be between 0 and 180 degrees");
        }
    } else {
        if (!checkExpression(evaluator, "Angle", v.get("angle"), false, &reason, &value)) {
            return refuse(why, reason);
        }
        if (!(value > 0 && value <= 360)) {
            return refuse(why, "Angle must be greater than 0 and at most 360 degrees");
        }
        f.revolveDegrees = v.get("angle");
        if (f.axisEntity < 0 && f.axisRef.isEmpty()) {
            return refuse(why, "Choose a revolve axis");
        }
        if (f.axisEntity < 0 && !revolveAxis(d, f.axisRef)) {
            return refuse(why, "The construction axis no longer exists");
        }
    }
    if (!f.profileOpen && v.map.contains("operation")) {
        // D-259 Task 17: Operation, Target and the hole rim of a Cut.
        const int op = operationChoices.indexOf(v.get("operation"));
        if (op < 0)
            return refuse(why, "Unknown operation " + v.get("operation"));
        f.operation = operationKeys[op];
        f.targets.clear();
        if (op > 0) {
            for (const auto &part : v.get("targets").split(',', Qt::SkipEmptyParts)) {
                const QString name = part.trimmed();
                const Feature *target = nullptr;
                for (const auto &g : d.features)
                    if (g.name == name && g.id != f.id)
                        target = &g;
                if (!target)
                    return refuse(why, "No body named " + name + " to " + v.get("operation").toLower());
                f.targets << target->id;
            }
        }
        const int rim = rimChoices.indexOf(v.get("rim"));
        if (rim < 0)
            return refuse(why, "Unknown hole rim " + v.get("rim"));
        f.rim = op == 2 ? rimKeys[rim] : QString("seal");
        f.dims.remove("bore_angle");
        if (op == 2 && rim == 2) {
            if (!checkExpression(evaluator, "Bore contact angle", v.get("bore_angle"), false, &reason, &value))
                return refuse(why, reason);
            if (!(value >= 0 && value <= 180))
                return refuse(why, "Bore contact angle must be between 0 and 180 degrees");
            if (v.get("bore_angle").trimmed() != "90")
                f.dims["bore_angle"] = v.get("bore_angle").trimmed();
        }
    }
    const QString keys[3] = { "origin_x", "origin_y", "origin_z" };
    QString *targets[3] = { &f.origin.x, &f.origin.y, &f.origin.z };
    for (int i = 0; i < 3; ++i) {
        if (!checkExpression(evaluator, "Origin", v.get(keys[i]), true, &reason)) {
            return refuse(why, reason);
        }
        *targets[i] = v.get(keys[i]);
    }
    auto after = finishFeature(d, d, f, c, why);
    if (after && tube) {
        // The angle belongs to the design's liquid on this wall.
        const Id wall = c.edited.isEmpty() ? after->features.last().id : c.edited;
        Id liquid;
        findFluid(*after, defaultFluidName(*after), &liquid);
        if (!liquid.isEmpty()) {
            bool found = false;
            for (auto &a : after->angles)
                if (a.wall == wall && a.fluid == liquid) { a.degrees = v.get("contact_angle"); found = true; }
            if (!found)
                after->angles.append({liquid, wall, v.get("contact_angle")});
        }
    }
    return after;
}
}

std::optional<FluidDesign> applyCommand(const FluidDesign &before, CommandKind kind, const QMap<QString, QString> &values,
                                        const CommandContext &c, QString *why)
{
    if (kind == CommandKind::Measure) {
        return refuse(why, "Measure does not change the design");
    }
    auto given = values;
    // A caller that changes only the Extent gets that mode's value, not the saved mode's.
    if (kind == CommandKind::Extrude && given.contains("extent") && !given.contains("distance")) {
        const int mode = extentChoices().indexOf(given.value("extent").trimmed());
        if (mode >= 0)
            given["distance"] = extentDefault(editedFeature(before, c), mode);
    }
    const Values v = merged(commandFields(kind, before, c), given);
    switch (kind) {
    case CommandKind::Extrude:
    case CommandKind::Revolve: return applySweep(before, kind, v, c, why);
    case CommandKind::Move: return applyMove(before, v, c, why);
    case CommandKind::Rotate: return applyRotate(before, v, c, why);
    case CommandKind::PlaceOnFace: return applyPlace(before, c, why);
    case CommandKind::FillTank: return applyFill(before, v, c, why);
    case CommandKind::OffsetPlane: return applyPlane(before, v, c, why);
    case CommandKind::Axis: return applyAxis(before, v, c, why);
    case CommandKind::ConvertFace: {
        const auto target = convertTarget(v.get("target"));
        if (!target)
            return refuse(why, "Choose what the faces become");
        return convertFaces(before, c.feature, c.sourceFaces, *target, v.get("name"), v.get("contact_angle"), why);
    }
    case CommandKind::FitFace:
        return refuse(why, "Fit as changes the reference's recognised face, not the design");
    case CommandKind::SectionToSketch: return applySection(before, v, c, why);
    case CommandKind::ConvertBody:
        if (!c.convertBody)
            return refuse(why, "Select a reference body to convert");
        return c.convertBody(before, v.map, why);
    case CommandKind::Combine: return applyCombine(before, v, c, why);
    case CommandKind::Pattern: return applyPattern(before, v, c, why);
    case CommandKind::Split: return applySplit(before, v, c, why);
    case CommandKind::OffsetFace: return applyOffsetFace(before, v, c, why);
    default: return applyFeature(before, kind, v, c, why);
    }
}
}
