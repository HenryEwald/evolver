#include "seedmesh.h"
#include "evaluator.h"
#include "vecmath.h"
#include "units.h"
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
        if (feature.dims.value("seed_mesh") != "cube" && feature.dims.value("seed_mesh") != "box"
            && feature.dims.value("seed_mesh") != "ring") {
            refuse("must be cube, box or ring when specified");
            continue;
        }
        if ((feature.role != Role::Liquid && feature.role != Role::Gas) || feature.kind != FeatureKind::Sphere
            || !feature.sketch.isEmpty() || feature.profileOpen || bodies != 1) {
            refuse("explicit seed requires one exclusive closed Sphere volume body");
            continue;
        }
        if (design.mesh.order != "linear")
            refuse("explicit seed requires linear elements");
        for (const auto &other : design.features) {
            if (other.suppressed)
                continue;
            if (other.role == Role::PinnedEdge || other.role == Role::Constraint
                || other.role == Role::BoundaryCurve || other.role == Role::Film)
                refuse("explicit seed cannot compose pinned, constraint, boundary-curve or film geometry");
            if (other.role != Role::Wall)
                continue;
            QString expression = "90";
            for (const auto &angle : design.angles)
                if (angle.fluid == feature.fluid && angle.wall == other.id)
                    expression = angle.degrees;
            QString why;
            const auto angle = evaluator.value(expression, &why);
            if (!angle || *angle != 0)
                refuse("explicit seed requires film-separated walls (contact angle 0)");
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
            errors->append(feature.name + ": explicit seed " + why);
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
    const QString seed = feature.dims.value("seed_mesh");
    const double aspect = seed == "box" ? value(feature.dims.value("seed_aspect", "1")) : 1;
    const double half = seed == "ring" ? toSI(Quantity::Length, effectiveUnits(design.units).length,
        value(feature.dims.value("seed_outer", "0.6"))) : std::cbrt(solid.volume / aspect) / 2;
    const double inner = seed == "ring" ? value(feature.dims.value("seed_inner_ratio", "0.45")) : 0;
    const double height = seed == "ring" ? solid.volume / (8 * half * half * (1 - inner * inner)) : half * aspect;
    if (!(aspect > 0) || !std::isfinite(aspect) || !(height > 0) || !std::isfinite(height)
        || (seed == "ring" && (!(inner > 0) || !(inner < 1)))) {
        refuse("requires positive finite aspect and ring dimensions with 0 < inner ratio < 1");
        return mesh;
    }
    const Vec3 centre = solid.faces[0].surface.point;
    if (!(axisLength > 0) || !std::isfinite(axisLength) || !std::isfinite(angle)
        || !std::isfinite(std::hypot(centre.x, centre.y, centre.z)) || !(half > 0)) {
        refuse("requires finite placement and a nonzero rotation axis");
        return mesh;
    }
    axis = {axis.x / axisLength, axis.y / axisLength, axis.z / axisLength};
    QVector<Vec3> corners;
    for (double radius : (seed == "ring" ? QVector<double>{half, half * inner} : QVector<double>{half}))
        for (double z : {-height, height})
            for (auto xy : {Vec3{-radius,-radius,z}, Vec3{radius,-radius,z},
                            Vec3{radius,radius,z}, Vec3{-radius,radius,z}})
                corners.append(xy);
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
    if (seed != "ring") {
        for (const auto &triangle : triangles)
            mesh.triangles.append({{triangle[0], triangle[1], triangle[2]}, 0});
    } else {
        // Same sixteen oriented quads as vanetank-ring.fe. Evolver fans each
        // quad about its centre; retain those choices for matched histories.
        for (int i = 0; i < 4; ++i) {
            const int j = (i + 1) % 4;
            for (auto quad : {std::array<int,4>{i,j,j+4,i+4}, {j+8,i+8,i+12,j+12},
                              {i+8,j+8,j,i}, {j+12,i+12,i+4,j+4}}) {
                Vec3 centre{};
                for (int index : quad) centre = centre + mesh.vertices[index].p * .25;
                const int middle = mesh.vertices.size();
                mesh.vertices.append({centre,{0}});
                for (int k=0;k<4;++k)
                    mesh.triangles.append({{quad[k],quad[(k+1)%4],middle},0});
            }
        }
    }
    // Check actual stored coordinates after placement, including translations
    // too large to preserve distinct corners. Normalize before determinants.
    double normalizedVolume = 0;
    Vec3 normalizedMoment{};
    for (const auto &triangle : mesh.triangles) {
        const Vec3 a = (mesh.vertices[triangle.v[0]].p - centre) * (1 / half);
        const Vec3 b = (mesh.vertices[triangle.v[1]].p - centre) * (1 / half);
        const Vec3 c = (mesh.vertices[triangle.v[2]].p - centre) * (1 / half);
        const double volume = dot(a, cross(b, c)) / 6;
        if (!(norm(cross(b - a, c - a)) > 0)
            || (seed != "ring" && !(dot(cross(b - a, c - a), a + b + c) > 0))) {
            refuse("cannot preserve outward nondegenerate triangles at this placement");
            return {};
        }
        normalizedVolume += volume;
        normalizedMoment = normalizedMoment + (a + b + c) * (volume / 4);
    }
    const double expectedVolume = solid.volume / (half * half * half);
    const double tolerance = 512 * std::numeric_limits<double>::epsilon()
        * (seed == "cube" ? 1 : std::max(1.0, std::fabs(expectedVolume)));
    if (!std::isfinite(normalizedVolume) || std::fabs(normalizedVolume - expectedVolume) > tolerance
        || norm(normalizedMoment) > tolerance) {
        refuse("cannot preserve target volume and centre at this placement");
        return {};
    }
    return mesh;
}
}
