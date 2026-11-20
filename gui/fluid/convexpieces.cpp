#include "convexpieces.h"
#include "vendor/earcut.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
namespace Fluid {
namespace {
double cross(QPointF o, QPointF a, QPointF b)
{
    return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
}
double length(QPointF v)
{
    return std::hypot(v.x(), v.y());
}
bool onSegment(QPointF a, QPointF b, QPointF p, double tolerance)
{
    const double edgeLength = length(b - a);
    if (std::fabs(cross(a, b, p)) > tolerance * edgeLength)
        return false;
    const double projection = QPointF::dotProduct(p - a, b - a) / edgeLength;
    return projection >= -tolerance && projection <= edgeLength + tolerance;
}
bool intersects(QPointF a, QPointF b, QPointF c, QPointF d, double tolerance)
{
    const double d1 = cross(a, b, c);
    const double d2 = cross(a, b, d);
    const double d3 = cross(c, d, a);
    const double d4 = cross(c, d, b);
    const double firstTolerance = tolerance * length(b - a);
    const double secondTolerance = tolerance * length(d - c);
    const bool firstOpposite = (d1 > firstTolerance && d2 < -firstTolerance)
        || (d1 < -firstTolerance && d2 > firstTolerance);
    const bool secondOpposite = (d3 > secondTolerance && d4 < -secondTolerance)
        || (d3 < -secondTolerance && d4 > secondTolerance);
    return (firstOpposite && secondOpposite) || onSegment(a, b, c, tolerance)
        || onSegment(a, b, d, tolerance) || onSegment(c, d, a, tolerance)
        || onSegment(c, d, b, tolerance);
}
bool isConvex(const QVector<int> &loop, const QVector<QPointF> &p, double tolerance)
{
    const int n = loop.size();
    for (int i = 0; i < n; ++i) {
        if (cross(p[loop[i]], p[loop[(i + 1) % n]], p[loop[(i + 2) % n]]) < -tolerance)
            return false;
    }
    return true;
}
// a has edge u->v and b has v->u: the union loop, or empty when no such edge.
QVector<int> merged(const QVector<int> &a, const QVector<int> &b)
{
    for (int i = 0; i < a.size(); ++i) {
        const int u = a[i];
        const int v = a[(i + 1) % a.size()];
        const int j = b.indexOf(v);
        if (j < 0 || b[(j + 1) % b.size()] != u)
            continue;
        QVector<int> loop;
        for (int k = 1; k <= a.size(); ++k)
            loop.append(a[(i + k) % a.size()]);
        for (int k = 2; k < b.size(); ++k)
            loop.append(b[(j + k) % b.size()]);
        return loop;
    }
    return {};
}
// Earcut the normalized rings, check the area and merge triangles across
// shared diagonals while the union stays convex (Hertel-Mehlhorn). p and
// world list the rings' corners in the order earcut numbers them.
template <typename Fail>
QVector<QVector<QPointF>> mergedTriangles(const QVector<QPointF> &p, const QVector<QPointF> &world,
    const std::vector<std::vector<std::array<double, 2>>> &rings, double area, Fail fail)
{
    const double tolerance = 1e-12;
    const auto tris = mapbox::earcut<uint32_t>(rings);
    if (tris.size() < 3)
        return fail("the plate outline could not be triangulated");
    QVector<QVector<int>> pieces;
    double triangleArea = 0;
    for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        QVector<int> t{int(tris[i]), int(tris[i + 1]), int(tris[i + 2])};
        if (cross(p[t[0]], p[t[1]], p[t[2]]) < 0)
            std::swap(t[1], t[2]);
        triangleArea += cross(p[t[0]], p[t[1]], p[t[2]]);
        pieces.append(t);
    }
    if (std::fabs(triangleArea - area) > tolerance)
        return fail("the plate triangulation does not preserve its area");
    bool changed = true;
    while (changed) {
        changed = false;
        for (int a = 0; a < pieces.size() && !changed; ++a) {
            for (int b = a + 1; b < pieces.size() && !changed; ++b) {
                const QVector<int> loop = merged(pieces[a], pieces[b]);
                if (loop.isEmpty() || !isConvex(loop, p, 0))
                    continue;
                pieces[a] = loop;
                pieces.removeAt(b);
                changed = true;
            }
        }
    }
    QVector<QVector<QPointF>> out;
    for (const QVector<int> &loop : pieces) {
        QVector<QPointF> piece;
        for (int index : loop)
            piece.append(world[index]);
        out.append(piece);
    }
    return out;
}
}
QVector<QVector<QPointF>> convexPieces(const QVector<QPointF> &input, QString *error)
{
    if (error)
        error->clear();
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return QVector<QVector<QPointF>>{};
    };
    QVector<QPointF> world = input;
    // QPointF equality is fuzzy in absolute coordinates; closure must not eat
    // a distinct corner of a tiny plate translated far from the origin.
    if (world.size() >= 2 && world.first().x() == world.last().x()
        && world.first().y() == world.last().y())
        world.removeLast();
    if (world.size() < 3)
        return fail("a plate needs at least three corners");
    QPointF low = world.first();
    QPointF high = low;
    for (const auto &point : world) {
        if (!std::isfinite(point.x()) || !std::isfinite(point.y()))
            return fail("the plate outline needs finite corners");
        low.setX(std::min(low.x(), point.x()));
        low.setY(std::min(low.y(), point.y()));
        high.setX(std::max(high.x(), point.x()));
        high.setY(std::max(high.y(), point.y()));
    }
    const double scale = std::max(high.x() - low.x(), high.y() - low.y());
    if (!std::isfinite(scale))
        return fail("the plate outline extent must be finite");
    if (!(scale > 0))
        return fail("the plate outline has no area");
    QVector<QPointF> p;
    for (const auto &point : world)
        p.append((point - low) / scale);
    // Work in local extent units: these are extent-scaled tolerances in the
    // caller's units, independent of absolute translation and unit scale.
    const double tolerance = 1e-12;
    for (int i = 0; i < p.size(); ++i) {
        for (int j = i + 1; j < p.size(); ++j) {
            if (length(p[j] - p[i]) <= tolerance)
                return fail("the plate outline has repeated corners");
        }
    }
    for (int i = 0; i < p.size(); ++i) {
        for (int j = i + 1; j < p.size(); ++j) {
            if (j == i + 1 || (i == 0 && j == p.size() - 1))
                continue;
            if (intersects(p[i], p[(i + 1) % p.size()], p[j], p[(j + 1) % p.size()], tolerance))
                return fail("the plate outline crosses itself");
        }
    }
    double area = 0;
    for (int i = 1; i + 1 < p.size(); ++i)
        area += cross(p.first(), p[i], p[i + 1]);
    if (std::fabs(area) <= tolerance)
        return fail("the plate outline has no area");
    for (int i = 0; i < p.size(); ++i) {
        const QPointF a = p[i];
        const QPointF b = p[(i + 1) % p.size()];
        const QPointF c = p[(i + 2) % p.size()];
        if (std::fabs(cross(a, b, c)) <= tolerance * length(b - a)
            && QPointF::dotProduct(b - a, c - b) < 0)
            return fail("the plate outline crosses itself (adjacent edges retrace)");
    }
    if (area < 0) {
        std::reverse(p.begin(), p.end());
        std::reverse(world.begin(), world.end());
        area = -area;
    }
    std::vector<std::vector<std::array<double, 2>>> rings(1);
    for (const QPointF &q : p)
        rings[0].push_back({q.x(), q.y()});
    return mergedTriangles(p, world, rings, area, fail);
}
// A plate with holes (a zero-thickness vane's frame): each ring must be a
// simple polygon, every hole strictly inside the outline and the rings
// mutually disjoint. Earcut takes the holes directly.
QVector<QVector<QPointF>> convexPieces(const QVector<QPointF> &outer, const QVector<QVector<QPointF>> &holes,
    QString *error)
{
    if (holes.isEmpty())
        return convexPieces(outer, error);
    if (error)
        error->clear();
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return QVector<QVector<QPointF>>{};
    };
    QVector<QVector<QPointF>> world{outer};
    world += holes;
    for (int r = 0; r < world.size(); ++r) {
        auto &ring = world[r];
        if (ring.size() >= 2 && ring.first().x() == ring.last().x() && ring.first().y() == ring.last().y())
            ring.removeLast();
        QString why;
        if (convexPieces(ring, &why).isEmpty())
            return fail(r == 0 ? why : "a plate hole: " + why);
    }
    QPointF low = world.first().first();
    QPointF high = low;
    for (const auto &point : world.first()) {
        low.setX(std::min(low.x(), point.x()));
        low.setY(std::min(low.y(), point.y()));
        high.setX(std::max(high.x(), point.x()));
        high.setY(std::max(high.y(), point.y()));
    }
    const double scale = std::max(high.x() - low.x(), high.y() - low.y());
    const double tolerance = 1e-12;
    QVector<QVector<QPointF>> local;
    QVector<double> areas;
    for (auto &ring : world) {
        QVector<QPointF> q;
        for (const auto &point : ring)
            q.append((point - low) / scale);
        double area = 0;
        for (int i = 1; i + 1 < q.size(); ++i)
            area += cross(q.first(), q[i], q[i + 1]);
        // Earcut wants the outline counter-clockwise and the holes clockwise.
        if ((area < 0) == (&ring == &world.first())) {
            std::reverse(q.begin(), q.end());
            std::reverse(ring.begin(), ring.end());
        }
        local.append(q);
        areas.append(std::fabs(area));
    }
    auto inside = [](const QVector<QPointF> &polygon, QPointF p) {
        bool in = false;
        for (int i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
            const QPointF a = polygon[i];
            const QPointF b = polygon[j];
            if ((a.y() > p.y()) != (b.y() > p.y())
                && p.x() < (b.x() - a.x()) * (p.y() - a.y()) / (b.y() - a.y()) + a.x())
                in = !in;
        }
        return in;
    };
    for (int r = 0; r < local.size(); ++r) {
        for (int s = r + 1; s < local.size(); ++s) {
            const auto &a = local[r];
            const auto &b = local[s];
            for (int i = 0; i < a.size(); ++i)
                for (int j = 0; j < b.size(); ++j)
                    if (intersects(a[i], a[(i + 1) % a.size()], b[j], b[(j + 1) % b.size()], tolerance))
                        return fail("a plate hole touches the outline or another hole");
            if (r == 0 ? !inside(a, b.first()) : inside(a, b.first()) || inside(b, a.first()))
                return fail(r == 0 ? "a plate hole lies outside the outline" : "plate holes overlap");
        }
    }
    double area = areas.first();
    for (int r = 1; r < areas.size(); ++r)
        area -= areas[r];
    if (!(area > tolerance))
        return fail("the plate outline has no area");
    QVector<QPointF> p;
    QVector<QPointF> corners;
    std::vector<std::vector<std::array<double, 2>>> rings;
    for (int r = 0; r < local.size(); ++r) {
        rings.emplace_back();
        for (int i = 0; i < local[r].size(); ++i) {
            rings.back().push_back({local[r][i].x(), local[r][i].y()});
            p.append(local[r][i]);
            corners.append(world[r][i]);
        }
    }
    return mergedTriangles(p, corners, rings, area, fail);
}
}
