#include "recognise.h"
#include "fit.h"
#include "../fluid/vecmath.h"
#include <QHash>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace Cad {
using Fluid::Surface;
using Fluid::SurfaceType;
using Fluid::Vec3;
namespace {
quint64 edgeKey(int a, int b) { return (quint64(quint32(std::min(a, b))) << 32) | quint32(std::max(a, b)); }

// Triangle normals, areas and edge adjacency.
struct Topology {
    const TriMesh &mesh;
    QVector<Vec3> normal, centre;
    QVector<double> area;
    QHash<quint64, QVector<int>> edges;
    QVector<QVector<int>> neighbours;
    explicit Topology(const TriMesh &m) : mesh(m)
    {
        const int n = m.t.size();
        normal.resize(n);
        centre.resize(n);
        area.resize(n);
        neighbours.resize(n);
        for (int t = 0; t < n; ++t) {
            const auto &tri = m.t[t];
            const Vec3 a = m.v[tri[0]], b = m.v[tri[1]], c = m.v[tri[2]];
            const Vec3 x = Fluid::cross(b - a, c - a);
            area[t] = 0.5 * Fluid::norm(x);
            normal[t] = Fluid::unit(x);
            centre[t] = (a + b + c) * (1.0 / 3);
            for (int k = 0; k < 3; ++k)
                edges[edgeKey(tri[k], tri[(k + 1) % 3])].push_back(t);
        }
        for (auto it = edges.cbegin(); it != edges.cend(); ++it)
            for (int t : it.value())
                for (int u : it.value())
                    if (t != u && !neighbours[t].contains(u))
                        neighbours[t].push_back(u);
        // QHash order changes from run to run; region growing must not.
        for (auto &list : neighbours)
            std::sort(list.begin(), list.end());
    }
    double dihedral(int t, int u) const
    {
        return std::acos(std::clamp(Fluid::dot(normal[t], normal[u]), -1.0, 1.0)) * 180 / M_PI;
    }
    // Estimated sagitta of the tessellation: median over smoothly curved edges of d theta / 8.
    double chordHeight(double angleDegrees) const
    {
        QVector<double> h;
        for (auto it = edges.cbegin(); it != edges.cend(); ++it) {
            if (it.value().size() != 2)
                continue;
            const int t = it.value()[0], u = it.value()[1];
            const double theta = dihedral(t, u);
            if (theta > 0.5 && theta < angleDegrees)
                h << Fluid::norm(centre[t] - centre[u]) * theta * M_PI / 180 / 8;
        }
        if (h.isEmpty())
            return 0;
        std::nth_element(h.begin(), h.begin() + h.size() / 2, h.end());
        return h[h.size() / 2];
    }
};

int typeRank(SurfaceType t)
{
    switch (t) {
    case SurfaceType::Plane: return 0;
    case SurfaceType::Sphere: return 1;
    case SurfaceType::Cylinder: return 2;
    case SurfaceType::Cone: return 3;
    case SurfaceType::Torus: return 4;
    default: return 5;
    }
}
const SurfaceType fitted[] = {SurfaceType::Plane, SurfaceType::Sphere, SurfaceType::Cylinder, SurfaceType::Cone, SurfaceType::Torus};
const int leastPoints[] = {3, 4, 5, 6, 7};

// Unique vertices of the triangles with area-weighted normals, at most 2000 (even stride).
void samples(const Topology &g, const QVector<int> &tris, QVector<Vec3> &p, QVector<Vec3> &n)
{
    QHash<int, Vec3> sum;
    for (int t : tris)
        for (int v : g.mesh.t[t])
            sum[v] = sum.value(v) + g.normal[t] * g.area[t];
    QVector<int> ids = sum.keys().toVector();
    std::sort(ids.begin(), ids.end());
    const int stride = std::max<int>(1, (ids.size() + 1999) / 2000);
    p.clear();
    n.clear();
    for (int i = 0; i < ids.size(); i += stride) {
        p << g.mesh.v[ids[i]];
        n << Fluid::unit(sum.value(ids[i]));
    }
}

FitResult fitType(SurfaceType type, const QVector<Vec3> &p, const QVector<Vec3> &n)
{
    switch (type) {
    case SurfaceType::Plane: return fitPlane(p);
    case SurfaceType::Sphere: return fitSphere(p);
    case SurfaceType::Cylinder: return fitCylinder(p, n);
    case SurfaceType::Cone: return fitCone(p, n);
    case SurfaceType::Torus: return fitTorus(p, n);
    default: return {};
    }
}

struct Candidate {
    Surface surface;
    QVector<int> tris;
    double area = 0, score = 0, rms = 0;
};

class Recogniser {
public:
    Recogniser(const TriMesh &m, const RecogniseOptions &o) : g(m), options(o)
    {
        tol = o.tolerance + 0.05 * g.chordHeight(o.angleDegrees);
        cosAngle = std::cos(o.angleDegrees * M_PI / 180);
        owner.fill(-1, m.t.size());
    }
    const Topology g;
    RecogniseOptions options;
    double tol = 0, cosAngle = 1;
    QVector<int> owner;   // face per triangle, -1 unassigned

