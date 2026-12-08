#include "projectedges.h"
#include "../fluid/vecmath.h"
#include <QHash>
#include <QSet>
#include <cmath>

namespace Cad {
namespace {
quint64 edgeKey(int a, int b)
{
    return (quint64(quint32(std::min(a, b))) << 32) | quint32(std::max(a, b));
}

// Triangles on each undirected edge, in first-seen edge order.
struct EdgeTable {
    QVector<std::array<int, 2>> edges;
    QVector<QVector<int>> triangles;
};

EdgeTable edgeTable(const TriMesh &mesh)
{
    EdgeTable out;
    QHash<quint64, int> index;
    index.reserve(mesh.t.size() * 3 / 2 + 1);
    for (int t = 0; t < mesh.t.size(); ++t)
        for (int k = 0; k < 3; ++k) {
            const int a = mesh.t[t][k], b = mesh.t[t][(k + 1) % 3];
            if (a == b)
                continue;
            auto it = index.find(edgeKey(a, b));
            if (it == index.end()) {
                it = index.insert(edgeKey(a, b), out.edges.size());
                out.edges.append({a, b});
                out.triangles.append(QVector<int>());
            }
            out.triangles[*it].append(t);
        }
    return out;
}

Fluid::Vec3 normal(const TriMesh &mesh, int t)
{
    const auto &v = mesh.v;
    const auto &tri = mesh.t[t];
    return Fluid::unit(Fluid::cross(v[tri[1]] - v[tri[0]], v[tri[2]] - v[tri[0]]));
}

bool validIndex(const TriMesh &mesh, const std::array<int, 2> &e)
{
    return e[0] >= 0 && e[1] >= 0 && e[0] < mesh.v.size() && e[1] < mesh.v.size();
}

double distanceToSegment(QPointF p, QPointF a, QPointF b)
{
    const QPointF d = b - a;
    const double dd = QPointF::dotProduct(d, d);
    const double s = dd > 0 ? std::clamp(QPointF::dotProduct(p - a, d) / dd, 0.0, 1.0) : 0;
    const QPointF q = a + d * s - p;
    return std::hypot(q.x(), q.y());
}

// Drops interior samples that lie on the segment between their neighbours.
QVector<QPointF> simplified(const QVector<QPointF> &line, double tolerance)
{
    QVector<QPointF> out;
    for (QPointF p : line) {
        while (out.size() >= 2 && distanceToSegment(out.last(), out[out.size() - 2], p) <= tolerance)
            out.removeLast();
        out.append(p);
    }
    return out;
}
}

QVector<Segment> sharpEdges(const TriMesh &mesh, double angleDegrees)
{
    QVector<Segment> out;
    const double limit = std::cos(angleDegrees * M_PI / 180);
    const EdgeTable table = edgeTable(mesh);
    for (int i = 0; i < table.edges.size(); ++i) {
        const auto &e = table.edges[i];
        const auto &t = table.triangles[i];
        if (!validIndex(mesh, e))
            continue;
        if (t.size() != 2 || Fluid::dot(normal(mesh, t[0]), normal(mesh, t[1])) < limit)
            out.append({mesh.v[e[0]], mesh.v[e[1]]});
    }
    return out;
}

QVector<Segment> silhouetteEdges(const TriMesh &mesh, const Fluid::Vec3 &view)
{
    QVector<Segment> out;
    const Fluid::Vec3 d = Fluid::unit(view);
    // Edge-on triangles (normal perpendicular to the view) count as facing away.
    const auto facing = [&](int t) { return Fluid::dot(normal(mesh, t), d) > 1e-9; };
    const EdgeTable table = edgeTable(mesh);
    for (int i = 0; i < table.edges.size(); ++i) {
        const auto &e = table.edges[i];
        const auto &t = table.triangles[i];
        if (!validIndex(mesh, e))
            continue;
        if (t.size() != 2 || facing(t[0]) != facing(t[1]))
            out.append({mesh.v[e[0]], mesh.v[e[1]]});
    }
    return out;
}

QVector<QVector<QPointF>> projectSegments(const QVector<Segment> &segments, const Fluid::PlaneFrame &frame, double unit,
                                         double tolerance)
{
    // Weld projected ends on a grid of cell size tolerance (3 x 3 search).
    QVector<QPointF> points;
    QHash<QPair<qint64, qint64>, QVector<int>> grid;
    const double cell = tolerance > 0 ? tolerance : 1e-12;
    const auto pointId = [&](const Fluid::Vec3 &q) {
        const Fluid::Vec3 d = q - frame.origin;
        const QPointF p(Fluid::dot(d, frame.eu) / unit, Fluid::dot(d, frame.ev) / unit);
        const qint64 gx = qint64(std::floor(p.x() / cell)), gy = qint64(std::floor(p.y() / cell));
        for (qint64 i = gx - 1; i <= gx + 1; ++i)
            for (qint64 j = gy - 1; j <= gy + 1; ++j)
                for (int k : grid.value({i, j}))
                    if (std::hypot(points[k].x() - p.x(), points[k].y() - p.y()) <= tolerance)
                        return k;
        grid[{gx, gy}].append(points.size());
        points.append(p);
        return int(points.size() - 1);
    };
    QSet<quint64> seen;
    QVector<std::array<int, 2>> edges;
    for (const auto &s : segments) {
        const int a = pointId(s[0]), b = pointId(s[1]);
        if (a == b || seen.contains(edgeKey(a, b)))
            continue;
        seen.insert(edgeKey(a, b));
        edges.append({a, b});
    }
    QVector<QVector<int>> incident(points.size());
    for (int i = 0; i < edges.size(); ++i) {
        incident[edges[i][0]].append(i);
        incident[edges[i][1]].append(i);
    }
    QVector<bool> used(edges.size(), false);
    QVector<QVector<QPointF>> out;
    // Walks from a start vertex along unused edges until a branch, an end or
    // the start again.
    const auto walk = [&](int start, int firstEdge) {
        QVector<QPointF> line{points[start]};
        int at = start, edge = firstEdge;
        while (edge >= 0) {
            used[edge] = true;
            at = edges[edge][0] == at ? edges[edge][1] : edges[edge][0];
            line.append(points[at]);
            edge = -1;
            if (at == start || incident[at].size() != 2)
                break;
            for (int next : incident[at])
                if (!used[next])
                    edge = next;
        }
        const bool closed = at == start && line.size() > 3;
        if (closed)
            line.removeLast();
        if (closed) {
            // Start the loop at a corner so simplification can drop the old start.
            int corner = 0;
            for (int i = 0; i < line.size(); ++i)
                if (distanceToSegment(line[i], line[(i + line.size() - 1) % line.size()], line[(i + 1) % line.size()]) > tolerance) {
                    corner = i;
                    break;
                }
            std::rotate(line.begin(), line.begin() + corner, line.end());
            line.append(line.first());
        }
        line = simplified(line, tolerance);
        if (line.size() >= 2 && !(closed && line.size() < 4))
            out.append(line);
    };
    for (int v = 0; v < points.size(); ++v)
        if (incident[v].size() != 2)
            for (int e : incident[v])
                if (!used[e])
                    walk(v, e);
    for (int e = 0; e < edges.size(); ++e)
        if (!used[e])
            walk(edges[e][0], e);
    return out;
}
}
