#include "seedmesh.h"
#include "evaluator.h"
#include "vecmath.h"
#include <array>
#include <limits>
namespace Fluid {
QStringList seedMeshErrors(const FluidDesign &design)
{
    QStringList errors;
    int bodies = 0;
    for (const auto &feature : design.features)
        if (!feature.suppressed && (feature.role == Role::Liquid || feature.role == Role::Gas))
            ++bodies;
    Evaluator evaluator(design);
    for (const auto &feature : design.features) {
        if (feature.suppressed || !feature.dims.contains("seed_mesh"))
            continue;
        auto refuse = [&](const QString &why) { errors.append(feature.name + ": seed_mesh " + why); };
        if (feature.dims.value("seed_mesh") != "cube") {
            refuse("must be cube when specified");
            continue;
        }
        if ((feature.role != Role::Liquid && feature.role != Role::Gas) || feature.kind != FeatureKind::Sphere
            || !feature.sketch.isEmpty() || feature.profileOpen || bodies != 1) {
            refuse("cube requires one exclusive closed Sphere volume body");
            continue;
        }
        if (design.mesh.order != "linear")
            refuse("cube requires linear elements");
        for (const auto &other : design.features) {
            if (other.suppressed)
                continue;
            if (other.role == Role::PinnedEdge || other.role == Role::Constraint
                || other.role == Role::BoundaryCurve || other.role == Role::Film)
                refuse("cube cannot compose pinned, constraint, boundary-curve or film geometry");
            if (other.role != Role::Wall)
                continue;
            QString expression = "90";
            for (const auto &angle : design.angles)
                if (angle.fluid == feature.fluid && angle.wall == other.id)
                    expression = angle.degrees;
            QString why;
            const auto angle = evaluator.value(expression, &why);
            if (!angle || *angle != 0)
                refuse("cube requires film-separated walls (contact angle 0)");
        }
    }
    errors.removeDuplicates();
    return errors;
}
SurfaceMesh cubeSeedMesh(const Solid &solid, const Feature &feature, const FluidDesign &design, QStringList *errors)
{
    SurfaceMesh mesh;
    auto refuse = [&](const QString &why) {
        if (errors)
            errors->append(feature.name + ": cube seed " + why);
    };
    if (solid.faces.size() != 1 || solid.faces[0].surface.type != SurfaceType::Sphere
        || !solid.faces[0].loops.isEmpty() || !solid.joined.isEmpty() || !(solid.volume > 0)
        || !std::isfinite(solid.volume)) {
        refuse("requires one finite closed sphere with positive target volume");
        return mesh;
    }
    Evaluator evaluator(design);
    QString why;
    auto value = [&](const QString &expression) {
        const auto result = evaluator.value(expression, &why);
        return result.value_or(NAN);
    };
    Vec3 axis{value(feature.rotationAxis.x), value(feature.rotationAxis.y), value(feature.rotationAxis.z)};
    const double axisLength = std::hypot(axis.x, axis.y, axis.z);
    const double angle = value(feature.rotationDegrees) * std::acos(-1.0) / 180;
    const double half = std::cbrt(solid.volume) / 2;
    const Vec3 centre = solid.faces[0].surface.point;
    if (!(axisLength > 0) || !std::isfinite(axisLength) || !std::isfinite(angle)
        || !std::isfinite(std::hypot(centre.x, centre.y, centre.z)) || !(half > 0)) {
        refuse("requires finite placement and a nonzero rotation axis");
        return mesh;
    }
    axis = {axis.x / axisLength, axis.y / axisLength, axis.z / axisLength};
    const std::array<Vec3, 8> corners{{{-half, -half, -half}, {half, -half, -half},
        {half, half, -half}, {-half, half, -half}, {-half, -half, half}, {half, -half, half},
        {half, half, half}, {-half, half, half}}};
    for (const auto &corner : corners) {
        const auto rotated = corner * std::cos(angle) + cross(axis, corner) * std::sin(angle)
            + axis * (dot(axis, corner) * (1 - std::cos(angle)));
        const auto point = centre + rotated;
        if (!std::isfinite(std::hypot(point.x, point.y, point.z))) {
            refuse("exceeds finite coordinates");
            return {};
        }
        mesh.vertices.append({point, {0}});
    }
    // Same outward diagonal choices as fe/vanetank.fe, independent of labels.
    const std::array<std::array<int, 3>, 12> triangles{{{0, 1, 5}, {0, 5, 4},
        {1, 2, 6}, {1, 6, 5}, {2, 3, 7}, {2, 7, 6}, {3, 0, 4}, {3, 4, 7},
        {4, 5, 6}, {4, 6, 7}, {0, 3, 2}, {0, 2, 1}}};
    for (const auto &triangle : triangles)
        mesh.triangles.append({{triangle[0], triangle[1], triangle[2]}, 0});
    // Check actual stored coordinates after placement, including translations
    // too large to preserve distinct corners. Normalize before determinants.
    double normalizedVolume = 0;
    Vec3 normalizedMoment{};
    for (const auto &triangle : mesh.triangles) {
        const Vec3 a = (mesh.vertices[triangle.v[0]].p - centre) * (1 / half);
        const Vec3 b = (mesh.vertices[triangle.v[1]].p - centre) * (1 / half);
        const Vec3 c = (mesh.vertices[triangle.v[2]].p - centre) * (1 / half);
        const double volume = dot(a, cross(b, c)) / 6;
        if (!(dot(cross(b - a, c - a), a + b + c) > 0)) {
            refuse("cannot preserve outward nondegenerate triangles at this placement");
            return {};
        }
        normalizedVolume += volume;
        normalizedMoment = normalizedMoment + (a + b + c) * (volume / 4);
    }
    const double tolerance = 512 * std::numeric_limits<double>::epsilon();
    if (!std::isfinite(normalizedVolume) || std::fabs(normalizedVolume - 8) > tolerance
        || norm(normalizedMoment) > tolerance) {
        refuse("cannot preserve target volume and centre at this placement");
        return {};
    }
    return mesh;
}
}