    bool accepts(const Surface &s, int t) const
    {
        for (int v : g.mesh.t[t])
            if (!(std::fabs(surfaceDistance(s, g.mesh.v[v])) <= tol))
                return false;
        return std::fabs(Fluid::dot(g.normal[t], surfaceNormal(s, g.centre[t]))) >= cosAngle;
    }
    QVector<int> ring(int seed, int depth, bool smooth) const
    {
        QVector<int> out{seed};
        QSet<int> seen{seed};
        int begin = 0;
        for (int level = 0; level < depth; ++level) {
            const int end = out.size();
            for (int i = begin; i < end; ++i)
                for (int u : g.neighbours[out[i]])
                    if (owner[u] < 0 && !seen.contains(u) && (!smooth || g.dihedral(out[i], u) < options.angleDegrees)) {
                        seen.insert(u);
                        out << u;
                    }
            begin = end;
        }
        return out;
    }
    // The connected unassigned triangles a surface claims from seed, refit as it doubles.
    Candidate support(SurfaceType type, Surface s, int seed) const
    {
        Candidate c;
        if (!accepts(s, seed))
            return c;
        QSet<int> in{seed}, rejected;
        QVector<int> queue{seed};
        int refitAt = 8, fittedAt = 0;
        // Refits on what is claimed and admits the earlier rejects that now fit.
        const auto refit = [&] {
            fittedAt = queue.size();
            QVector<Vec3> p, n;
            samples(g, queue, p, n);
            const auto r = fitType(type, p, n);
            if (!r.ok || r.maxError > tol)
                return;
            s = r.surface;
            QList<int> order = rejected.values();
            std::sort(order.begin(), order.end());
            for (int u : order)
                if (!in.contains(u) && accepts(s, u)) {
                    in.insert(u);
                    queue << u;
                }
            rejected.clear();
        };
        for (int i = 0;; ++i) {
            if (i == queue.size()) {
                if (rejected.isEmpty() || queue.size() == fittedAt || queue.size() < 4)
                    break;
                refit();
                if (i == queue.size())
                    break;
            }
            for (int u : g.neighbours[queue[i]]) {
                if (owner[u] >= 0 || in.contains(u))
                    continue;
                if (accepts(s, u)) {
                    in.insert(u);
                    queue << u;
                    rejected.remove(u);
                } else {
                    rejected.insert(u);
                }
            }
            if (queue.size() >= refitAt) {
                refitAt = queue.size() * 2;
                refit();
            }
        }
        c.surface = s;
        c.tris = queue;
        for (int t : queue)
            c.area += g.area[t];
        c.score = c.area / std::pow(1.1, typeRank(type));
        return c;
    }
    // FIX-009: a short extrusion (two vertex rings) also fits a sphere centred
    // at mid-thickness. Its triangle normals are all perpendicular to the
    // extrusion direction, which a sphere's never are: the region is ruled,
    // and the cylinder fit must win. Smallest eigenvalue of the area-weighted
    // normal scatter, relative to its trace.
    bool ruled(const QVector<int> &tris) const
    {
        double m[3][3] = {}, trace = 0;
        for (int t : tris) {
            const Vec3 n = g.normal[t];
            const double c[3] = {n.x, n.y, n.z};
            for (int a = 0; a < 3; ++a)
                for (int b = 0; b < 3; ++b)
                    m[a][b] += g.area[t] * c[a] * c[b];
        }
        trace = m[0][0] + m[1][1] + m[2][2];
        if (!(trace > 0))
            return false;
        // Smallest root of the characteristic cubic of the symmetric matrix.
        const double p1 = m[0][1] * m[0][1] + m[0][2] * m[0][2] + m[1][2] * m[1][2];
        const double q = trace / 3;
        const double p2 = (m[0][0] - q) * (m[0][0] - q) + (m[1][1] - q) * (m[1][1] - q) + (m[2][2] - q) * (m[2][2] - q) + 2 * p1;
        const double p = std::sqrt(p2 / 6);
        if (!(p > 0))
            return false;
        double B[3][3];
        for (int a = 0; a < 3; ++a)
            for (int b = 0; b < 3; ++b)
                B[a][b] = (m[a][b] - (a == b ? q : 0)) / p;
        const double det = B[0][0] * (B[1][1] * B[2][2] - B[1][2] * B[2][1]) - B[0][1] * (B[1][0] * B[2][2] - B[1][2] * B[2][0])
                         + B[0][2] * (B[1][0] * B[2][1] - B[1][1] * B[2][0]);
        const double phi = std::acos(std::clamp(det / 2, -1.0, 1.0)) / 3;
        const double smallest = q + 2 * p * std::cos(phi + 2 * M_PI / 3);
        return smallest <= 1e-6 * trace;
    }
    QVector<int> seeds() const
    {
        QVector<int> free;
        for (int t = 0; t < owner.size(); ++t)
            if (owner[t] < 0)
                free << t;
        QVector<int> byArea = free;
        std::stable_sort(byArea.begin(), byArea.end(), [&](int a, int b) { return g.area[a] > g.area[b]; });
        QVector<int> out = byArea.mid(0, 16);
        const int step = std::max<int>(1, free.size() / 32);
        for (int i = 0; i < free.size() && out.size() < 48; i += step)
            if (!out.contains(free[i]))
                out << free[i];
        return out;
    }
    QVector<Candidate> faces;

