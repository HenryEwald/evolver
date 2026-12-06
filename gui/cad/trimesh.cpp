#include "trimesh.h"
#include "../fluid/vecmath.h"
#include <QHash>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace Cad {
using Fluid::Vec3;
namespace {
struct Key3 {
    qint64 a, b, c;
    bool operator==(const Key3 &o) const { return a == o.a && b == o.b && c == o.c; }
};
size_t qHash(const Key3 &k, size_t seed = 0) { return qHashMulti(seed, k.a, k.b, k.c); }
Key3 bits(const Vec3 &p)
{
    // Exact coordinates as bit patterns; +0 and -0 weld together.
    const auto word = [](double x) { qint64 w; x = x == 0 ? 0.0 : x; std::memcpy(&w, &x, sizeof w); return w; };
    return {word(p.x), word(p.y), word(p.z)};
}
quint64 edgeKey(int a, int b)
{
    if (a > b)
        std::swap(a, b);
    return (quint64(quint32(a)) << 32) | quint32(b);
}
// Undirected edge -> the triangles that use it.
QHash<quint64, QVector<int>> edgeUses(const TriMesh &m)
{
    QHash<quint64, QVector<int>> uses;
    uses.reserve(m.t.size() * 3 / 2 + 1);
    for (int i = 0; i < m.t.size(); ++i)
        for (int k = 0; k < 3; ++k)
            uses[edgeKey(m.t[i][k], m.t[i][(k + 1) % 3])].append(i);
    return uses;
}
// +1 when triangle `tri` walks edge a->b, -1 when it walks b->a.
int direction(const std::array<int, 3> &tri, int a, int b)
{
    for (int k = 0; k < 3; ++k) {
        if (tri[k] == a && tri[(k + 1) % 3] == b)
            return 1;
        if (tri[k] == b && tri[(k + 1) % 3] == a)
            return -1;
    }
    return 0;
}
struct Orientation {
    QVector<int> component;                  // per triangle
    QVector<bool> flip;                      // per triangle: turned by the repair
    int components = 0;
};
// Breadth-first propagation across manifold edges; each component then
// faces outward (closed, by signed volume) or keeps its majority (open).
Orientation orient(const TriMesh &m, const QHash<quint64, QVector<int>> &uses)
{
    Orientation o;
    o.component.fill(-1, m.t.size());
    o.flip.fill(false, m.t.size());
    QVector<int> queue;
    for (int seed = 0; seed < m.t.size(); ++seed) {
        if (o.component[seed] >= 0)
            continue;
        const int c = o.components++;
        QVector<int> members;
        queue.clear();
        queue.append(seed);
        o.component[seed] = c;
        bool closed = true;
        for (int head = 0; head < queue.size(); ++head) {
            const int i = queue[head];
            members.append(i);
            for (int k = 0; k < 3; ++k) {
                const int a = m.t[i][k], b = m.t[i][(k + 1) % 3];
                const auto &list = uses.value(edgeKey(a, b));
                if (list.size() == 1)
                    closed = false;
                if (list.size() != 2)
                    continue;                // open or non-manifold: no propagation
                const int j = list[0] == i ? list[1] : list[0];
                if (o.component[j] >= 0)
                    continue;
                o.component[j] = c;
                const int di = direction(m.t[i], a, b) * (o.flip[i] ? -1 : 1);
                const int dj = direction(m.t[j], a, b);
                o.flip[j] = dj == di;           // consistent neighbours walk the edge in opposite directions
                queue.append(j);
            }
        }
        int turned = 0;
        double volume = 0;
        for (int i : members) {
            turned += o.flip[i];
            Vec3 p = m.v[m.t[i][0]], q = m.v[m.t[i][1]], r = m.v[m.t[i][2]];
            if (o.flip[i])
                std::swap(q, r);
            volume += Fluid::dot(p, Fluid::cross(q, r));
        }
        const bool invert = closed ? volume < 0 : turned * 2 > members.size();
        if (invert)
            for (int i : members)
                o.flip[i] = !o.flip[i];
    }
    return o;
}
MeshReport report(const TriMesh &m, const QHash<quint64, QVector<int>> &uses, const Orientation &o)
{
    MeshReport r;
    r.vertices = m.v.size();
    r.triangles = m.t.size();
    r.components = o.components;
    for (auto i = uses.cbegin(); i != uses.cend(); ++i) {
        if (i.value().size() == 1)
            ++r.openEdges;
        else if (i.value().size() > 2)
            ++r.nonManifoldEdges;
    }
    for (bool f : o.flip)
        r.flipped += f;
    r.watertight = !m.t.isEmpty() && r.openEdges == 0 && r.nonManifoldEdges == 0 && r.flipped == 0;
    if (!m.v.isEmpty()) {
        const double inf = std::numeric_limits<double>::infinity();
        r.boxMin = {inf, inf, inf};
        r.boxMax = {-inf, -inf, -inf};
        for (const auto &p : m.v) {
            r.boxMin = {std::min(r.boxMin.x, p.x), std::min(r.boxMin.y, p.y), std::min(r.boxMin.z, p.z)};
            r.boxMax = {std::max(r.boxMax.x, p.x), std::max(r.boxMax.y, p.y), std::max(r.boxMax.z, p.z)};
        }
    }
    if (r.openEdges)
        r.warnings << QString("%1 open edges: the surface has holes or gaps").arg(r.openEdges);
    if (r.nonManifoldEdges)
        r.warnings << QString("%1 edges are shared by more than two triangles").arg(r.nonManifoldEdges);
    return r;
}
}

