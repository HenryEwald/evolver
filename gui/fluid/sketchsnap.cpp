// gui/fluid/sketchsnap.cpp
#include "sketchsnap.h"
#include "sketchgeom.h"
#include <QMap>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Fluid {
namespace {
struct Curve {
    int id = -1;
    EntityKind kind = EntityKind::Line;
    QPointF a;
    QPointF b;
    QPointF centre;
    double radius = 0;
    QVector<QPointF> poly;   // Spline: sampled polyline (R4)
};

double distance(QPointF p, QPointF q)
{
    return std::hypot(p.x() - q.x(), p.y() - q.y());
}

double cross(QPointF p, QPointF q)
{
    return p.x() * q.y() - p.y() * q.x();
}

double dot(QPointF p, QPointF q)
{
    return p.x() * q.x() + p.y() * q.y();
}

double angleAbout(QPointF p, QPointF centre)
{
    const double a = std::atan2(p.y() - centre.y(), p.x() - centre.x());
    return a < 0 ? a + 2 * M_PI : a;
}

bool withinCurve(const Curve &c, QPointF p)
{
    if (c.kind == EntityKind::Circle || c.kind == EntityKind::Spline)
        return true;
    if (c.kind == EntityKind::Line) {
        const QPointF d = c.b - c.a;
        const double t = dot(p - c.a, d) / std::max(dot(d, d), 1e-300);
        return t >= -1e-9 && t <= 1 + 1e-9;
    }
    const double start = angleAbout(c.a, c.centre);
    double sweep = angleAbout(c.b, c.centre) - start;
    if (sweep <= 0)
        sweep += 2 * M_PI;
    double at = angleAbout(p, c.centre) - start;
    if (at < 0)
        at += 2 * M_PI;
    return at <= sweep + 1e-9;
}

QPointF nearestOnSegment(QPointF a, QPointF b, QPointF p)
{
    const QPointF d = b - a;
    const double t = std::clamp(dot(p - a, d) / std::max(dot(d, d), 1e-300), 0.0, 1.0);
    return a + d * t;
}

QPointF nearestOn(const Curve &c, QPointF p)
{
    if (c.kind == EntityKind::Spline) {
        QPointF best = c.poly.value(0);
        for (int i = 0; i + 1 < c.poly.size(); ++i) {
            const QPointF q = nearestOnSegment(c.poly[i], c.poly[i + 1], p);
            if (distance(q, p) < distance(best, p))
                best = q;
        }
        return best;
    }
    if (c.kind == EntityKind::Line) {
        const QPointF d = c.b - c.a;
        const double t = std::clamp(dot(p - c.a, d) / std::max(dot(d, d), 1e-300), 0.0, 1.0);
        return c.a + d * t;
    }
    const QPointF r = p - c.centre;
    const double length = std::hypot(r.x(), r.y());
    if (length < 1e-300)
        return c.kind == EntityKind::Arc ? c.a : c.centre + QPointF(c.radius, 0);
    const QPointF onCircle = c.centre + r * (c.radius / length);
    if (withinCurve(c, onCircle))
        return onCircle;
    return distance(p, c.a) <= distance(p, c.b) ? c.a : c.b;
}

QVector<QPointF> intersections(const Curve &u, const Curve &v);

// A spline meets another curve where one of its polyline pieces does.
QVector<QPointF> splineIntersections(const Curve &spline, const Curve &other)
{
    QVector<QPointF> result;
    for (int i = 0; i + 1 < spline.poly.size(); ++i) {
        Curve piece;
        piece.kind = EntityKind::Line;
        piece.a = spline.poly[i];
        piece.b = spline.poly[i + 1];
        QVector<QPointF> found;
        if (other.kind == EntityKind::Spline) {
            for (int j = 0; j + 1 < other.poly.size(); ++j) {
                Curve second;
                second.kind = EntityKind::Line;
                second.a = other.poly[j];
                second.b = other.poly[j + 1];
                found += intersections(piece, second);
            }
        } else {
            found = intersections(piece, other);
        }
        for (const QPointF &p : found) {
            bool fresh = true;
            for (const QPointF &q : result)
                fresh &= distance(p, q) > 1e-12 * std::max(1.0, std::hypot(p.x(), p.y()));
            if (fresh)
                result << p;
        }
    }
    return result;
}

QVector<QPointF> intersections(const Curve &u, const Curve &v)
{
    if (u.kind == EntityKind::Spline)
        return splineIntersections(u, v);
    if (v.kind == EntityKind::Spline)
        return splineIntersections(v, u);
    QVector<QPointF> raw;
    auto lineCircle = [&raw](const Curve &line, const Curve &circle) {
        const QPointF d = line.b - line.a;
        const QPointF f = line.a - circle.centre;
        const double a = dot(d, d);
        const double b = 2 * dot(f, d);
        const double c = dot(f, f) - circle.radius * circle.radius;
        const double disc = b * b - 4 * a * c;
        if (a < 1e-300 || disc < 0)
            return;
        const double root = std::sqrt(disc);
        raw << line.a + d * ((-b - root) / (2 * a));
        raw << line.a + d * ((-b + root) / (2 * a));
    };
    if (u.kind == EntityKind::Line && v.kind == EntityKind::Line) {
        const QPointF d1 = u.b - u.a;
        const QPointF d2 = v.b - v.a;
        const double den = cross(d1, d2);
        if (std::fabs(den) > 1e-300)
            raw << u.a + d1 * (cross(v.a - u.a, d2) / den);
    } else if (u.kind == EntityKind::Line) {
        lineCircle(u, v);
    } else if (v.kind == EntityKind::Line) {
        lineCircle(v, u);
    } else {
        const QPointF d = v.centre - u.centre;
        const double l = std::hypot(d.x(), d.y());
        if (l > 1e-300 && l <= u.radius + v.radius && l >= std::fabs(u.radius - v.radius)) {
            const double along = (u.radius * u.radius - v.radius * v.radius + l * l) / (2 * l);
            const double h = std::sqrt(std::max(0.0, u.radius * u.radius - along * along));
            const QPointF m = u.centre + d * (along / l);
            const QPointF n(-d.y() / l, d.x() / l);
            raw << m + n * h;
            raw << m - n * h;
        }
    }
    QVector<QPointF> result;
    for (const QPointF &p : raw)
        if (withinCurve(u, p) && withinCurve(v, p))
            result << p;
    return result;
}

QVector<QPointF> tangentPoints(const Curve &c, QPointF from)
{
    QVector<QPointF> result;
    if (c.kind == EntityKind::Line || c.kind == EntityKind::Spline)
        return result;
    const QPointF r = from - c.centre;
    const double d = std::hypot(r.x(), r.y());
    if (d <= c.radius)
        return result;
    const double alpha = std::atan2(r.y(), r.x());
    const double beta = std::acos(c.radius / d);
    for (double angle : {alpha + beta, alpha - beta}) {
        const QPointF p = c.centre + QPointF(std::cos(angle), std::sin(angle)) * c.radius;
        if (withinCurve(c, p))
            result << p;
    }
    return result;
}

QVector<Curve> curvesOf(const Sketch &s, int ignore)
{
    QMap<int, QPointF> points;
    for (const auto &p : s.points)
        points[p.id] = QPointF(p.x, p.y);
    QVector<Curve> result;
    for (const auto &e : s.entities) {
        if (e.id == ignore)
            continue;
        Curve c;
        c.id = e.id;
        c.kind = e.kind;
        c.radius = e.radius;
        c.a = points.value(e.a);
        c.b = points.value(e.b);
        c.centre = points.value(e.centre);
        if (e.kind == EntityKind::Spline)
            c.poly = entitySamples(s, e, 32);
        result << c;
    }
    return result;
}
}