    bool run(const std::function<bool(int)> &progress)
    {
        const int total = owner.size();
        int assigned = 0;
        while (assigned < total) {
            if (progress && !progress(int(80.0 * assigned / std::max(1, total))))
                return false;
            QVector<Candidate> found;
            const int percent = int(80.0 * assigned / std::max(1, total));
            for (int seed : seeds()) {
                // U3 step 2: one round can take seconds on a large mesh; poll
                // for cancellation per seed, not only per round.
                if (progress && !progress(percent))
                    return false;
                const QVector<int> hoods[] = {ring(seed, 1, true), ring(seed, 2, true), ring(seed, 2, false)};
                for (const auto &hood : hoods) {
                    QVector<Vec3> p, n;
                    samples(g, hood, p, n);
                    for (int k = 0; k < 5; ++k) {
                        if (p.size() < leastPoints[k])
                            continue;
                        const auto r = fitType(fitted[k], p, n);
                        if (!r.ok || r.maxError > tol)
                            continue;
                        auto c = support(fitted[k], r.surface, seed);
                        if (!c.tris.isEmpty() && c.area >= options.minArea && !(fitted[k] == SurfaceType::Sphere && ruled(c.tris)))
                            found << c;
                    }
                }
            }
            std::stable_sort(found.begin(), found.end(), [](const Candidate &a, const Candidate &b) {
                if (a.score != b.score)
                    return a.score > b.score;
                return typeRank(a.surface.type) < typeRank(b.surface.type);
            });
            // FIX-009: two tangent planes can each take a strip from a
            // complete fillet. Keep a ruled cylinder intact when its normals
            // span more than a single plane could accept. A nearly flat
            // large-radius fit must still compete with planes by area.
            // Do not promote thin cylindrical strips cut from a dome over
            // its higher-scoring sphere fit. Ruled sphere fits were
            // already excluded above, including the two-ring arc walls.
            QHash<int,double> sphereScores;
            for (const auto &c : found)
                if (c.surface.type == SurfaceType::Sphere)
                    for (int t : c.tris)
                        if (!sphereScores.contains(t))
                            sphereScores.insert(t,c.score);
            std::stable_partition(found.begin(), found.end(), [&](const Candidate &c) {
                if (c.surface.type != SurfaceType::Cylinder ||
                    std::any_of(c.tris.cbegin(), c.tris.cend(), [&](int t) { return sphereScores.value(t) > c.score; }) ||
                    !ruled(c.tris))
                    return false;
                const auto first = g.normal[c.tris.first()];
                const double limit = std::cos(2 * options.angleDegrees * M_PI / 180);
                for (int t : c.tris)
                    if (std::fabs(Fluid::dot(first, g.normal[t])) < limit)
                        return true;
                return false;
            });
            QSet<int> taken;
            int kept = 0;
            for (const auto &c : found) {
                bool clash = false;
                for (int t : c.tris)
                    if (taken.contains(t) || owner[t] >= 0) {
                        clash = true;
                        break;
                    }
                if (clash)
                    continue;
                for (int t : c.tris) {
                    taken.insert(t);
                    owner[t] = faces.size();
                }
                faces << c;
                assigned += c.tris.size();
                ++kept;
            }
            if (kept)
                continue;
            // Nothing fits: the smooth region around the first seed is freeform.
            const auto s = seeds();
            if (s.isEmpty())
                break;
            Candidate f;
            f.surface.type = SurfaceType::Freeform;
            f.tris = ring(s[0], total, true);
            for (int t : f.tris) {
                owner[t] = faces.size();
                f.area += g.area[t];
            }
            faces << f;
            assigned += f.tris.size();
        }
        return true;
    }
    // Neighbouring faces on one surface (or both freeform) become one face.
    void merge()
    {
        QVector<int> parent(faces.size());
        std::iota(parent.begin(), parent.end(), 0);
        const std::function<int(int)> root = [&](int x) { while (parent[x] != x) x = parent[x] = parent[parent[x]]; return x; };
        const auto onSurface = [&](const Candidate &a, const Candidate &b) {
            if (a.surface.type != b.surface.type)
                return false;
            if (a.surface.type == SurfaceType::Freeform)
                return true;
            for (int i = 0; i < b.tris.size(); i += std::max<int>(1, b.tris.size() / 200))
                if (!accepts(a.surface, b.tris[i]))
                    return false;
            return true;
        };
        // In key order: which face's surface a merged group keeps must not
        // follow QHash order.
        QList<quint64> keys = g.edges.keys();
        std::sort(keys.begin(), keys.end());
        for (const quint64 key : keys) {
            const auto &ts = g.edges[key];
            for (int i = 0; i + 1 < ts.size(); ++i) {
                const int a = root(owner[ts[i]]), b = root(owner[ts[i + 1]]);
                if (a != b && onSurface(faces[a], faces[b]) && onSurface(faces[b], faces[a]))
                    parent[b] = a;
            }
        }
        QVector<Candidate> out;
        QHash<int, int> index;
        for (int f = 0; f < faces.size(); ++f) {
            const int r = root(f);
            if (!index.contains(r)) {
                index.insert(r, out.size());
                Candidate c;
                c.surface = faces[r].surface;
                out << c;
            }
            auto &c = out[index.value(r)];
            c.tris += faces[f].tris;
            c.area += faces[f].area;
        }
        faces = out;
        for (int f = 0; f < faces.size(); ++f)
            for (int t : faces[f].tris)
                owner[t] = f;
    }
    // Final least-squares surface and RMS residual per face, same type.
    void refit()
    {
        for (auto &c : faces) {
            QVector<Vec3> p, n;
            samples(g, c.tris, p, n);
            if (c.surface.type == SurfaceType::Freeform) {
                Vec3 sum, normal;
                for (const auto &q : p)
                    sum = sum + q;
                for (int t : c.tris)
                    normal = normal + g.normal[t] * g.area[t];
                c.surface.point = p.isEmpty() ? sum : sum * (1.0 / p.size());
                c.surface.axis = Fluid::unit(normal);
                c.rms = 0;
                continue;
            }
            const auto r = fitType(c.surface.type, p, n);
            if (r.ok && r.maxError <= 2 * tol)
                c.surface = r.surface;
            double s = 0;
            for (const auto &q : p) {
                const double d = surfaceDistance(c.surface, q);
                s += d * d;
            }
            c.rms = p.isEmpty() ? 0 : std::sqrt(s / p.size());
        }
    }
    QVector<Fluid::Loop> loops(const Candidate &c, int f) const
    {
        QHash<int, QVector<int>> next;   // boundary edges a -> b in triangle orientation
        int count = 0;
        for (int t : c.tris) {
            const auto &tri = g.mesh.t[t];
            for (int k = 0; k < 3; ++k) {
                const int a = tri[k], b = tri[(k + 1) % 3];
                const auto &share = g.edges.value(edgeKey(a, b));
                bool inside = share.size() == 2;
                for (int u : share)
                    if (u != t && owner[u] != f)
                        inside = false;
                if (!inside) {
                    next[a] << b;
                    ++count;
                }
            }
        }
        QVector<Fluid::Loop> out;
        QList<int> starts = next.keys();
        std::sort(starts.begin(), starts.end());
        for (int start : starts) {
            while (!next.value(start).isEmpty()) {
                Fluid::Loop loop;
                loop.sampled = true;
                int at = start;
                for (int guard = 0; guard <= count; ++guard) {
                    auto &out = next[at];
                    if (out.isEmpty())
                        break;
                    const int to = out.takeFirst();
                    loop.points << g.mesh.v[at];
                    loop.curveKind << 0;
                    at = to;
                    if (at == start)
                        break;
                }
                if (loop.points.size() >= 2)
                    out << loop;
            }
        }
        const auto perimeter = [](const Fluid::Loop &l) {
            double s = 0;
            for (int i = 0; i < l.points.size(); ++i)
                s += Fluid::norm(l.points[(i + 1) % l.points.size()] - l.points[i]);
            return s;
        };
        std::stable_sort(out.begin(), out.end(), [&](const Fluid::Loop &a, const Fluid::Loop &b) { return perimeter(a) > perimeter(b); });
        return out;
    }
};

Vec3 radial(const Surface &s, const Vec3 &p, double &along, double &rho)
{
    const Vec3 d = p - s.point;
    along = Fluid::dot(d, s.axis);
    const Vec3 r = d - s.axis * along;
    rho = Fluid::norm(r);
    if (rho > 0)
        return r * (1 / rho);
    return Fluid::frame({}, s.axis).eu;
}

QString lengthText(double x) { return QString::number(qRound64(x * 1e6)); }   // micrometres
QString directionText(Vec3 a, bool canonical)
{
    if (canonical) {
        const double lead = std::fabs(a.x) > 1e-9 ? a.x : std::fabs(a.y) > 1e-9 ? a.y : a.z;
        if (lead < 0)
            a = a * -1;
    }
    return QString("%1,%2,%3").arg(qRound64(a.x * 1000)).arg(qRound64(a.y * 1000)).arg(qRound64(a.z * 1000));
}
QString pointText(Vec3 p) { return lengthText(p.x) + "," + lengthText(p.y) + "," + lengthText(p.z); }
}

