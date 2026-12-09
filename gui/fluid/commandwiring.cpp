#include "commandwiring.h"
#include "geometry.h"
#include "profiles.h"
#include "units.h"
#include "sketchgeom.h"
#include <QLineF>
#include <cmath>
#include <QHash>
namespace Fluid {
namespace {
const Sketch *sketchById(const FluidDesign &d, const Id &id)
{
    for (const auto &s : d.sketches) {
        if (s.id == id)
            return &s;
    }
    return nullptr;
}
// FIX-012: a full Revolve wall (a converted vessel) fills like a tank.
bool isTank(const Feature &f)
{
    return f.kind == FeatureKind::CylinderTank || f.kind == FeatureKind::BoxTank || (f.kind == FeatureKind::Revolve && fillableWall(f));
}
bool takesFeature(CommandKind kind)
{
    return kind == CommandKind::Move || kind == CommandKind::Rotate || kind == CommandKind::PlaceOnFace || kind == CommandKind::FillTank
        || kind == CommandKind::Combine || kind == CommandKind::Pattern || kind == CommandKind::Split || kind == CommandKind::OffsetFace;
}
bool isSweep(CommandKind kind)
{
    return kind == CommandKind::Extrude || kind == CommandKind::Revolve;
}
// The first profile of the sketch; an open chain when it has no closed profile.
void useSketch(CommandKind kind, const FluidDesign &d, CommandContext &c, const Id &id, int profileIndex)
{
    c.sketch = id;
    c.profileIndex = profileIndex;
    c.profileOpen = false;
    const Sketch *sketch = sketchById(d, id);
    if (!sketch)
        return;
    QStringList errors;
    if (profiles(*sketch, &errors).isEmpty() && !openChains(*sketch, &errors).isEmpty())
        c.profileOpen = true;
    if (kind != CommandKind::Revolve || c.axisEntity >= 0 || !c.axisRef.isEmpty())
        return;
    for (const auto &entity : sketch->entities) {
        if (entity.construction && entity.kind == EntityKind::Line) {
            c.axisEntity = entity.id;
            return;
        }
    }
}
}

std::optional<CommandKind> commandForAction(const QString &id)
{
    static const QHash<QString, CommandKind> map = {
        { "design.create_0", CommandKind::Box }, { "design.create_1", CommandKind::Cylinder },
        { "design.create_2", CommandKind::Sphere }, { "design.create_3", CommandKind::SphericalCap },
        { "design.create_4", CommandKind::Plate }, { "design.create_5", CommandKind::Rod },
        { "design.create_6", CommandKind::Ring }, { "design.create_7", CommandKind::CylinderTank },
        { "design.create_8", CommandKind::BoxTank }, { "design.create_9", CommandKind::Extrude },
        { "design.create_10", CommandKind::Revolve }, { "design.move", CommandKind::Move },
        { "design.create_domed_tank", CommandKind::DomedTank },
        { "design.rotate", CommandKind::Rotate }, { "design.place", CommandKind::PlaceOnFace },
        { "design.fill_tank", CommandKind::FillTank }, { "design.offset_plane", CommandKind::OffsetPlane },
        { "design.axis", CommandKind::Axis }, { "design.measure", CommandKind::Measure },
        { "design.combine", CommandKind::Combine }, { "design.pattern", CommandKind::Pattern },
        { "design.split", CommandKind::Split }, { "design.offset_face", CommandKind::OffsetFace } };   // D-259 Tasks 24-27
    if (!map.contains(id))
        return std::nullopt;
    return map.value(id);
}

CommandKind commandForFeature(FeatureKind kind)
{
    if (kind == FeatureKind::DomedTank)
        return CommandKind::DomedTank;
    static const CommandKind map[] = { CommandKind::Box, CommandKind::Cylinder, CommandKind::Sphere, CommandKind::SphericalCap,
        CommandKind::Plate, CommandKind::Rod, CommandKind::Ring, CommandKind::CylinderTank, CommandKind::BoxTank,
        CommandKind::Extrude, CommandKind::Revolve };
    return map[int(kind)];
}

CommandContext editContext(const FluidDesign &d, const Id &id)
{
    CommandContext c;
    const Feature *f = d.feature(id);
    if (!f)
        return c;
    c.edited = id;
    if (f->kind != FeatureKind::Extrude && f->kind != FeatureKind::Revolve)
        return c;
    c.sketch = f->sketch;
    c.profileIndex = f->dims.value("profile_index", "0").toInt();
    c.profileOpen = f->profileOpen;
    c.axisEntity = f->axisEntity;
    c.axisRef = f->axisRef;
    return c;
}

CommandContext initialContext(CommandKind kind, const FluidDesign &d, const Id &selection, int profileIndex)
{
    CommandContext c;
    if (isSweep(kind)) {
        if (sketchById(d, selection))
            useSketch(kind, d, c, selection, profileIndex);
        return c;
    }
    if (!takesFeature(kind))
        return c;
    const Feature *selected = d.feature(selection);
    if (selected && (kind != CommandKind::FillTank || isTank(*selected)))
        c.feature = selected->id;
    if (kind == CommandKind::FillTank && c.feature.isEmpty()) {
        for (const auto &f : d.features) {
            if (isTank(f)) {
                c.feature = f.id;
                break;
            }
        }
    }
    return c;
}

std::optional<CommandContext> routePick(CommandKind kind, const QString &key, const FluidDesign &d, const CommandContext &context,
                                        const PickedFace &pick, QString *why)
{
    auto refuse = [&](const QString &text) {
        if (why)
            *why = text;
        return std::optional<CommandContext>();
    };
    CommandContext c = context;
    if (isSweep(kind) && (key == "sketch" || key == "profile") && sketchById(d, pick.feature)) {
        useSketch(kind, d, c, pick.feature, 0);
        return c;
    }
    if (kind == CommandKind::Revolve && key == "axis") {
        const auto *sketch = sketchById(d, c.sketch);
        const auto *line = sketch ? findEntity(*sketch, pick.index) : nullptr;
        if (!sketch || pick.feature != sketch->id || !line || line->kind != EntityKind::Line)
            return refuse("Pick a line of the source sketch");
        c.axisEntity = line->id;
        c.axisRef.clear();
        return c;
    }
    if (pick.index < 0 || !d.feature(pick.feature))
        return refuse("Pick a face of a design feature");
    if (kind == CommandKind::PlaceOnFace && key == "moving") {
        if (!c.feature.isEmpty() && pick.feature != c.feature)
            return refuse("The moving face must belong to the selected feature");
        c.feature = pick.feature;
        if (c.faces.isEmpty())
            c.faces.append(pick);
        else
            c.faces[0] = pick;
        return c;
    }
    if (kind == CommandKind::PlaceOnFace && key == "target") {
        if (c.faces.isEmpty() || c.faces[0].index < 0)
            return refuse("Pick the moving face first");
        if (pick.feature == c.feature)
            return refuse("The target face must belong to another feature");
        c.faces.resize(2);
        c.faces[1] = pick;
        return c;
    }
    if (kind == CommandKind::Measure && (key == "first" || key == "second")) {
        const int at = key == "first" ? 0 : 1;
        if (c.faces.size() <= at)
            c.faces.resize(at + 1);
        c.faces[at] = pick;
        return c;
    }
    if (kind == CommandKind::FillTank && key == "tank") {
        const Feature *tank = d.feature(pick.feature);
        if (!tank || !isTank(*tank))
            return refuse("Pick a face of a tank");
        c.feature = pick.feature;
        return c;
    }
    if (takesFeature(kind) && key == "tank")
        return refuse("This command has no tank");
    return refuse("Choose this in the Browser");
}

std::optional<CommandContext> routeBrowserSelection(CommandKind kind, const FluidDesign &d, const CommandContext &context, const Id &selected,
                                                    int profileIndex)
{
    CommandContext c = context;
    if (isSweep(kind) && sketchById(d, selected)) {
        c.axisEntity = -1;
        c.axisRef.clear();
        useSketch(kind, d, c, selected, profileIndex);
        return c;
    }
    const Feature *feature = d.feature(selected);
    if (!feature || !takesFeature(kind) || (kind == CommandKind::FillTank && !isTank(*feature)))
        return std::nullopt;
    if (c.feature != feature->id)
        c.faces.clear();
    c.feature = feature->id;
    return c;
}

QVector<PickedFace> highlightedFaces(CommandKind kind, const CommandContext &c)
{
    QVector<PickedFace> out;
    for (const auto &face : c.faces) {
        if (face.index >= 0)
            out.append(face);
    }
    if (kind == CommandKind::FillTank && !c.feature.isEmpty())
        out.append({ c.feature, -1 });
    return out;
}

std::optional<Measurement> measureSelected(const FluidDesign &d, const CommandContext &c, QString *why)
{
    if (c.faces.size() < 2 || c.faces[0].index < 0 || c.faces[1].index < 0) {
        if (why)
            *why = "Pick two faces";
        return std::nullopt;
    }
    QStringList problems;
    const auto solids = evaluate(d, &problems);
    const Face *found[2] = { nullptr, nullptr };
    for (const auto &solid : solids) {
        for (const auto &face : solid.faces) {
            for (int i = 0; i < 2; ++i) {
                if (face.feature == c.faces[i].feature && face.index == c.faces[i].index)
                    found[i] = &face;
            }
        }
    }
    if (!found[0] || !found[1]) {
        if (why)
            *why = "A picked face is no longer in the design";
        return std::nullopt;
    }
    return measureFaces(*found[0], *found[1]);
}

QString describeMeasurement(const Measurement &m, const FluidDesign &d)
{
    const QString length = effectiveUnits(d.units).length;
    auto distance = [&](double v) { return QString::number(fromSI(Quantity::Length, length, v), 'g', 6) + " " + length; };
    auto area = [&](double v) { return QString::number(fromSI(Quantity::Area, length, v), 'g', 6) + " " + length + "^2"; };
    return "Centroid distance " + distance(m.centroidDistance) + "\nClosest distance " + distance(m.closestDistance)
        + "\nAngle between normals " + QString::number(m.angleDegrees, 'g', 6) + " deg\nArea A " + area(m.areaA) + "\nArea B " + area(m.areaB);
}

QString sketchLineDescription(const Sketch &sketch, int entity)
{
    const auto *line = findEntity(sketch, entity);
    if (!line || line->kind != EntityKind::Line)
        return {};
    const auto a = pointAt(sketch, line->a);
    const auto b = pointAt(sketch, line->b);
    const auto delta = b - a;
    const double length = QLineF(a, b).length();
    const double tolerance = length * 1e-9;
    const QString direction = std::fabs(delta.x()) <= tolerance ? "vertical" : std::fabs(delta.y()) <= tolerance ? "horizontal" : QString::number(std::atan2(delta.y(), delta.x()) * 180 / M_PI, 'g', 6) + " deg";
    return (line->construction ? QString("Construction line") : QString("Line")) + ", " + QString::number(length, 'g', 6) + " long, " + direction;
}
}