double adaptiveGridStep(double pixelsPerUnit)
{
    if (!(pixelsPerUnit > 0) || !std::isfinite(pixelsPerUnit))
        return 1;
    const double target = 10 / pixelsPerUnit;
    const double decade = std::pow(10.0, std::floor(std::log10(target)));
    double best = decade;
    for (double m : {1.0, 2.0, 5.0, 10.0}) {
        const double step = m * decade;
        if (std::fabs(std::log(step / target)) < std::fabs(std::log(best / target)))
            best = step;
    }
    return best;
}

QPointF pointPosition(const Sketch &s, int pointId)
{
    for (const auto &p : s.points)
        if (p.id == pointId)
            return QPointF(p.x, p.y);
    return QPointF(NAN, NAN);
}

double distanceToEntity(const Sketch &s, int entityId, QPointF p)
{
    for (const Curve &c : curvesOf(s, -1))
        if (c.id == entityId)
            return distance(nearestOn(c, p), p);
    return std::numeric_limits<double>::infinity();
}

Snap findSnap(const Sketch &s, const SnapQuery &query, const SnapSettings &settings)
{
    Snap result;
    result.point = query.cursor;
    if (!settings.enabled || !(query.pixelsPerUnit > 0) || !std::isfinite(query.pixelsPerUnit))
        return result;
    const double radius = settings.radiusPixels / query.pixelsPerUnit;
    const QVector<Curve> curves = curvesOf(s, query.ignoreEntity);
    QSet<int> endpoints;
    QSet<int> centres;
    QSet<int> used;
    for (const auto &e : s.entities) {
        for (int id : entityPointIds(e))
            used << id;
        if (e.id == query.ignoreEntity)
            continue;
        if (e.kind == EntityKind::Line || e.kind == EntityKind::Arc) {
            endpoints << e.a;
            endpoints << e.b;
        }
        if (e.kind == EntityKind::Arc || e.kind == EntityKind::Circle)
            centres << e.centre;
        // R4: every fit point of a spline is an endpoint; handles are not targets.
        for (int id : e.fit)
            endpoints << id;
    }
    for (const auto &p : s.points)
        if (!used.contains(p.id))
            endpoints << p.id;
    endpoints.remove(query.ignorePoint);
    centres.remove(query.ignorePoint);

    struct Candidate {
        Snap snap;
        double distance;
        int rank;
    };
    QVector<Candidate> candidates;
    auto offer = [&](SnapKind kind, QPointF p, int rank, int pointId, int entityId, int other) {
        const double d = distance(p, query.cursor);
        if (d > radius)
            return;
        Snap snap;
        snap.kind = kind;
        snap.point = p;
        snap.pointId = pointId;
        snap.entityId = entityId;
        snap.otherEntityId = other;
        candidates << Candidate{snap, d, rank};
    };
    if (settings.endpoint)
        for (int id : endpoints)
            offer(SnapKind::Endpoint, pointPosition(s, id), 0, id, -1, -1);
    if (settings.centre)
        for (int id : centres)
            offer(SnapKind::Centre, pointPosition(s, id), 1, id, -1, -1);
    if (settings.midpoint)
        for (const Curve &c : curves)
            if (c.kind == EntityKind::Line)
                offer(SnapKind::Midpoint, (c.a + c.b) / 2, 2, -1, c.id, -1);
    if (settings.intersection)
        for (int i = 0; i < curves.size(); ++i)
            for (int j = i + 1; j < curves.size(); ++j)
                for (const QPointF &p : intersections(curves[i], curves[j]))
                    offer(SnapKind::Intersection, p, 3, -1, curves[i].id, curves[j].id);
    if (settings.tangent && query.from)
        for (const Curve &c : curves)
            for (const QPointF &p : tangentPoints(c, *query.from))
                offer(SnapKind::Tangent, p, 4, -1, c.id, -1);
    if (!candidates.isEmpty()) {
        const double tie = 1e-9 * std::max(1.0, radius);
        const auto best = std::min_element(candidates.begin(), candidates.end(), [tie](const Candidate &x, const Candidate &y) {
            if (std::fabs(x.distance - y.distance) > tie)
                return x.distance < y.distance;
            return x.rank < y.rank;
        });
        return best->snap;
    }
    if (settings.nearest) {
        double closest = radius;
        for (const Curve &c : curves) {
            const QPointF p = nearestOn(c, query.cursor);
            const double d = distance(p, query.cursor);
            if (d <= closest) {
                closest = d;
                result.kind = SnapKind::OnCurve;
                result.point = p;
                result.entityId = c.id;
            }
        }
        if (result.kind == SnapKind::OnCurve)
            return result;
    }
    if (settings.grid) {
        const double step = adaptiveGridStep(query.pixelsPerUnit);
        result.kind = SnapKind::Grid;
        // A sub-unit step is 1/n with n an integer, so dividing by n gives the
        // nearest double to the decimal grid value (3/20 is 0.15, 3*0.05 is not).
        const double inverse = std::round(1 / step);
        auto onGrid = [&](double c) { return step < 1 ? std::round(c * inverse) / inverse : std::round(c / step) * step; };
        result.point = QPointF(onGrid(query.cursor.x()), onGrid(query.cursor.y()));
    }
    return result;
}

QString snapName(SnapKind kind)
{
    switch (kind) {
    case SnapKind::Endpoint:
        return "Endpoint";
    case SnapKind::Centre:
        return "Centre";
    case SnapKind::Midpoint:
        return "Midpoint";
    case SnapKind::Intersection:
        return "Intersection";
    case SnapKind::Tangent:
        return "Tangent";
    case SnapKind::OnCurve:
        return "On curve";
    case SnapKind::Grid:
        return "Grid";
    case SnapKind::None:
        break;
    }
    return {};
}
}