double surfaceDistance(const Surface &s, const Vec3 &p)
{
    double along = 0, rho = 0;
    switch (s.type) {
    case SurfaceType::Plane: return Fluid::dot(p - s.point, s.axis);
    case SurfaceType::Sphere: return Fluid::norm(p - s.point) - s.radius;
    case SurfaceType::Cylinder: radial(s, p, along, rho); return rho - s.radius;
    case SurfaceType::Cone: radial(s, p, along, rho); return (rho - s.k * (along - s.s0)) / std::sqrt(1 + s.k * s.k);
    case SurfaceType::Torus: radial(s, p, along, rho); return std::hypot(rho - s.radius, along) - s.minor;
    default: return 0;
    }
}

Vec3 surfaceNormal(const Surface &s, const Vec3 &p)
{
    double along = 0, rho = 0;
    switch (s.type) {
    case SurfaceType::Plane: return Fluid::unit(s.axis);
    case SurfaceType::Sphere: {
        const Vec3 d = p - s.point;
        return Fluid::norm(d) > 0 ? Fluid::unit(d) : s.axis;
    }
    case SurfaceType::Cylinder: return radial(s, p, along, rho);
    case SurfaceType::Cone: {
        const Vec3 e = radial(s, p, along, rho);
        return Fluid::unit(e - s.axis * s.k);
    }
    case SurfaceType::Torus: {
        const Vec3 e = radial(s, p, along, rho);
        const Vec3 n = e * (rho - s.radius) + s.axis * along;
        return Fluid::norm(n) > 0 ? Fluid::unit(n) : s.axis;
    }
    default: return Fluid::unit(s.axis);
    }
}

