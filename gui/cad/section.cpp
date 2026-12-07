#include "section.h"
#include "recognise.h"
#include "../fluid/vecmath.h"
#include <QHash>
#include <cmath>

namespace Cad {
using Fluid::Vec3;
namespace {
quint64 edgeKey(int a, int b) { return a < b ? (quint64(quint32(a)) << 32) | quint32(b) : (quint64(quint32(b)) << 32) | quint32(a); }
struct Segment { quint64 from, to; Vec3 a, b; int face = -1; bool used = false; };

// Moves p inside the plane onto the surface (Newton along the surface
// normal's in-plane part); p is kept when that direction runs along the plane normal.
Vec3 snapInPlane(const Fluid::Surface &s, const Fluid::PlaneFrame &fr, Vec3 p)
{
    for (int i = 0; i < 4; ++i) {
        const double d = surfaceDistance(s, p);
        const Vec3 n = surfaceNormal(s, p);
        const Vec3 m = n - fr.n * Fluid::dot(n, fr.n);
        const double along = Fluid::dot(n, m);
        if (!(along > 1e-6))
            return p;
        p = p - m * (d / along);
    }
    return p;
}

QVector<SectionCurve> section(const TriMesh &mesh, const QVector<int> &faceOfTriangle, const QVector<RefFace> *faces,
                              const Fluid::PlaneFrame &fr, double weld, bool snapFitted)
{
    const Vec3 n = Fluid::unit(fr.n);
    QVector<double> side(mesh.v.size());
    for (int i = 0; i < mesh.v.size(); ++i)
        side[i] = Fluid::dot(mesh.v[i] - fr.origin, n);
    const auto above = [&](int i) { return side[i] >= 0; };
    const auto crossing = [&](int a, int b) {
        const double t = side[a] / (side[a] - side[b]);
        return mesh.v[a] + (mesh.v[b] - mesh.v[a]) * t;
    };
    QVector<Segment> segments;
    QHash<quint64, QVector<int>> atEdge;
    for (int t = 0; t < mesh.t.size(); ++t) {
        const auto &tri = mesh.t[t];
        // Walking the triangle in order, the segment runs from the edge that
        // enters the upper side to the edge that leaves it, so neighbouring
        // triangles with agreeing orientation chain head to tail.
        int enter = -1, leave = -1;
        for (int k = 0; k < 3; ++k) {
            const int a = tri[k], b = tri[(k + 1) % 3];
            if (above(a) == above(b))
                continue;
            (above(b) ? enter : leave) = k;
        }
        if (enter < 0 || leave < 0)
            continue;
        Segment s;
        const int ea = tri[enter], eb = tri[(enter + 1) % 3], la = tri[leave], lb = tri[(leave + 1) % 3];
        s.from = edgeKey(ea, eb);
        s.to = edgeKey(la, lb);
        s.a = crossing(ea, eb);
        s.b = crossing(la, lb);
        s.face = faceOfTriangle.value(t, -1);
        atEdge[s.from] << segments.size();
        atEdge[s.to] << segments.size();
        segments << s;
    }
    const auto snap = [&](Vec3 p, int face) {
        if (!faces || face < 0 || face >= faces->size())
            return p;
        const auto &f = (*faces)[face];
        if (f.freeform || f.surface.type == Fluid::SurfaceType::Freeform || !(f.exact || snapFitted))
            return p;
        return snapInPlane(f.surface, fr, p);
    };
    const auto next = [&](quint64 edge) {
        for (int i : atEdge.value(edge))
            if (!segments[i].used)
                return i;
        return -1;
    };
    QVector<SectionCurve> out;
    // Open chains first, started at an edge only one segment touches (a mesh
    // border), then the closed loops that remain.
    QVector<int> starts;
    for (int i = 0; i < segments.size(); ++i)
        if (atEdge.value(segments[i].from).size() == 1 || atEdge.value(segments[i].to).size() == 1)
            starts << i;
    for (int i = 0; i < segments.size(); ++i)
        starts << i;
    for (int start : starts) {
        if (segments[start].used)
            continue;
        // Begin at the free end, so an open chain is walked once from end to end.
        quint64 edge = atEdge.value(segments[start].from).size() == 1 || atEdge.value(segments[start].to).size() != 1
                           ? segments[start].from : segments[start].to;
        const quint64 first = edge;
        SectionCurve curve;
        int at = start;
        while (at >= 0) {
            Segment &s = segments[at];
            s.used = true;
            const bool forward = s.from == edge;
            const Vec3 p = forward ? s.a : s.b, q = forward ? s.b : s.a;
            if (curve.points.isEmpty()) {
                curve.points << snap(p, s.face);
                curve.face << s.face;
            }
            curve.points << snap(q, s.face);
            curve.face << s.face;
            edge = forward ? s.to : s.from;
            if (edge == first) {
                curve.closed = true;
                break;
            }
            at = next(edge);
        }
        // Merge points closer than the weld tolerance (a vertex on the plane
        // gives the same point on several edges).
        SectionCurve merged;
        merged.closed = curve.closed;
        for (int i = 0; i < curve.points.size(); ++i) {
            if (!merged.points.isEmpty() && Fluid::norm(curve.points[i] - merged.points.last()) <= weld)
                continue;
            merged.points << curve.points[i];
            merged.face << curve.face[i];
        }
        if (merged.points.size() > 1 && Fluid::norm(merged.points.first() - merged.points.last()) <= weld) {
            merged.points.removeLast();
            merged.face.removeLast();
            merged.closed = true;
        }
        if (merged.points.size() < 2 || (merged.closed && merged.points.size() < 3))
            continue;
        out << merged;
    }
    return out;
}
}

QVector<SectionCurve> sectionMesh(const TriMesh &mesh, const Fluid::PlaneFrame &fr, double weldTolerance)
{
    return section(mesh, mesh.faceOf, nullptr, fr, weldTolerance, false);
}

QVector<SectionCurve> sectionMesh(const TriMesh &mesh, const QVector<RefFace> &faces, const Fluid::PlaneFrame &fr, double weldTolerance,
                                  bool snapFitted)
{
    QVector<int> faceOf(mesh.t.size(), -1);
    for (int f = 0; f < faces.size(); ++f)
        for (int t : faces[f].triangles)
            if (t >= 0 && t < faceOf.size())
                faceOf[t] = f;
    return section(mesh, faceOf, &faces, fr, weldTolerance, snapFitted);
}

QVector<QVector<QPointF>> toPlane(const QVector<SectionCurve> &curves, const Fluid::PlaneFrame &fr)
{
    QVector<QVector<QPointF>> out;
    for (const auto &c : curves) {
        QVector<QPointF> line;
        for (const auto &p : c.points)
            line << QPointF(Fluid::dot(p - fr.origin, fr.eu), Fluid::dot(p - fr.origin, fr.ev));
        if (c.closed && !c.points.isEmpty())
            line << line.first();
        out << line;
    }
    return out;
}
}
