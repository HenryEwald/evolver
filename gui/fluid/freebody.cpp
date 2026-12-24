#include "freebody.h"
#include "convexpieces.h"
#include "obstacleprofiles.h"
#include "obstacleunion.h"
#include "revolvedprofile.h"
#include "units.h"
#include "vaneset.h"
#include <QRegularExpression>
#include <algorithm>
#include <limits>
namespace Fluid {
namespace {
double magnitude(Vec3 v)
{
    return std::hypot(v.x, v.y, v.z);
}
Vec3 direction(Vec3 v)
{
    const double length = magnitude(v);
    return {v.x / length, v.y / length, v.z / length};
}
QVector<double> multiply(const QVector<double> &a, const QVector<double> &b)
{
    QVector<double> result(a.size() + b.size() - 1, 0);
    for (int i = 0; i < a.size(); ++i)
        for (int j = 0; j < b.size(); ++j)
            result[i + j] += a[i] * b[j];
    return result;
}
std::optional<QVector<double>> radialSquared(const ProfileSegment &p)
{
    const double ds = p.b.x() - p.a.x();
    if (ds == 0)
        return {};
    if (p.kind == EntityKind::Line) {
        const double slope = (p.b.y() - p.a.y()) / ds;
        return multiply({p.a.y() - slope * p.a.x(), slope}, {p.a.y() - slope * p.a.x(), slope});
    }
    if (p.kind == EntityKind::Arc || p.kind == EntityKind::Circle) {
        const double roundoff = 64 * std::numeric_limits<double>::epsilon()
            * std::max(p.radius, std::max(std::fabs(p.a.x() - p.centre.x()), std::fabs(p.b.x() - p.centre.x())));
        if (std::fabs(p.centre.y()) > roundoff)
            return {};
        return QVector<double>{p.radius * p.radius - p.centre.x() * p.centre.x(), 2 * p.centre.x(), -1};
    }
    if (p.kind != EntityKind::Spline || p.ctrl.size() != 4)
        return {};
    const double tolerance = 64 * std::numeric_limits<double>::epsilon() * std::fabs(ds);
    if (std::fabs(p.ctrl[1].x() - (p.a.x() + ds / 3)) > tolerance
        || std::fabs(p.ctrl[2].x() - (p.a.x() + 2 * ds / 3)) > tolerance)
        return {};
    const double a = p.ctrl[0].y();
    const double b = p.ctrl[1].y();
    const double c = p.ctrl[2].y();
    const double e = p.ctrl[3].y();
    const QVector<double> coefficients{a, 3 * (b - a), 3 * (c - 2 * b + a), e - 3 * c + 3 * b - a};
    QVector<double> radius{coefficients.last()};
    for (int i = 2; i >= 0; --i) {
        radius = multiply(radius, {-p.a.x() / ds, 1 / ds});
        radius[0] += coefficients[i];
    }
    return multiply(radius, radius);
}
std::optional<Containment> revolvedContainer(const Feature &feature, const Solid &solid)
{
    if (feature.profileOpen || solid.faces.isEmpty())
        return {};
    const Face *first = nullptr;
    for (const auto &face : solid.faces)
        if (face.surface.type != SurfaceType::Plane)
            first = first ? first : &face;
    if (!first)
        return {};
    Containment container;
    container.c0 = first->surface.point;
    container.axis = unit(first->surface.axis);
    container.R = 0;
    // Clip poles too: an extrapolated cone polynomial admits a mirrored cone.
    container.flatLow = true;
    container.flatHigh = true;
    struct Ends { double low, high, lowRadius, highRadius; };
    QVector<Ends> ends;
    for (const auto &face : solid.faces) {
        if (face.surface.type == SurfaceType::Plane) {
            if (std::fabs(dot(unit(face.surface.axis), container.axis)) < 1 - 1e-12 || face.loops.size() != 1)
                return {};
            continue;
        }
        if (!face.outwardAway || !face.surface.profile || !face.surface.profile->monotoneInS()
            || dot(unit(face.surface.axis), container.axis) < 1 - 1e-12)
            return {};
        const double shift = dot(face.surface.point - container.c0, container.axis);
        const Vec3 offset = face.surface.point - container.c0 - container.axis * shift;
        if (norm(offset) > 64 * std::numeric_limits<double>::epsilon() * std::max(1.0, norm(face.surface.point - container.c0)))
            return {};
        container.R = std::max(container.R, face.surface.radius);
        for (int i = 0; i < face.surface.profile->pieceCount(); ++i) {
            auto piece = face.surface.profile->piece(i);
            piece.a.rx() += shift;
            piece.b.rx() += shift;
            piece.centre.rx() += shift;
            for (auto &control : piece.ctrl)
                control.rx() += shift;
            for (const auto &control : piece.ctrl)
                container.R = std::max(container.R, control.y());
            const double low = std::min(piece.a.x(), piece.b.x());
            const double high = std::max(piece.a.x(), piece.b.x());
            const double origin = piece.kind == EntityKind::Arc || piece.kind == EntityKind::Circle
                ? piece.centre.x() : low / 2 + high / 2;
            auto local = piece;
            local.a.rx() -= origin;
            local.b.rx() -= origin;
            local.centre.rx() -= origin;
            for (auto &control : local.ctrl)
                control.rx() -= origin;
            const auto squared = radialSquared(local);
            if (!squared)
                return {};
            if (piece.kind == EntityKind::Arc || piece.kind == EntityKind::Circle)
                container.R = std::max(container.R, piece.radius + std::fabs(piece.centre.y()));
            container.pieces.append({low, high, *squared, origin});
            const bool forward = piece.a.x() < piece.b.x();
            ends.append({std::min(piece.a.x(), piece.b.x()), std::max(piece.a.x(), piece.b.x()),
                forward ? piece.a.y() : piece.b.y(), forward ? piece.b.y() : piece.a.y()});
            container.R = std::max(container.R, std::max(piece.a.y(), piece.b.y()));
        }
    }
    std::sort(container.pieces.begin(), container.pieces.end(), [](const auto &a, const auto &b) { return a.sFrom < b.sFrom; });
    std::sort(ends.begin(), ends.end(), [](const auto &a, const auto &b) { return a.low < b.low; });
    if (container.pieces.isEmpty() || !(container.R > 0))
        return {};
    const double tolerance = 64 * std::numeric_limits<double>::epsilon()
        * std::max(container.R, container.pieces.last().sTo - container.pieces.first().sFrom);
    for (int i = 1; i < container.pieces.size(); ++i)
        if (std::fabs(container.pieces[i].sFrom - container.pieces[i - 1].sTo) > tolerance)
            return {};
    for (int i = 1; i < container.pieces.size(); ++i) {
        if (std::fabs(ends[i - 1].highRadius - ends[i].lowRadius) > 64 * std::numeric_limits<double>::epsilon() * container.R)
            return {};
    }
    for (const auto &face : solid.faces) {
        if (face.surface.type != SurfaceType::Plane)
            continue;
        const double s = dot(face.surface.point - container.c0, container.axis);
        if (std::fabs(s - container.pieces.first().sFrom) > tolerance
            && std::fabs(s - container.pieces.last().sTo) > tolerance)
            return {}; // an internal radial ledge is not single-valued
    }
    return container;
}
Vec3 bodyCentroid(const FluidDesign &d, const Solid &solid, const std::function<double(const QString &)> &value,
                  QStringList &errors)
{
    if (solid.faces.size() == 1 && solid.faces[0].surface.type == SurfaceType::Sphere && solid.faces[0].loops.isEmpty())
        return solid.faces[0].surface.point;
    const auto feature = d.feature(solid.feature);
    const double h = toSI(Quantity::Length, effectiveUnits(d.units).length, value(feature->meshLength.isEmpty() ? d.mesh.targetLength : feature->meshLength));
    // D-225: a thin polygonal annulus can exhaust the mesher merely while
    // choosing its containing wall. Its closed normal extrusion has an exact
    // cap centroid. This is advisory input geometry, never a solver result.
    if(feature && feature->kind==FeatureKind::Extrude && !feature->profileOpen && solid.faces.size()>=2
        && std::all_of(solid.faces.cbegin(),solid.faces.cend(),[](const Face &f){return f.surface.type==SurfaceType::Plane&&!f.patch;})
        && !solid.faces[0].loops.isEmpty() && !solid.faces[1].loops.isEmpty()) {
        const auto &top=solid.faces[1];
        if(!top.loops[0].points.isEmpty() && !solid.faces[0].loops[0].points.isEmpty()
            && std::fabs(dot(top.loops[0].points[0]-solid.faces[0].loops[0].points[0],unit(top.outward)))<h) {
            // Keep the ordinary meshed path (and its generated-ID allocation)
            // when the requested mesh already resolves the cap separation.
            const Vec3 anchor=top.loops[0].points[0],normal=unit(top.outward);
            double total=0;Vec3 weighted{};bool valid=true;
            for(int k=0;k<top.loops.size();++k) {
                const auto &loop=top.loops[k];double twiceArea=0;Vec3 moment{};
                valid=valid&&loop.points.size()>=3&&std::all_of(loop.curveKind.cbegin(),loop.curveKind.cend(),[](int kind){return kind==0;});
                for(int i=0;i<loop.points.size();++i) {
                    const auto a=loop.points[i]-anchor,b=loop.points[(i+1)%loop.points.size()]-anchor;
                    const double area=dot(cross(a,b),normal);twiceArea+=area;moment=moment+(a+b)*area;
                }
                if(twiceArea==0 || !std::isfinite(twiceArea)){valid=false;break;}
                const double weight=(k==0?1:-1)*std::fabs(twiceArea);
                total+=weight;weighted=weighted+moment*(weight/(3*twiceArea));
            }
            if(valid && total>0 && !solid.faces[0].loops[0].points.isEmpty()) {
                const double height=dot(anchor-solid.faces[0].loops[0].points[0],normal);
                const auto centroid=anchor+weighted*(1/total)-normal*(height/2);
                if(std::isfinite(norm(centroid)))return centroid;
            }
        }
    }
    QVector<int> faces;
    for (int i = 0; i < solid.faces.size(); ++i)
        faces.append(i);
    MeshDiagnostics diagnostics;
    auto mesh = meshFaces(solid, faces, h, &diagnostics);
    if (feature->meshLength.isEmpty() && !diagnostics.errors.isEmpty() && diagnostics.largestLength > 0
        && diagnostics.largestLength < h
        && std::all_of(diagnostics.errors.cbegin(), diagnostics.errors.cend(), [](const QString &message) {
            return message.startsWith("target edge length too large");
        })) {
        const double fallback = diagnostics.largestLength;
        diagnostics = MeshDiagnostics{};
        mesh = meshFaces(solid, faces, fallback, &diagnostics);
    }
    errors += diagnostics.errors;
    if (mesh.vertices.isEmpty()) {
        errors.append(feature->name + ": initial closed mesh is empty");
        return {NAN, NAN, NAN};
    }
    const Vec3 anchor = mesh.vertices[0].p;
    double volume = 0;
    Vec3 moment{};
    for (const auto &triangle : mesh.triangles) {
        const Vec3 a = mesh.vertices[triangle.v[0]].p - anchor;
        const Vec3 b = mesh.vertices[triangle.v[1]].p - anchor;
        const Vec3 c = mesh.vertices[triangle.v[2]].p - anchor;
        const double v = dot(a, cross(b, c)) / 6;
        volume += v;
        moment = moment + (a + b + c) * (v / 4);
    }
    const Vec3 centroid = volume != 0 ? anchor + moment * (1 / volume) : Vec3{NAN, NAN, NAN};
    if (!std::isfinite(volume) || !std::isfinite(norm(centroid)))
        errors.append(feature->name + ": initial closed mesh has no finite volume centroid");
    return centroid;
}
double angle(const FluidDesign &d, const Id &fluid, const Id &wall, const std::function<double(const QString &)> &value)
{
    QString expression = "90";
    for (const auto &entry : d.angles)
        if (entry.fluid == fluid && entry.wall == wall)
            expression = entry.degrees;
    return value(expression);
}
// SE-FIT D2: the planes of one cavity in model units, with its capacity when
// the walls bound a closed solid. Each wall keeps its own feature.
Containment planarCavity(const FluidDesign &d, const Id &cavity, const QVector<Solid> &solids, double lengthUnit)
{
    Containment out;
    QVector<QVector<Vec3>> loops;
    Vec3 low{INFINITY, INFINITY, INFINITY}, high = low * -1, closure;
    for (const auto &solid : solids) {
        const auto feature = d.feature(solid.feature);
        if (!feature || !planarCavityWall(*feature) || feature->suppressed || feature->dims.value("cavity") != cavity
            || solid.faces.isEmpty())
            continue;
        const auto &face = solid.faces[0];
        out.planes.append({face.surface.point * lengthUnit, unit(face.outward), feature->id});
        for (const auto &loop : face.loops) {
            QVector<Vec3> points;
            for (const auto &p : loop.points) {
                points.append(p * lengthUnit);
                low = {std::min(low.x, points.last().x), std::min(low.y, points.last().y), std::min(low.z, points.last().z)};
                high = {std::max(high.x, points.last().x), std::max(high.y, points.last().y), std::max(high.z, points.last().z)};
            }
            loops.append(points);
        }
    }
    if (loops.isEmpty())
        return out;
    out.R = norm(high - low) / 2;
    out.c0 = (low + high) * 0.5;
    // The loops turn about the inward normals, so the signed sums are negative.
    double area = 0;
    for (const auto &loop : loops)
        for (int i = 1; i + 1 < loop.size(); ++i) {
            const Vec3 a = loop[0] - out.c0, b = loop[i] - out.c0, c = loop[i + 1] - out.c0;
            const Vec3 patch = cross(b - a, c - a) * 0.5;
            const double v = -dot(a, cross(b, c)) / 6;
            closure = closure + patch;
            area += norm(patch);
            out.volume += v;
            out.moment = out.moment + (a + b + c) * (v / 4);
        }
    out.moment = out.moment + out.c0 * out.volume;
    if (norm(closure) > 1e-5 * area)
        out.volume = NAN;
    return out;
}
}
bool planarCavityWall(const Feature &f)
{
    return f.role == Role::Wall && f.kind == FeatureKind::Patch && f.dims.value("surface") == "plane" && !f.dims.value("cavity").isEmpty();
}
FreeBodyConstraints freeBodyConstraints(const FluidDesign &d, const QVector<Solid> &solids, double lengthUnit,
                                        const std::function<double(const QString &)> &value)
{
    FreeBodyConstraints out;
    const double units = d.units.system == "dimensionless" ? 1 : toSI(Quantity::Length, d.units.length, 1);
    const double scale = units * lengthUnit;
    if (!(scale > 0) || !std::isfinite(scale) || !(lengthUnit > 0) || !std::isfinite(lengthUnit)) {
        out.errors.append("invalid containment length scale");
        return out;
    }
    QVector<const Solid *> bodies;
    QMap<Id, Vec3> centroids;
    bool allSeparated = true;
    for (const auto &solid : solids) {
        if (solid.role != Role::Liquid && solid.role != Role::Gas)
            continue;
        const auto body = d.feature(solid.feature);
        if (!body) {
            out.errors.append("initial body feature is missing");
            continue;
        }
        bodies.append(&solid);
        centroids[solid.feature] = bodyCentroid(d, solid, value, out.errors) * lengthUnit;
        if (!std::isfinite(magnitude(centroids[solid.feature])))
            out.errors.append(body->name + ": initial closed mesh has no finite volume centroid");
        for (const auto &wall : d.features) {
            if (wall.suppressed || wall.role != Role::Wall)
                continue;
            const double degrees = angle(d, body->fluid, wall.id, value);
            if (!std::isfinite(degrees) || !(degrees == 0 || (degrees > 0 && degrees < 180)))
                out.errors.append("contact angle must be 0 (film-separated) or strictly between 0 and 180 degrees");
            allSeparated = allSeparated && degrees == 0;
            if (degrees == 0 && wall.kind != FeatureKind::DomedTank && wall.kind != FeatureKind::Revolve && !planarCavityWall(wall))
                out.errors.append("containment needs a domed tank or a closed revolve single-valued in s: " + wall.name);
        }
    }
    auto vector = [&](const Vec3Expr &v, double factor) { return Vec3{value(v.x) * factor, value(v.y) * factor, value(v.z) * factor}; };
    auto append = [&](const Id &feature, const QString &formula, const QSet<Id> &membership) {
        Authoring::Constraint constraint;
        constraint.authorId = Authoring::newAuthorId();
        constraint.formula = formula;
        constraint.nonnegative = true;
        constraint.global = allSeparated && membership.size() == bodies.size();
        out.constraints.append(constraint);
        out.features.append(feature);
        out.appliesTo.append(membership);
    };
    QSet<Id> cavities;
    for (const auto &feature : d.features) {
        if (feature.suppressed)
            continue;
        if (planarCavityWall(feature) && !cavities.contains(feature.dims.value("cavity"))) {
            // SE-FIT D2: one inward constraint per wall. A body belongs to the
            // cavity only when its centroid is inside every wall.
            cavities.insert(feature.dims.value("cavity"));
            const auto container = planarCavity(d, feature.dims.value("cavity"), solids, lengthUnit);
            QSet<Id> membership;
            for (const auto body : bodies)
                if (!container.planes.isEmpty() && containmentValue(container, centroids[body->feature]) >= 0)
                    membership.insert(body->feature);
            if (!membership.isEmpty()) {
                for (const auto &plane : container.planes)
                    append(plane.feature, planeFormula(plane), membership);
                out.containers.append(container);
                out.containerFeatures.append(feature.id);
            }
        }
        if (feature.role == Role::Wall && (feature.kind == FeatureKind::DomedTank || feature.kind == FeatureKind::Revolve)) {
            std::optional<Containment> container;
            if (feature.kind == FeatureKind::DomedTank) {
                const Vec3 rotation = vector(feature.rotationAxis, 1);
                const double degrees = value(feature.rotationDegrees);
                const Vec3 origin = vector(feature.origin, scale);
                const double radius = value(feature.dims.value("radius")) * units * lengthUnit;
                const double length = value(feature.dims.value("length")) * units * lengthUnit;
                const double low = value(feature.dims.value("low_aspect"));
                const double high = value(feature.dims.value("high_aspect"));
                if (!(magnitude(rotation) > 0) || !std::isfinite(magnitude(rotation)) || !std::isfinite(degrees)
                    || !std::isfinite(magnitude(origin)) || !(radius > 0) || !std::isfinite(radius)
                    || !(length >= 0) || !std::isfinite(length) || !(low >= 0) || !std::isfinite(low)
                    || !(high >= 0) || !std::isfinite(high)) {
                    out.errors.append(feature.name + ": invalid domed tank dimensions or placement");
                    continue;
                }
                const auto transformed = rotatedCopy(PlateObstacle{}, {}, direction(rotation), degrees * (std::acos(-1.0) / 180));
                if (!std::isfinite(magnitude(transformed.n))) {
                    out.errors.append(feature.name + ": invalid transformed tank axis");
                    continue;
                }
                container = domedTank(origin, transformed.n, radius, length, low, high);
            } else if (!feature.profileOpen && value(feature.revolveDegrees) == 360) {
                for (const auto &solid : solids) {
                    if (solid.feature != feature.id)
                        continue;
                    auto placed = solid;
                    for (auto &face : placed.faces) {
                        face.surface.point = face.surface.point * lengthUnit;
                        face.surface.radius *= lengthUnit;
                        if (face.surface.profile) {
                            QVector<ProfileSegment> chain;
                            for (int i = 0; i < face.surface.profile->pieceCount(); ++i) {
                                auto p = face.surface.profile->piece(i);
                                p.a *= lengthUnit;
                                p.b *= lengthUnit;
                                p.centre *= lengthUnit;
                                p.radius *= lengthUnit;
                                for (auto &control : p.ctrl)
                                    control *= lengthUnit;
                                chain.append(p);
                            }
                            auto profile = RevolvedProfile::make(chain, &out.errors);
                            if (profile)
                                face.surface.profile = std::make_shared<const RevolvedProfile>(*profile);
                        }
                    }
                    container = revolvedContainer(feature, placed);
                }
            }
            if (!container) {
                // Legacy nonzero-angle open/partial wall workflows remain contact-only.
                bool filmRequested = false;
                for (const auto body : bodies)
                    filmRequested = filmRequested || angle(d, d.feature(body->feature)->fluid, feature.id, value) == 0;
                if ((!feature.profileOpen && value(feature.revolveDegrees) == 360) || filmRequested)
                    out.unsupportedContainers[feature.id] = "containment needs a domed tank or a closed revolve single-valued in s: " + feature.name;
                if (filmRequested)
                    out.errors.append(out.unsupportedContainers.value(feature.id));
                continue;
            }
            QSet<Id> membership;
            bool finite = container->R * container->R > 0 && std::isfinite(container->R * container->R);
            for (const auto &piece : container->pieces)
                for (double coefficient : piece.r2)
                    finite = finite && std::isfinite(coefficient);
            if (!finite) {
                out.errors.append(feature.name + ": containment exceeds finite model coordinates");
                continue;
            }
            for (const auto body : bodies)
                if (containmentValue(*container, centroids[body->feature]) >= 0)
                    membership.insert(body->feature);
            if (!membership.isEmpty()) {
                append(feature.id, containmentFormula(*container), membership);
                out.containers.append(*container);
                out.containerFeatures.append(feature.id);
            }
        }
        if (feature.role != Role::Obstacle)
            continue;
        PlateObstacle plate;
        QVector<QPointF> outline;
        const Vec3 rotateAxis = vector(feature.rotationAxis, 1);
        const double degrees = value(feature.rotationDegrees);
        const Vec3 origin = vector(feature.origin, scale);
        if (!(magnitude(rotateAxis) > 0) || !std::isfinite(magnitude(rotateAxis)) || !std::isfinite(degrees) || !std::isfinite(magnitude(origin))) {
            out.errors.append(feature.name + ": rotation axis must be finite and nonzero");
            continue;
        }
        if (!feature.sketch.isEmpty()) {
            const auto selected = sketchObstaclePlate(d, feature, scale, lengthUnit, &out.errors);
            if (!selected)
                continue;
            plate = *selected;
        } else if (feature.kind == FeatureKind::Plate) {
            if (feature.dims.contains("profile_indices")) {
                out.errors.append(feature.name + ": obstacle profile_indices requires a sketch");
                continue;
            }
            const double width = value(feature.dims.value("width")) * scale;
            const double depth = value(feature.dims.value("depth")) * scale;
            if (!(width > 0 && depth > 0)) {
                out.errors.append(feature.name + ": obstacle width and depth must be positive");
                continue;
            }
            outline = {{-width / 2, -depth / 2}, {width / 2, -depth / 2}, {width / 2, depth / 2}, {-width / 2, depth / 2}};
        } else if (feature.kind == FeatureKind::Ring) {
            // SE-FIT D1: a flat ring about its own axis, for example a baffle.
            const double outer = value(feature.dims.value("radius")) * scale;
            const double opening = value(feature.dims.value("opening_radius")) * scale;
            if (!(opening > 0 && opening < outer) || !std::isfinite(outer)) {
                out.errors.append(feature.name + ": obstacle ring needs 0 < opening_radius < radius");
                continue;
            }
            if (feature.dims.value("thickness") == "zero") {
                out.errors.append(feature.name + ": an obstacle ring needs a finite thickness");
                continue;
            }
            plate = ringPlate(opening, outer);
        } else {
            out.errors.append(feature.name + ": obstacle needs a Plate, a Ring or a planar sketch");
            continue;
        }
        QString error;
        if (feature.sketch.isEmpty() && feature.kind == FeatureKind::Plate)
            plate.pieces = convexPieces(outline, &error);
        if (!error.isEmpty()) {
            out.errors.append(feature.name + ": " + error);
            continue;
        }
        bool finite = true;
        for (const auto &piece : plate.pieces)
            for (int i = 0; i < piece.size(); ++i) {
                const auto delta = piece[(i + 1) % piece.size()] - piece[i];
                const double squared = delta.x() * delta.x() + delta.y() * delta.y();
                finite = finite && squared > 0 && std::isfinite(squared);
            }
        if (!finite) {
            out.errors.append(feature.name + ": obstacle exceeds finite model coordinates");
            continue;
        }
        const double count = value(feature.dims.value("copies", "1"));
        auto csv = [&](const QString &expression, double factor) {
            QStringList components;
            int depth = 0, start = 0;
            for (int i = 0; i < expression.size(); ++i) {
                if (expression[i] == '(')
                    ++depth;
                if (expression[i] == ')')
                    --depth;
                if (expression[i] == ',' && depth == 0) {
                    components.append(expression.mid(start, i - start));
                    start = i + 1;
                }
            }
            components.append(expression.mid(start));
            if (components.size() != 3) {
                out.errors.append(feature.name + ": copy axis needs three comma-separated components");
                return Vec3{NAN, NAN, NAN};
            }
            return Vec3{value(components[0]) * factor, value(components[1]) * factor, value(components[2]) * factor};
        };
        const Vec3 point = csv(feature.dims.value("copy_axis_point", "0,0,0"), scale);
        const Vec3 copyDirection = csv(feature.dims.value("copy_axis_dir", "0,0,1"), 1);
        plate = rotatedCopy(plate, {}, direction(rotateAxis), degrees * (std::acos(-1.0) / 180));
        plate.origin = plate.origin + origin;
        const QString thickness = feature.dims.value("thickness");
        if (thickness == "zero") {
            if (!std::isfinite(magnitude(plate.origin)) || !std::isfinite(magnitude(plate.eu))
                || !std::isfinite(magnitude(plate.ev)) || !std::isfinite(magnitude(plate.n))) {
                out.errors.append(feature.name + ": invalid transformed zero-thickness obstacle placement");
                continue;
            }
            if (!std::isfinite(count) || count < 2 || count > 1000 || std::floor(count) != count
                || !std::isfinite(magnitude(point)) || !(magnitude(copyDirection) > 0)
                || !std::isfinite(magnitude(copyDirection))) {
                out.errors.append(feature.name + ": zero-thickness copy count must be an integer 2..1000 and the copy axis must be finite and nonzero");
                continue;
            }
            if (!radialVanes(plate, point, copyDirection, int(count), &error)) {
                out.errors.append(feature.name + ": " + error);
                continue;
            }
            out.zeroPlates.append(plate);
            out.zeroFeatures.append(feature.id);
            out.zeroAxisPoints.append(point);
            out.zeroAxisDirections.append(copyDirection);
            out.zeroCounts.append(int(count));
            continue;
        }
        if (!thickness.isEmpty() && thickness != "finite") {
            out.errors.append(feature.name + ": unknown obstacle thickness mode " + thickness);
            continue;
        }
        const bool lengthContext = !feature.dims.contains("half_thickness")
            || feature.dims.value("half_thickness").contains(QRegularExpression("\\bL\\b", QRegularExpression::CaseInsensitiveOption));
        if (d.units.system == "dimensionless" && lengthContext)
            for (const auto &parameter : d.parameters)
                if (parameter.name.compare("L", Qt::CaseInsensitive) == 0)
                    out.errors.append("L is reserved for the dimensionless obstacle length scale");
        if (!feature.dims.contains("half_thickness"))
            plate.halfThickness = d.units.system == "dimensionless" ? 0.02 * value(d.units.lengthScale) * lengthUnit : 0.0005 * lengthUnit;
        else {
            QString expression = feature.dims.value("half_thickness");
            if (d.units.system == "dimensionless") {
                expression.replace(QRegularExpression("\\bL\\b", QRegularExpression::CaseInsensitiveOption), "(" + d.units.lengthScale + ")");
            }
            plate.halfThickness = value(expression) * scale;
        }
        if (!std::isfinite(count) || count < 1 || count > 1000 || std::floor(count) != count
            || !(plate.halfThickness > 0) || !std::isfinite(plate.halfThickness) || !std::isfinite(magnitude(point))
            || !(magnitude(copyDirection) > 0) || !std::isfinite(magnitude(copyDirection))) {
            out.errors.append(feature.name + ": obstacle thickness, copy count and axis must be finite and valid");
            continue;
        }
        for (int copy = 0; copy < int(count); ++copy) {
            const auto placed = rotatedCopy(plate, point, direction(copyDirection), copy * 2 * std::acos(-1.0) / count);
            if (!std::isfinite(magnitude(placed.origin)) || !std::isfinite(magnitude(placed.eu))
                || !std::isfinite(magnitude(placed.ev)) || !std::isfinite(magnitude(placed.n))) {
                out.errors.append(feature.name + ": invalid transformed obstacle placement");
                continue;
            }
            out.obstacles.append(placed);
            out.obstacleFeatures.append(feature.id);
        }
    }
    // D-193: opposing copies share one physical coplanar obstacle region.
    // Separate fields activate duplicate normals at their common seam and
    // exhaust the engine's independent-constraint dimension (WARNING 2086).
    // Keep every copy for clearance/provenance, but emit each union field once.
    const auto groups = obstacleCrossingGroups(out.obstacles, &out.errors);
    if (groups.size() != out.obstacles.size() || out.obstacleFeatures.size() != out.obstacles.size()) {
        out.errors.append("physical obstacle groups must preserve copy count and feature ownership");
        out.errors.removeDuplicates();
        return out;
    }
    QSet<QString> emitted;
    QSet<Id> obstacleMembership;
    // Every obstacle copy protects every volume body by design, so equal
    // physical groups also have identical memberships and global/local scope.
    for (const auto body : bodies)
        obstacleMembership.insert(body->feature);
    for (int i = 0; i < groups.size(); ++i) {
        const QString formula = plateFormula(groups[i]);
        if (emitted.contains(formula))
            continue;
        emitted.insert(formula);
        append(out.obstacleFeatures[i], formula, obstacleMembership);
    }
    out.errors.removeDuplicates();
    return out;
}
}