QByteArray fingerprint(const RefFace &f)
{
    const auto &s = f.surface;
    QString text;
    switch (s.type) {
    case SurfaceType::Plane: {
        Vec3 n = Fluid::unit(s.axis);
        const double lead = std::fabs(n.x) > 1e-9 ? n.x : std::fabs(n.y) > 1e-9 ? n.y : n.z;
        if (lead < 0)
            n = n * -1;
        text = "plane|" + directionText(n, false) + "|" + lengthText(Fluid::dot(s.point, n));
        break;
    }
    case SurfaceType::Sphere: text = "sphere|" + pointText(s.point) + "|" + lengthText(s.radius); break;
    case SurfaceType::Cylinder: {
        const Vec3 a = Fluid::unit(s.axis), foot = s.point - a * Fluid::dot(s.point, a);
        text = "cylinder|" + directionText(a, true) + "|" + pointText(foot) + "|" + lengthText(s.radius);
        break;
    }
    case SurfaceType::Cone:
        text = "cone|" + directionText(s.axis, false) + "|" + pointText(s.point + s.axis * s.s0) + "|" + QString::number(qRound64(s.k * 10000));
        break;
    case SurfaceType::Torus:
        text = "torus|" + directionText(s.axis, true) + "|" + pointText(s.point) + "|" + lengthText(s.radius) + "|" + lengthText(s.minor);
        break;
    default: text = "freeform|" + pointText(s.point); break;
    }
    // Area in square millimetres to three significant figures.
    text += "|" + QString::number(f.area * 1e6, 'g', 3);
    return text.toUtf8();
}

