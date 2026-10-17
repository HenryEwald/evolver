#include "commandhandles.h"
#include "evaluator.h"
#include "profiles.h"
#include "sketchgeom.h"
#include "units.h"
#include "vecmath.h"
#include <cmath>

namespace Fluid {
// The full extrusion length in SI of a volume or fill extent: the net profile
// area comes from the same feature extruded by one length unit.
static std::optional<double> extrudeExtentLengthOf(const FluidDesign &design, const Feature &feature, const Evaluator &evaluator)
{
    Feature unitExtrusion = feature;
    unitExtrusion.dims.remove("extent");
    unitExtrusion.dims.remove("extent_value");
    unitExtrusion.distance = "1";
    unitExtrusion.symmetric = false;
    QStringList errors;
    const auto solid = sketchSolid(design, unitExtrusion, evaluator, &errors);
    const double unit = toSI(Quantity::Length, effectiveUnits(design.units).length, 1);
    if (!solid || !(unit > 0))
        return std::nullopt;
    return extrudeExtentLength(design, feature, evaluator, solid->volume / unit, nullptr);
}

double draggedHandleValue(const CommandHandle &handle, double displacement)
{
    if (!std::isfinite(displacement) || handle.factor <= 0)
        return handle.value;
    return qBound(handle.minimum, handle.value + displacement / handle.factor, handle.maximum);
}

QVector<CommandHandle> commandHandles(CommandKind kind, const FluidDesign &design, const CommandContext &context)
{
    QVector<CommandHandle> handles;
    Evaluator evaluator(design);
    const double scale = toSI(Quantity::Length, Fluid::effectiveUnits(design.units).length, 1);
    const Feature *feature = design.feature(context.edited.isEmpty() ? context.newId : context.edited);
    if (!feature || feature->suppressed)
        return handles;
    const Vec3 origin{evaluator.length(feature->origin.x, nullptr).value_or(0),
                      evaluator.length(feature->origin.y, nullptr).value_or(0),
                      evaluator.length(feature->origin.z, nullptr).value_or(0)};
    const Vec3 axis = unit({evaluator.value(feature->rotationAxis.x, nullptr).value_or(0),
                           evaluator.value(feature->rotationAxis.y, nullptr).value_or(0),
                           evaluator.value(feature->rotationAxis.z, nullptr).value_or(1)});
    const double angle = evaluator.value(feature->rotationDegrees, nullptr).value_or(0) * M_PI / 180;
    const auto rotate = [&](Vec3 p) {
        return p * std::cos(angle) + cross(axis, p) * std::sin(angle) + axis * (dot(axis, p) * (1 - std::cos(angle)));
    };
    const auto linear = [&](const QString &key, const QString &label, Vec3 anchor, Vec3 direction, double value, double factor = 1) {
        if (!std::isfinite(value))
            return;
        CommandHandle handle;
        handle.key = key;
        handle.label = label;
        handle.anchor = rotate(anchor) + origin;
        handle.direction = rotate(direction);
        handle.value = value;
        handle.factor = factor;
        handle.minimum = scale * 1e-6;
        handles.append(handle);
    };
    if (kind == CommandKind::Extrude || kind == CommandKind::Revolve) {
        const Sketch *source = nullptr;
        for (const auto &sketch : design.sketches)
            if (sketch.id == feature->sketch)
                source = &sketch;
        QString why;
        const auto basis = source ? sketchPlaneFrame(design, *source, &why) : std::nullopt;
        if (!basis)
            return handles;
        QStringList errors;
        QVector<ProfileSegment> segments;
        const int index = feature->dims.value("profile_index", "0").toInt();
        if (feature->profileOpen) {
            const auto chains = openChains(*source, &errors);
            if (index >= 0 && index < chains.size())
                segments = chains[index];
        } else {
            const auto loops = profiles(*source, &errors);
            if (index >= 0 && index < loops.size())
                segments = loops[index].outer;
        }
        QVector<Vec3> points;
        for (const auto &segment : segments)
            for (int i = 0; i < 16; ++i) {
                const auto p = profilePoint(segment, double(i) / 16);
                points.append(basis->origin + basis->eu * (p.x() * scale) + basis->ev * (p.y() * scale));
            }
        if (points.isEmpty())
            return handles;
        Vec3 centre;
        for (const auto &point : points)
            centre = centre + point;
        centre = centre * (1.0 / points.size());
        if (kind == CommandKind::Extrude) {
            if (feature->dims.value("extent", "distance") == "distance") {
                linear("distance", "Distance", centre, basis->n, evaluator.length(feature->distance, nullptr).value_or(0), feature->symmetric ? 0.5 : 1);
                return handles;
            }
            // Volume and fill extents (D-207): the handle shows the computed length
            // but cannot be dragged; CommandSession::beginHandle refuses it too.
            if (const auto length = extrudeExtentLengthOf(design, *feature, evaluator)) {
                linear("distance", "Change the extent value in the dialog", centre, basis->n, *length, feature->symmetric ? 0.5 : 1);
                if (!handles.isEmpty() && handles.last().key == "distance")
                    handles.last().minimum = handles.last().maximum = *length;
            }
            return handles;
        }
        Vec3 axisPoint, axisDirection;
        if (!feature->axisRef.isEmpty() && feature->axisEntity < 0) {
            const ConstructionAxis *construction = nullptr;
            for (const auto &candidate : design.axes)
                if (candidate.id == feature->axisRef)
                    construction = &candidate;
            if (!construction)
                return handles;
            axisPoint = {evaluator.length(construction->point.x, nullptr).value_or(0),
                         evaluator.length(construction->point.y, nullptr).value_or(0),
                         evaluator.length(construction->point.z, nullptr).value_or(0)};
            axisDirection = unit({evaluator.value(construction->direction.x, nullptr).value_or(0),
                                  evaluator.value(construction->direction.y, nullptr).value_or(0),
                                  evaluator.value(construction->direction.z, nullptr).value_or(0)});
        } else {
            const auto *line = findEntity(*source, feature->axisEntity);
            if (!line || line->kind != EntityKind::Line)
                return handles;
            const auto a = pointAt(*source, line->a);
            const auto b = pointAt(*source, line->b);
            axisPoint = basis->origin + basis->eu * (a.x() * scale) + basis->ev * (a.y() * scale);
            axisDirection = unit(basis->eu * (b.x() - a.x()) + basis->ev * (b.y() - a.y()));
        }
        Vec3 radial;
        for (const auto &point : points) {
            const auto delta = point - axisPoint;
            const auto candidate = delta - axisDirection * dot(delta, axisDirection);
            if (norm(candidate) > norm(radial))
                radial = candidate;
        }
        CommandHandle handle;
        handle.key = "angle";
        handle.label = "Angle";
        handle.anchor = rotate(axisPoint + axisDirection * dot(centre - axisPoint, axisDirection)) + origin;
        handle.direction = rotate(axisDirection);
        handle.radial = rotate(radial);
        handle.value = evaluator.value(feature->revolveDegrees, nullptr).value_or(360);
        handle.angular = true;
        handle.minimum = 0.01;
        handle.maximum = 360;
        if (norm(radial) > 0)
            handles.append(handle);
        return handles;
    }
    const auto dimension = [&](QString key) { return evaluator.length(feature->dims.value(key), nullptr).value_or(0); };
    const bool box = kind == CommandKind::Box || kind == CommandKind::BoxTank || kind == CommandKind::Plate;
    const bool cylinder = kind == CommandKind::Cylinder || kind == CommandKind::CylinderTank || kind == CommandKind::Rod;
    const double height = dimension(kind == CommandKind::Plate ? "thickness" : "height");
    if (box) {
        linear("width", "Width", {0, 0, kind == CommandKind::Plate ? 0 : height}, {1, 0, 0}, dimension("width"), 0.5);
        linear("depth", "Depth", {0, 0, kind == CommandKind::Plate ? 0 : height}, {0, 1, 0}, dimension("depth"), 0.5);
        linear(kind == CommandKind::Plate ? "thickness" : "height", kind == CommandKind::Plate ? "Thickness" : "Height", {}, {0, 0, kind == CommandKind::Plate ? -1.0 : 1.0}, height);
    }
    if (cylinder) {
        linear("radius", "Radius", {0, 0, height}, {1, 0, 0}, dimension("radius"));
        linear("height", "Height", {}, {0, 0, 1}, height);
    }
    if (kind == CommandKind::Sphere || kind == CommandKind::Ring || kind == CommandKind::SphericalCap)
        linear("radius", "Radius", {}, {1, 0, 0}, dimension("radius"));
    if (kind == CommandKind::CylinderTank)
        linear("wall", "Wall thickness", {dimension("radius"), 0, height * 0.5}, {1, 0, 0}, dimension("wall"));
    if (kind == CommandKind::BoxTank)
        linear("wall", "Wall thickness", {dimension("width") * 0.5, 0, height * 0.5}, {1, 0, 0}, dimension("wall"));
    return handles;
}
}
