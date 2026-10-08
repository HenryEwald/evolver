#include "designcommandmodel.h"
#include "vecmath.h"
#include <QtMath>
#include <limits>
namespace Fluid {
namespace {
const int subdivisions = 16;
const int patchGrid = 24;
Vec3 newell(const QVector<Vec3> &points)
{
    Vec3 total;
    for (int i = 0; i < points.size(); ++i) {
        total = total + cross(points[i], points[(i + 1) % points.size()]);
    }
    return total * 0.5;
}
double polygonArea(const QVector<Vec3> &points)
{
    return points.size() < 3 ? 0 : norm(newell(points));
}
Vec3 mean(const QVector<Vec3> &points)
{
    Vec3 sum;
    for (const auto &p : points) {
        sum = sum + p;
    }
    return points.isEmpty() ? sum : sum * (1.0 / points.size());
}
double bandArea(const QVector<Vec3> &a, const QVector<Vec3> &b)
{
    const int n = qMin(a.size(), b.size());
    double area = 0;
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        area += 0.5 * norm(cross(a[j] - a[i], b[i] - a[i]));
        area += 0.5 * norm(cross(a[j] - b[j], b[i] - b[j]));
    }
    return area;
}
QVector<Vec3> patchSamples(const Face &face, QVector<Vec3> *grid)
{
    QVector<Vec3> points;
    for (int i = 0; i <= patchGrid; ++i) {
        for (int j = 0; j <= patchGrid; ++j) {
            points.append(face.patch(double(i) / patchGrid, double(j) / patchGrid));
        }
    }
    if (grid) {
        *grid = points;
    }
    return points;
}
double patchArea(const QVector<Vec3> &grid)
{
    const int row = patchGrid + 1;
    double area = 0;
    for (int i = 0; i < patchGrid; ++i) {
        for (int j = 0; j < patchGrid; ++j) {
            const Vec3 p = grid[i * row + j];
            const Vec3 a = grid[(i + 1) * row + j] - p;
            const Vec3 b = grid[i * row + j + 1] - p;
            const Vec3 c = grid[(i + 1) * row + j + 1] - p;
            area += 0.5 * norm(cross(a, c)) + 0.5 * norm(cross(c, b));
        }
    }
    return area;
}
double faceArea(const Face &face, const QVector<Vec3> &grid)
{
    if (face.patch) {
        return patchArea(grid);
    }
    if (face.surface.type == SurfaceType::Plane && !face.loops.isEmpty()) {
        double area = polygonArea(face.loops[0].points);
        for (int i = 1; i < face.loops.size(); ++i) {
            area -= polygonArea(face.loops[i].points);
        }
        return qMax(0.0, area);
    }
    if (face.surface.type == SurfaceType::Sphere) {
        const double r = face.surface.radius;
        if (face.loops.isEmpty()) {
            return 4 * M_PI * r * r;
        }
        // A cap on the side of the loop plane that the face looks toward.
        const Vec3 direction = face.outwardAway ? unit(face.outward) : unit(face.outward) * (-1);
        const double height = r + dot(direction, face.surface.point - mean(face.loops[0].points));
        return 2 * M_PI * r * qBound(0.0, height, 2 * r);
    }
    if (face.loops.size() >= 2) {
        return bandArea(face.loops[0].points, face.loops[1].points);
    }
    return face.loops.isEmpty() ? 0 : polygonArea(face.loops[0].points);
}
Vec3 faceCentroid(const Face &face, const QVector<Vec3> &grid)
{
    if (face.patch) {
        return mean(grid);
    }
    if (face.surface.type == SurfaceType::Plane && !face.loops.isEmpty()) {
        // Area-weighted centroid of the outer loop by a triangle fan.
        const auto &p = face.loops[0].points;
        Vec3 weighted;
        double total = 0;
        for (int i = 1; i + 1 < p.size(); ++i) {
            const double a = 0.5 * norm(cross(p[i] - p[0], p[i + 1] - p[0]));
            weighted = weighted + (p[0] + p[i] + p[i + 1]) * (a / 3);
            total += a;
        }
        if (total > 0) {
            return weighted * (1 / total);
        }
    }
    QVector<Vec3> all;
    for (const auto &loop : face.loops) {
        all += loop.points;
    }
    return all.isEmpty() ? face.surface.point : mean(all);
}
QVector<Vec3> sampled(const Face &face, const QVector<Vec3> &grid)
{
    if (face.patch) {
        return grid;
    }
    QVector<Vec3> points;
    for (const auto &loop : face.loops) {
        const auto &p = loop.points;
        for (int i = 0; i < p.size(); ++i) {
            const Vec3 next = p[(i + 1) % p.size()];
            for (int k = 0; k < subdivisions; ++k) {
                points.append(p[i] + (next - p[i]) * (double(k) / subdivisions));
            }
        }
    }
    if (points.isEmpty()) {
        points.append(face.surface.point);
    }
    return points;
}
}
Measurement measureFaces(const Face &a, const Face &b)
{
    QVector<Vec3> gridA;
    QVector<Vec3> gridB;
    if (a.patch) {
        patchSamples(a, &gridA);
    }
    if (b.patch) {
        patchSamples(b, &gridB);
    }
    Measurement m;
    m.areaA = faceArea(a, gridA);
    m.areaB = faceArea(b, gridB);
    m.centroidDistance = norm(faceCentroid(a, gridA) - faceCentroid(b, gridB));
    const double cosine = qBound(-1.0, dot(unit(a.outward), unit(b.outward)), 1.0);
    m.angleDegrees = qRadiansToDegrees(std::acos(cosine));
    const auto pa = sampled(a, gridA);
    const auto pb = sampled(b, gridB);
    double best = std::numeric_limits<double>::infinity();
    for (const auto &p : pa) {
        for (const auto &q : pb) {
            const Vec3 d = p - q;
            best = qMin(best, dot(d, d));
        }
    }
    m.closestDistance = std::sqrt(best);
    return m;
}
}