QVector<RefFace> recognise(const TriMesh &mesh, const RecogniseOptions &options, const std::function<bool(int)> &progress)
{
    if (mesh.t.isEmpty())
        return {};
    Recogniser r(mesh, options);
    if (mesh.faceOf.size() == mesh.t.size()) {
        // B-rep faces are the regions: one fit each, freeform when none is under tolerance.
        QMap<int, QVector<int>> groups;
        for (int t = 0; t < mesh.t.size(); ++t)
            groups[mesh.faceOf[t]] << t;
        for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
            Candidate c;
            c.tris = it.value();
            QVector<Vec3> p, n;
            samples(r.g, c.tris, p, n);
            const auto f = fitBest(p, n, r.tol);
            c.surface = f.ok ? f.surface : Surface{SurfaceType::Freeform, {}, {}, 0, 0, 0, 0, {}, {}};
            for (int t : c.tris) {
                c.area += r.g.area[t];
                r.owner[t] = r.faces.size();
            }
            r.faces << c;
        }
    } else {
        if (!r.run(progress))
            return {};
        r.merge();
    }
    if (progress && !progress(85))
        return {};
    r.refit();
    // Largest first; ties by first triangle, so the order is reproducible.
    QVector<int> order(r.faces.size());
    std::iota(order.begin(), order.end(), 0);
    for (auto &c : r.faces)
        std::sort(c.tris.begin(), c.tris.end());
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        if (r.faces[a].area != r.faces[b].area)
            return r.faces[a].area > r.faces[b].area;
        return r.faces[a].tris.value(0) < r.faces[b].tris.value(0);
    });
    QVector<RefFace> out;
    for (int f : order) {
        const auto &c = r.faces[f];
        RefFace face;
        face.index = out.size();
        face.surface = c.surface;
        face.triangles = c.tris;
        face.area = c.area;
        face.residual = c.rms;
        face.freeform = c.surface.type == SurfaceType::Freeform;
        face.loops = r.loops(c, f);
        face.fingerprint = fingerprint(face);
        out << face;
    }
    if (progress)
        progress(100);
    return out;
}