MeshReport inspect(const TriMesh &m)
{
    const auto uses = edgeUses(m);
    return report(m, uses, orient(m, uses));
}

MeshReport heal(TriMesh &m, double weldTolerance, bool fixOrientation)
{
    QStringList notes;
    // 1. Weld on a grid of cell size weldTolerance; a vertex joins the first
    // earlier vertex within tolerance among the 27 neighbouring cells.
    const double h = weldTolerance > 0 ? weldTolerance : 0;
    QVector<int> map(m.v.size());
    QVector<Vec3> kept;
    kept.reserve(m.v.size());
    if (h > 0) {
        QHash<Key3, QVector<int>> grid;
        const auto cell = [&](const Vec3 &p) {
            return Key3{qint64(std::floor(p.x / h)), qint64(std::floor(p.y / h)), qint64(std::floor(p.z / h))};
        };
        for (int i = 0; i < m.v.size(); ++i) {
            const auto c = cell(m.v[i]);
            int found = -1;
            for (int dx = -1; dx <= 1 && found < 0; ++dx)
                for (int dy = -1; dy <= 1 && found < 0; ++dy)
                    for (int dz = -1; dz <= 1 && found < 0; ++dz)
                        for (int j : grid.value(Key3{c.a + dx, c.b + dy, c.c + dz}))
                            if (Fluid::norm(kept[j] - m.v[i]) <= h) {
                                found = j;
                                break;
                            }
            if (found < 0) {
                found = kept.size();
                kept.append(m.v[i]);
                grid[c].append(found);
            }
            map[i] = found;
        }
    } else {
        QHash<Key3, int> exact;
        for (int i = 0; i < m.v.size(); ++i) {
            const Key3 key = bits(m.v[i]);
            auto it = exact.constFind(key);
            if (it == exact.cend()) {
                it = exact.insert(key, kept.size());
                kept.append(m.v[i]);
            }
            map[i] = it.value();
        }
    }
    if (kept.size() < m.v.size())
        notes << QString("Welded %1 vertices").arg(m.v.size() - kept.size());
    // 2. Drop degenerate and duplicate triangles.
    QVector<std::array<int, 3>> triangles;
    QVector<int> faceOf;
    QSet<Key3> seen;
    int degenerate = 0, duplicate = 0;
    for (int i = 0; i < m.t.size(); ++i) {
        std::array<int, 3> t{map[m.t[i][0]], map[m.t[i][1]], map[m.t[i][2]]};
        if (t[0] == t[1] || t[1] == t[2] || t[0] == t[2]) {
            ++degenerate;
            continue;
        }
        auto sorted = t;
        std::sort(sorted.begin(), sorted.end());
        const Key3 key{sorted[0], sorted[1], sorted[2]};
        if (seen.contains(key)) {
            ++duplicate;
            continue;
        }
        seen.insert(key);
        triangles.append(t);
        if (!m.faceOf.isEmpty())
            faceOf.append(m.faceOf.value(i, -1));
    }
    if (degenerate)
        notes << QString("Removed %1 degenerate triangles").arg(degenerate);
    if (duplicate)
        notes << QString("Removed %1 duplicate triangles").arg(duplicate);
    // Drop unused vertices so the counts describe the surface.
    QVector<int> used(kept.size(), -1);
    QVector<Vec3> compact;
    for (auto &t : triangles)
        for (int &k : t) {
            if (used[k] < 0) {
                used[k] = compact.size();
                compact.append(kept[k]);
            }
            k = used[k];
        }
    m.v = compact;
    m.t = triangles;
    m.faceOf = faceOf;
    // 3. Orientation.
    const auto uses = edgeUses(m);
    const auto o = orient(m, uses);
    int flipped = 0;
    if (fixOrientation) {
        for (int i = 0; i < m.t.size(); ++i)
            if (o.flip[i]) {
                std::swap(m.t[i][1], m.t[i][2]);
                ++flipped;
            }
        if (flipped)
            notes << QString("Reoriented %1 triangles").arg(flipped);
    }
    MeshReport r = fixOrientation ? report(m, uses, orient(m, uses)) : report(m, uses, o);
    if (fixOrientation)
        r.flipped = flipped;
    r.watertight = !m.t.isEmpty() && r.openEdges == 0 && r.nonManifoldEdges == 0;
    r.warnings = notes + r.warnings;
    return r;
}
}
