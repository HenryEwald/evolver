#include "freebody.h"
#include <algorithm>
#include <array>
namespace Fluid {
namespace {
using Triangle = std::array<Vec3, 3>;
double pointTriangle(Vec3 p, const Triangle &t)
{
    const Vec3 normal = cross(t[1] - t[0], t[2] - t[0]);
    const double length = std::hypot(normal.x, normal.y, normal.z);
    if (length > 0) {
        const Vec3 n = normal * (1 / length);
        const double height = dot(p - t[0], n);
        const Vec3 projected = p - n * height;
        bool inside = true;
        for (int i = 0; i < 3; ++i)
            inside = inside && dot(cross(t[(i + 1) % 3] - t[i], projected - t[i]), n) >= 0;
        if (inside)
            return std::fabs(height);
    }
    double distance = INFINITY;
    for (int i = 0; i < 3; ++i) {
        const Vec3 edge = t[(i + 1) % 3] - t[i];
        const double squared = dot(edge, edge);
        const double parameter = squared > 0 ? std::clamp(dot(p - t[i], edge) / squared, 0.0, 1.0) : 0;
        distance = std::min(distance, norm(p - (t[i] + edge * parameter)));
    }
    return distance;
}
double segmentSegment(Vec3 a, Vec3 b, Vec3 c, Vec3 e)
{
    const Vec3 u = b - a, v = e - c, w = a - c;
    const double aa = dot(u, u), bb = dot(u, v), cc = dot(v, v), dd = dot(u, w), ee = dot(v, w);
    const Vec3 perpendicular = cross(u, v);
    const double determinant = dot(perpendicular, perpendicular);
    double s = determinant > 0 ? std::clamp(dot(cross(v, w), perpendicular) / determinant, 0.0, 1.0) : 0;
    double t = cc > 0 ? (bb * s + ee) / cc : 0;
    if (t < 0) {
        t = 0;
        s = aa > 0 ? std::clamp(-dd / aa, 0.0, 1.0) : 0;
    } else if (t > 1) {
        t = 1;
        s = aa > 0 ? std::clamp((bb - dd) / aa, 0.0, 1.0) : 0;
    }
    return norm(w + u * s - v * t);
}
std::optional<double> hit(Vec3 a, Vec3 direction, const Triangle &t)
{
    const Vec3 ab = t[1] - t[0], ac = t[2] - t[0];
    const Vec3 h = cross(direction, ac);
    const double determinant = dot(ab, h);
    if (determinant == 0)
        return {};
    const Vec3 s = a - t[0];
    const double u = dot(s, h) / determinant;
    const Vec3 q = cross(s, ab);
    const double v = dot(direction, q) / determinant;
    if (u < 0 || v < 0 || u + v > 1)
        return {};
    return dot(ac, q) / determinant;
}
double triangleDistance(const Triangle &a, const Triangle &b)
{
    double distance = INFINITY;
    for (int i = 0; i < 3; ++i) {
        const auto ab = hit(a[i], a[(i + 1) % 3] - a[i], b);
        const auto ba = hit(b[i], b[(i + 1) % 3] - b[i], a);
        if ((ab && *ab >= 0 && *ab <= 1) || (ba && *ba >= 0 && *ba <= 1))
            return 0;
        distance = std::min(distance, pointTriangle(a[i], b));
        distance = std::min(distance, pointTriangle(b[i], a));
        for (int j = 0; j < 3; ++j)
            distance = std::min(distance, segmentSegment(a[i], a[(i + 1) % 3], b[j], b[(j + 1) % 3]));
    }
    return distance;
}
bool insideMesh(Vec3 p, const QVector<Triangle> &mesh)
{
    // Solid angle avoids ray hits on shared triangle edges and vertices.
    double angle = 0;
    for (const auto &triangle : mesh) {
        const Vec3 a = triangle[0] - p, b = triangle[1] - p, c = triangle[2] - p;
        const double denominator = norm(a) * norm(b) * norm(c) + dot(a, b) * norm(c)
            + dot(b, c) * norm(a) + dot(c, a) * norm(b);
        angle += 2 * std::atan2(dot(a, cross(b, c)), denominator);
    }
    return std::fabs(angle) > 2 * std::acos(-1.0);
}
double polynomial(const QVector<double> &p, double x)
{
    double result = 0;
    for (int i = p.size() - 1; i >= 0; --i)
        result = result * x + p[i];
    return result;
}
QVector<double> roots(QVector<double> p, double lo, double hi)
{
    while (p.size() > 1 && p.last() == 0)
        p.removeLast();
    if (p.size() < 2)
        return {};
    if (p.size() == 2) {
        const double x = -p[0] / p[1];
        return x >= lo && x <= hi ? QVector<double>{x} : QVector<double>{};
    }
    QVector<double> derivative;
    for (int i = 1; i < p.size(); ++i)
        derivative.append(i * p[i]);
    QVector<double> cuts{lo};
    cuts += roots(derivative, lo, hi);
    cuts.append(hi);
    std::sort(cuts.begin(), cuts.end());
    QVector<double> result;
    for (double x : cuts)
        if (polynomial(p, x) == 0)
            result.append(x);
    for (int i = 1; i < cuts.size(); ++i) {
        double left = cuts[i - 1], right = cuts[i];
        const double fl = polynomial(p, left), fr = polynomial(p, right);
        if (!((fl < 0 && fr > 0) || (fl > 0 && fr < 0)))
            continue;
        for (int step = 0; step < 64; ++step) {
            const double middle = (left + right) / 2;
            const double fm = polynomial(p, middle);
            if ((fl < 0 && fm < 0) || (fl > 0 && fm > 0))
                left = middle;
            else
                right = middle;
        }
        result.append((left + right) / 2);
    }
    return result;
}
bool containedSegment(const Containment &c, Vec3 a, Vec3 b)
{
    const Vec3 y = a - c.c0, delta = b - a;
    const double s0 = dot(y, c.axis), ds = dot(delta, c.axis);
    const Vec3 radial = y - c.axis * s0, dr = delta - c.axis * ds;
    // A planar cavity has no pieces: it is convex, so its vertex check is enough.
    for (const auto &piece : c.pieces) {
        double lo = 0, hi = 1;
        if (ds == 0) {
            if (s0 < piece.sFrom || s0 > piece.sTo)
                continue;
        } else {
            const double x = (piece.sFrom - s0) / ds, z = (piece.sTo - s0) / ds;
            lo = std::max(0.0, std::min(x, z));
            hi = std::min(1.0, std::max(x, z));
            if (lo > hi)
                continue;
        }
        // Compose r2(s0+ds*t) by Horner, then subtract squared radial position.
        QVector<double> p{piece.r2.last()};
        // Reparameterize the clipped portion to u in [0,1], so a short end
        // piece on a long edge does not expand into huge cancelling terms.
        const double start = std::fma(ds, lo, s0 - piece.polynomialOrigin);
        const double axialStep = ds * (hi - lo);
        const Vec3 radialStart = radial + dr * lo;
        const Vec3 radialStep = dr * (hi - lo);
        for (int k = piece.r2.size() - 2; k >= 0; --k) {
            QVector<double> next(p.size() + 1, 0);
            for (int i = 0; i < p.size(); ++i) {
                next[i] += start * p[i];
                next[i + 1] += axialStep * p[i];
            }
            next[0] += piece.r2[k];
            p = next;
        }
        p.resize(std::max(3, int(p.size())));
        p[0] -= dot(radialStart, radialStart);
        p[1] -= 2 * dot(radialStart, radialStep);
        p[2] -= dot(radialStep, radialStep);
        QVector<double> derivative;
        for (int i = 1; i < p.size(); ++i)
            derivative.append(i * p[i]);
        QVector<double> candidates{0, 1};
        candidates += roots(derivative, 0, 1);
        for (double t : candidates)
            if (!(polynomial(p, t) / (c.R * c.R) >= 1e-9))
                return false;
    }
    return true;
}
}
QStringList freeBodyFeasibility(const FreeBodyConstraints &fields, const SurfaceMesh &mesh, double lengthUnit,
                                const Feature &body, const FluidDesign &design)
{
    QStringList errors;
    auto refuse = [&](const Id &id) {
        const auto feature = design.feature(id);
        const QString name = feature ? feature->name : QString("wall");
        const QString message = "initial " + body.name + " crosses " + name + ": move or shrink it";
        if (!errors.contains(message))
            errors.append(message);
    };
    QVector<Triangle> triangles;
    for (const auto &triangle : mesh.triangles)
        triangles.append({mesh.vertices[triangle.v[0]].p * lengthUnit, mesh.vertices[triangle.v[1]].p * lengthUnit,
                          mesh.vertices[triangle.v[2]].p * lengthUnit});
    for (int i = 0; i < fields.containers.size(); ++i) {
        const auto &container = fields.containers[i];
        if (!container.planes.isEmpty()) {
            // SE-FIT D2: name each wall that is crossed; an edge between two inside points stays inside.
            for (const auto &plane : container.planes)
                for (const auto &vertex : mesh.vertices)
                    if (!(dot(vertex.p * lengthUnit - plane.point, plane.normal) >= 1e-9)) {
                        refuse(plane.feature);
                        break;
                    }
            continue;
        }
        bool valid = true;
        for (const auto &vertex : mesh.vertices)
            valid = valid && containmentValue(container, vertex.p * lengthUnit) >= 1e-9;
        if (valid)
            for (const auto &triangle : triangles)
                for (int edge = 0; edge < 3; ++edge)
                    valid = valid && containedSegment(container, triangle[edge], triangle[(edge + 1) % 3]);
        if (!valid)
            refuse(fields.containerFeatures[i]);
    }
    for (int i = 0; i < fields.obstacles.size(); ++i) {
        const auto &plate = fields.obstacles[i];
        bool valid = true;
        const double clearance = plate.halfThickness + 1e-9;
        for (const auto &vertex : mesh.vertices)
            valid = valid && plateDistance(plate, vertex.p * lengthUnit) >= clearance;
        auto embed = [&](QPointF p) { return plate.origin + plate.eu * p.x() + plate.ev * p.y(); };
        for (const auto &piece : plate.pieces) {
            if (!valid)
                break;
            for (int j = 1; j + 1 < piece.size() && valid; ++j) {
                const Triangle region{embed(piece[0]), embed(piece[j]), embed(piece[j + 1])};
                if (insideMesh(region[0], triangles)) {
                    valid = false;
                    break;
                }
                for (const auto &triangle : triangles)
                    if (triangleDistance(region, triangle) <= clearance) {
                        valid = false;
                        break;
                    }
            }
        }
        if (!valid)
            refuse(fields.obstacleFeatures[i]);
    }
    return errors;
}
QStringList validateFreeBodyStart(const FreeBodyConstraints &fields, const SurfaceMesh &mesh, const Solid &solid,
                                 double h, double lengthUnit, const Feature &body, const FluidDesign &design)
{
    if (fields.obstacles.isEmpty() || !body.dims.value("seed_mesh").isEmpty())
        return freeBodyFeasibility(fields, mesh, lengthUnit, body, design);
    // Membership by enclosed plate points needs a closed mesh even when
    // the emitted physical surface omits wetted or pinned faces.
    QVector<int> faces;
    for (int i = 0; i < solid.faces.size(); ++i)
        faces.append(i);
    MeshDiagnostics diagnostics;
    const auto closed = meshFaces(solid, faces, h, &diagnostics);
    if (!diagnostics.errors.isEmpty())
        return diagnostics.errors;
    return freeBodyFeasibility(fields, closed, lengthUnit, body, design);
}
}