void scaleFaces(QVector<RefFace> &faces, double factor)
{
    for (auto &f : faces) {
        f.surface.point = f.surface.point * factor;
        f.surface.radius *= factor;
        f.surface.minor *= factor;
        f.surface.s0 *= factor;
        for (auto &l : f.loops)
            for (auto &p : l.points)
                p = p * factor;
        f.residual *= factor;
        f.area *= factor * factor;
        f.fingerprint = fingerprint(f);
    }
}

QVector<int> sameType(const QVector<RefFace> &faces, int face, double tolerance)
{
    QVector<int> out;
    if (face < 0 || face >= faces.size())
        return out;
    const auto &s = faces[face].surface;
    for (int i = 0; i < faces.size(); ++i) {
        const auto &o = faces[i].surface;
        if (o.type != s.type)
            continue;
        bool same = true;
        switch (s.type) {
        case SurfaceType::Sphere:
        case SurfaceType::Cylinder: same = std::fabs(o.radius - s.radius) <= tolerance; break;
        case SurfaceType::Torus: same = std::fabs(o.radius - s.radius) <= tolerance && std::fabs(o.minor - s.minor) <= tolerance; break;
        case SurfaceType::Cone: same = std::fabs(std::atan(o.k) - std::atan(s.k)) <= 1e-3; break;
        default: break;
        }
        if (same)
            out << i;
    }
    return out;
}

namespace {
// Face pairs across shared edges with the smallest dihedral angle between their triangles there.
QHash<quint64, double> faceJoins(const TriMesh &mesh, const QVector<RefFace> &faces)
{
    QVector<int> owner(mesh.t.size(), -1);
    for (const auto &f : faces)
        for (int t : f.triangles)
            if (t >= 0 && t < owner.size())
                owner[t] = f.index;
    Topology g(mesh);
    QHash<quint64, double> joins;
    for (auto it = g.edges.cbegin(); it != g.edges.cend(); ++it) {
        const auto &ts = it.value();
        for (int i = 0; i < ts.size(); ++i)
            for (int j = i + 1; j < ts.size(); ++j) {
                const int a = owner[ts[i]], b = owner[ts[j]];
                if (a < 0 || b < 0 || a == b)
                    continue;
                const quint64 key = edgeKey(a, b);
                const double angle = g.dihedral(ts[i], ts[j]);
                joins[key] = joins.contains(key) ? std::min(joins.value(key), angle) : angle;
            }
    }
    return joins;
}
}

QVector<int> tangentChain(const TriMesh &mesh, const QVector<RefFace> &faces, int face, double angleDegrees)
{
    if (face < 0 || face >= faces.size())
        return {};
    const auto joins = faceJoins(mesh, faces);
    QVector<int> out{face};
    for (int i = 0; i < out.size(); ++i)
        for (int other = 0; other < faces.size(); ++other) {
            const quint64 key = edgeKey(out[i], other);
            if (!out.contains(other) && joins.contains(key) && joins.value(key) < angleDegrees)
                out << other;
        }
    std::sort(out.begin(), out.end());
    return out;
}

QVector<int> coplanar(const QVector<RefFace> &faces, int face, double tolerance)
{
    if (face < 0 || face >= faces.size())
        return {};
    const auto &s = faces[face].surface;
    if (s.type != SurfaceType::Plane)
        return {face};
    QVector<int> out;
    const Vec3 n = Fluid::unit(s.axis);
    for (int i = 0; i < faces.size(); ++i) {
        const auto &o = faces[i].surface;
        if (o.type == SurfaceType::Plane && Fluid::norm(Fluid::cross(n, Fluid::unit(o.axis))) <= 1e-3
            && std::fabs(Fluid::dot(o.point - s.point, n)) <= tolerance)
            out << i;
    }
    return out;
}

namespace {
// Moller-Trumbore: distance along the ray, or -1.
double hit(const Vec3 &o, const Vec3 &d, const Vec3 &a, const Vec3 &b, const Vec3 &c)
{
    const Vec3 e1 = b - a, e2 = c - a, h = Fluid::cross(d, e2);
    const double det = Fluid::dot(e1, h);
    if (std::fabs(det) < 1e-30)
        return -1;
    const double inv = 1 / det;
    const Vec3 s = o - a;
    const double u = inv * Fluid::dot(s, h);
    if (u < 0 || u > 1)
        return -1;
    const Vec3 q = Fluid::cross(s, e1);
    const double v = inv * Fluid::dot(d, q);
    if (v < 0 || u + v > 1)
        return -1;
    return inv * Fluid::dot(e2, q);
}
}

QVector<int> facingCavity(const TriMesh &mesh, const QVector<RefFace> &faces)
{
    Topology g(mesh);
    double size = 0;
    for (const auto &p : mesh.v)
        size = std::max(size, Fluid::norm(p - mesh.v.value(0)));
    const double eps = 1e-9 * std::max(size, 1e-12);
    QVector<int> facing;
    for (const auto &f : faces) {
        QVector<int> tris = f.triangles;
        std::stable_sort(tris.begin(), tris.end(), [&](int a, int b) { return g.area[a] > g.area[b]; });
        int votes = 0, tried = 0;
        for (int t : tris.mid(0, 3)) {
            ++tried;
            const Vec3 o = g.centre[t] + g.normal[t] * eps, d = g.normal[t];
            for (int u = 0; u < mesh.t.size(); ++u) {
                if (u == t)
                    continue;
                const auto &tri = mesh.t[u];
                if (hit(o, d, mesh.v[tri[0]], mesh.v[tri[1]], mesh.v[tri[2]]) > eps) {
                    ++votes;
                    break;
                }
            }
        }
        if (tried && 2 * votes > tried)
            facing << f.index;
    }
    return facing;
}

QVector<int> wettedSide(const TriMesh &mesh, const QVector<RefFace> &faces)
{
    const QVector<int> facing = facingCavity(mesh, faces);
    QVector<int> all;
    for (const auto &f : faces)
        all << f.index;
    if (facing.isEmpty())
        return all;
    // The largest connected group of faces that face a cavity.
    const auto joins = faceJoins(mesh, faces);
    QVector<int> best;
    double bestArea = -1;
    QSet<int> done;
    for (int start : facing) {
        if (done.contains(start))
            continue;
        QVector<int> group{start};
        done.insert(start);
        for (int i = 0; i < group.size(); ++i)
            for (int other : facing)
                if (!done.contains(other) && joins.contains(edgeKey(group[i], other))) {
                    done.insert(other);
                    group << other;
                }
        double area = 0;
        for (int f : group)
            area += faces[f].area;
        if (area > bestArea) {
            bestArea = area;
            best = group;
        }
    }
    std::sort(best.begin(), best.end());
    return best;
}
}
