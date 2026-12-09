#include "bodyconvert.h"
#include "recognise.h"
#include "section.h"
#include "../fluid/designcommandmodel.h"
#include "../fluid/units.h"
#include "../fluid/profiles.h"
#include "../fluid/sketchgeom.h"
#include "../fluid/evaluator.h"
#include "../fluid/vecmath.h"
#include <QHash>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace Cad {
using Fluid::SurfaceType;
using Fluid::Vec3;
namespace {
double diagonal(const RefData &d) { return Fluid::norm(d.report.boxMax - d.report.boxMin); }

double lineDistance(const Vec3 &p, const Vec3 &point, const Vec3 &axis)
{
    const Vec3 y = p - point;
    return Fluid::norm(y - axis * Fluid::dot(y, axis));
}

bool parallel(const Vec3 &a, const Vec3 &b, double tol = 1e-6) { return std::fabs(std::fabs(Fluid::dot(Fluid::unit(a), Fluid::unit(b))) - 1) < tol; }

// A plane face across the axis whose loops are circles about it.
bool circularAbout(const RefFace &f, const Vec3 &point, const Vec3 &axis, double tol)
{
    if (f.surface.type != SurfaceType::Plane || !parallel(f.surface.axis, axis) || f.loops.isEmpty())
        return false;
    for (const auto &l : f.loops) {
        if (l.points.isEmpty())
            return false;
        const double r0 = lineDistance(l.points[0], point, axis);
        for (const auto &p : l.points)
            if (std::fabs(lineDistance(p, point, axis) - r0) > tol)
                return false;
    }
    return true;
}

bool onAxis(const RefFace &f, const Vec3 &point, const Vec3 &axis, double tol)
{
    const auto &s = f.surface;
    switch (s.type) {
    case SurfaceType::Cylinder:
    case SurfaceType::Cone:
    case SurfaceType::Torus:
        return parallel(s.axis, axis) && lineDistance(s.point, point, axis) <= tol;
    case SurfaceType::Sphere: return lineDistance(s.point, point, axis) <= tol;
    case SurfaceType::Plane: return circularAbout(f, point, axis, tol);
    default: return false;
    }
}

// The plane across a direction parallel to x, y or z, at `at` along it.
std::optional<Fluid::PlaneFrame> crossPlane(const Vec3 &d, double at, Fluid::SketchPlane *plane)
{
    if (parallel(d, {0, 0, 1})) {
        *plane = Fluid::SketchPlane::XY;
        return Fluid::PlaneFrame{{0, 0, at}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    }
    if (parallel(d, {0, 1, 0})) {
        *plane = Fluid::SketchPlane::XZ;
        return Fluid::PlaneFrame{{0, at, 0}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}};
    }
    if (parallel(d, {1, 0, 0})) {
        *plane = Fluid::SketchPlane::YZ;
        return Fluid::PlaneFrame{{at, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 0, 0}};
    }
    return std::nullopt;
}

QString number(double x) { return QString::number(std::fabs(x) < 1e-12 ? 0.0 : x, 'g', 12); }

// A meridian curve in sketch coordinates: a line (p, d) or a circle (c, r).
struct Curve2 {
    bool line = true;
    QPointF p, d, c;
    double r = 0;
};
double cross2(QPointF a, QPointF b) { return a.x() * b.y() - a.y() * b.x(); }
QVector<QPointF> intersect(const Curve2 &a, const Curve2 &b)
{
    if (a.line && b.line) {
        const double den = cross2(a.d, b.d);
        if (std::fabs(den) < 1e-12)
            return {};
        return {a.p + a.d * (cross2(b.p - a.p, b.d) / den)};
    }
    if (!a.line && !b.line) {
        const QPointF dc = b.c - a.c;
        const double dd = std::hypot(dc.x(), dc.y());
        if (!(dd > 0))
            return {};
        const double x = (dd * dd + a.r * a.r - b.r * b.r) / (2 * dd), h2 = a.r * a.r - x * x;
        const QPointF u = dc / dd, mid = a.c + u * x, perp(-u.y(), u.x());
        if (h2 < -1e-6 * a.r * a.r)
            return {};   // apart: no meeting point (tangent ones keep round-off)
        const double h = std::sqrt(std::max(0.0, h2));
        return {mid + perp * h, mid - perp * h};
    }
    const Curve2 &l = a.line ? a : b, &c = a.line ? b : a;
    const double dd = QPointF::dotProduct(l.d, l.d);
    const double t0 = QPointF::dotProduct(c.c - l.p, l.d) / dd;
    const QPointF foot = l.p + l.d * t0, off = foot - c.c;
    const double h2 = c.r * c.r - QPointF::dotProduct(off, off);
    if (h2 < -1e-6 * c.r * c.r)
        return {};
    const double h = std::sqrt(std::max(0.0, h2) / dd);
    return {foot + l.d * h, foot - l.d * h};
}

// D-259 Task 23: the fitted profile put onto the explained faces' exact
// surfaces. Each entity takes the surface most of its chain points came
// from when the kinds agree (lines: coaxial cylinder, cone, plane across the
// axis; arcs: sphere or torus on the axis); shared end points move to the
// intersections of their neighbours, free ends to the axis.
void snapToSurfaces(Fluid::Sketch &sketch, const QVector<QPointF> &chain, const QVector<int> &chainFaces, const RefData &d,
                    const QSet<int> &explained, const Fluid::PlaneFrame &frame, bool alongV, QPointF axis2, double unit, double tolerance)
{
    const QPointF axisDir = alongV ? QPointF(0, 1) : QPointF(1, 0), radialDir = alongV ? QPointF(1, 0) : QPointF(0, 1);
    const auto project = [&](const Vec3 &x) { return QPointF(Fluid::dot(x - frame.origin, frame.eu), Fluid::dot(x - frame.origin, frame.ev)) / unit; };
    const auto axialOf = [&](QPointF p) { return QPointF::dotProduct(p - axis2, axisDir); };
    QHash<int, Curve2> curves;
    for (int f : explained) {
        const auto &s = d.faces[f].surface;
        const QPointF at = project(s.point);
        const QPointF onAxis = axis2 + axisDir * axialOf(at);
        Curve2 c;
        switch (s.type) {
        case SurfaceType::Cylinder: c.p = onAxis + radialDir * (s.radius / unit); c.d = axisDir; break;
        case SurfaceType::Plane: c.p = onAxis; c.d = radialDir; break;
        case SurfaceType::Cone: {
            const QPointF apex = project(s.point + Fluid::unit(s.axis) * s.s0);
            const QPointF along = project(s.point + Fluid::unit(s.axis) * (s.s0 + 1)) - apex;
            c.p = axis2 + axisDir * axialOf(apex);
            c.d = along * (s.k > 0 ? 1 : -1) + radialDir * (std::fabs(s.k) / unit);
            break;
        }
        case SurfaceType::Sphere: c.line = false; c.c = onAxis; c.r = s.radius / unit; break;
        case SurfaceType::Torus: c.line = false; c.c = onAxis + radialDir * (s.radius / unit); c.r = s.minor / unit; break;
        default: continue;
        }
        curves[f] = c;
    }
    QHash<int, int> index;
    for (int i = 0; i < sketch.points.size(); ++i)
        index[sketch.points[i].id] = i;
    const auto pt = [&](int id) { return QPointF(sketch.points[index[id]].x, sketch.points[index[id]].y); };
    QVector<int> order;
    for (int i = 0; i < sketch.entities.size(); ++i)
        if (!sketch.entities[i].construction && (sketch.entities[i].kind == Fluid::EntityKind::Line || sketch.entities[i].kind == Fluid::EntityKind::Arc))
            order << i;
    QVector<Curve2> own(sketch.entities.size());
    for (int i : order) {
        const auto &e = sketch.entities[i];
        Curve2 c;
        if (e.kind == Fluid::EntityKind::Line) {
            c.p = pt(e.a);
            c.d = pt(e.b) - pt(e.a);
        } else {
            c.line = false;
            c.c = pt(e.centre);
            c.r = e.radius;
        }
        // Votes of the chain points on this entity.
        QMap<int, int> votes;   // key order breaks ties, not hash order
        for (int k = 0; k < chain.size(); ++k) {
            const int f = chainFaces.value(k, -1);
            if (!curves.contains(f))
                continue;
            double dist;
            if (c.line) {
                const double t = std::clamp(QPointF::dotProduct(chain[k] - c.p, c.d) / QPointF::dotProduct(c.d, c.d), 0.0, 1.0);
                const QPointF q = c.p + c.d * t - chain[k];
                dist = std::hypot(q.x(), q.y());
            } else {
                const QPointF q = chain[k] - c.c;
                dist = std::fabs(std::hypot(q.x(), q.y()) - c.r);
            }
            if (dist <= 3 * tolerance)
                ++votes[f];
        }
        // A face's curve must pass through the entity's ends and middle, so a
        // corner point of a neighbouring face cannot claim it.
        const QPointF ends[3] = {pt(e.a), pt(e.b),
                                 c.line ? (pt(e.a) + pt(e.b)) / 2
                                        : [&] {
                                              const QPointF m = (pt(e.a) + pt(e.b)) / 2 - c.c;
                                              const double l = std::hypot(m.x(), m.y());
                                              return l > 0 ? c.c + m * (c.r / l) : pt(e.a);
                                          }()};
        const auto fits = [&](const Curve2 &k) {
            for (const QPointF &q : ends) {
                double dist;
                if (k.line) {
                    const double dd = QPointF::dotProduct(k.d, k.d);
                    const QPointF f = k.p + k.d * (QPointF::dotProduct(q - k.p, k.d) / dd) - q;
                    dist = std::hypot(f.x(), f.y());
                } else {
                    dist = std::fabs(std::hypot(q.x() - k.c.x(), q.y() - k.c.y()) - k.r);
                }
                if (dist > 3 * tolerance)
                    return false;
            }
            return true;
        };
        int pick = -1;
        for (auto it = votes.cbegin(); it != votes.cend(); ++it)
            if (curves[it.key()].line == c.line && fits(curves[it.key()]) && (pick < 0 || it.value() > votes[pick]))
                pick = it.key();
        if (pick >= 0)
            c = curves[pick];
        own[i] = c;
        if (!c.line) {
            auto &centre = sketch.points[index[e.centre]];
            centre.x = c.c.x();
            centre.y = c.c.y();
            sketch.entities[i].radius = c.r;
        }
    }
    Curve2 axisLine;
    axisLine.p = axis2;
    axisLine.d = axisDir;
    const auto move = [&](int id, const Curve2 &a, const Curve2 &b) {
        const QPointF old = pt(id);
        double best = 1e300;
        QPointF to = old;
        for (const auto &q : intersect(a, b))
            if (std::hypot(q.x() - old.x(), q.y() - old.y()) < best) {
                best = std::hypot(q.x() - old.x(), q.y() - old.y());
                to = q;
            }
        if (best < 1e300) {
            sketch.points[index[id]].x = to.x();
            sketch.points[index[id]].y = to.y();
        }
    };
    for (int n = 0; n < order.size(); ++n) {
        const auto &e = sketch.entities[order[n]];
        if (n + 1 < order.size()) {
            const auto &next = sketch.entities[order[n + 1]];
            for (int id : {e.a, e.b})
                if (id == next.a || id == next.b)
                    move(id, own[order[n]], own[order[n + 1]]);
        }
        // Free ends meet the axis.
        for (int id : {e.a, e.b}) {
            bool shared = false;
            for (int m : order)
                if (m != order[n] && (sketch.entities[m].a == id || sketch.entities[m].b == id))
                    shared = true;
            if (!shared)
                move(id, own[order[n]], axisLine);
        }
    }
}
}

std::optional<Fluid::PlaneFrame> axisPlane(const Vec3 &point, const Vec3 &axis, Fluid::SketchPlane *plane, double *offset)
{
    if (parallel(axis, {0, 0, 1})) {
        *plane = Fluid::SketchPlane::XZ;
        *offset = point.y;
        return Fluid::PlaneFrame{{0, point.y, 0}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}};
    }
    if (parallel(axis, {1, 0, 0})) {
        *plane = Fluid::SketchPlane::XY;
        *offset = point.z;
        return Fluid::PlaneFrame{{0, 0, point.z}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    }
    if (parallel(axis, {0, 1, 0})) {
        *plane = Fluid::SketchPlane::YZ;
        *offset = point.x;
        return Fluid::PlaneFrame{{point.x, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 0, 0}};
    }
    return std::nullopt;
}

BodyClass classify(const RefData &d, const QVector<int> &wetted, double minimum, BodyClass::Kind prefer)
{
    BodyClass out;
    QVector<int> set = wetted;
    if (set.isEmpty())
        for (int i = 0; i < d.faces.size(); ++i)
            set << i;
    double total = 0;
    for (int i : set)
        total += d.faces.value(i).area;
    if (!(total > 0))
        return out;
    const double tol = 1e-3 * diagonal(d);
    const Vec3 centre = (d.report.boxMin + d.report.boxMax) * 0.5;
    // Axisymmetric: the axis of a revolution face explaining the most area.
    double bestAxis = 0;
    Vec3 axisPoint, axisDir;
    for (int i : set) {
        const auto &s = d.faces[i].surface;
        if (s.type != SurfaceType::Cylinder && s.type != SurfaceType::Cone && s.type != SurfaceType::Torus)
            continue;
        const Vec3 a = Fluid::unit(s.axis);
        double area = 0;
        for (int j : set)
            if (onAxis(d.faces[j], s.point, a, tol))
                area += d.faces[j].area;
        if (area > bestAxis) {
            bestAxis = area;
            axisDir = a;
            // The axis point nearest the box centre.
            axisPoint = s.point + a * Fluid::dot(centre - s.point, a);
        }
    }
    // Prismatic: a direction along which planes and cylinders run.
    QVector<Vec3> directions;
    QVector<int> planes;
    for (int i : set) {
        const auto &s = d.faces[i].surface;
        if (s.type == SurfaceType::Cylinder)
            directions << Fluid::unit(s.axis);
        if (s.type == SurfaceType::Plane) {
            planes << i;
            directions << Fluid::unit(s.axis);
        }
    }
    std::sort(planes.begin(), planes.end(), [&](int a, int b) { return d.faces[a].area > d.faces[b].area; });
    planes.resize(std::min<int>(planes.size(), 12));
    for (int a = 0; a < planes.size(); ++a)
        for (int b = a + 1; b < planes.size(); ++b) {
            const Vec3 c = Fluid::cross(d.faces[planes[a]].surface.axis, d.faces[planes[b]].surface.axis);
            if (Fluid::norm(c) > 1e-6)
                directions << Fluid::unit(c);
        }
    double bestLateral = 0, bestPrism = 0;
    Vec3 prismDir;
    for (const auto &dir : directions) {
        double lateral = 0, caps = 0;
        for (int j : set) {
            const auto &s = d.faces[j].surface;
            if ((s.type == SurfaceType::Plane && std::fabs(Fluid::dot(Fluid::unit(s.axis), dir)) < 1e-6)
                || (s.type == SurfaceType::Cylinder && parallel(s.axis, dir)))
                lateral += d.faces[j].area;
            else if (s.type == SurfaceType::Plane && parallel(s.axis, dir))
                caps += d.faces[j].area;
        }
        if (lateral > bestLateral + 1e-12 * total) {
            bestLateral = lateral;
            bestPrism = lateral + caps;
            prismDir = dir;
        }
    }
    const auto split = [&](const std::function<bool(const RefFace &)> &explained) {
        for (int i = 0; i < d.faces.size(); ++i)
            (explained(d.faces[i]) ? out.onAxis : out.offAxis) << i;
    };
    out.axisFraction = bestAxis / total;
    out.prismFraction = bestLateral > 0 ? bestPrism / total : 0;
    const bool axisymmetric = out.axisFraction >= minimum && (prefer != BodyClass::Prismatic || out.prismFraction < minimum);
    if (axisymmetric) {
        out.kind = BodyClass::Axisymmetric;
        out.point = axisPoint;
        out.axis = axisDir;
        out.fraction = bestAxis / total;
        split([&](const RefFace &f) { return onAxis(f, axisPoint, axisDir, tol); });
    } else if (out.prismFraction >= minimum) {
        out.kind = BodyClass::Prismatic;
        out.axis = prismDir;
        out.fraction = bestPrism / total;
        double lo = 1e300, hi = -1e300;
        for (const auto &v : d.mesh.v) {
            lo = std::min(lo, Fluid::dot(v, prismDir));
            hi = std::max(hi, Fluid::dot(v, prismDir));
        }
        out.point = centre + prismDir * (lo - Fluid::dot(centre, prismDir));
        out.length = hi - lo;
        split([&](const RefFace &f) {
            const auto &s = f.surface;
            return (s.type == SurfaceType::Plane && (std::fabs(Fluid::dot(Fluid::unit(s.axis), prismDir)) < 1e-6 || parallel(s.axis, prismDir)))
                || (s.type == SurfaceType::Cylinder && parallel(s.axis, prismDir));
        });
    } else {
        out.fraction = std::max(bestAxis, bestPrism) / total;
        split([](const RefFace &) { return false; });
    }
    return out;
}

std::optional<Fluid::Sketch> meridianProfile(const RefData &d, const BodyClass &c, const FitOptions &options, QString *why,
                                             double metresPerUnit)
{
    const auto fail = [&](const QString &text) -> std::optional<Fluid::Sketch> { if (why) *why = text; return std::nullopt; };
    if (c.kind != BodyClass::Axisymmetric)
        return fail("the body is not axisymmetric");
    Fluid::SketchPlane plane;
    double offset = 0;
    const auto frame = axisPlane(c.point, c.axis, &plane, &offset);
    if (!frame)
        return fail("the axis must be parallel to x, y or z; turn the reference first");
    const auto curves = sectionMesh(d.mesh, d.faces, *frame, 1e-6 * diagonal(d), true);
    // The axis in the plane: along v for XZ, along u for XY and YZ.
    const bool alongV = plane == Fluid::SketchPlane::XZ;
    const QPointF axisAt(Fluid::dot(c.point - frame->origin, frame->eu), Fluid::dot(c.point - frame->origin, frame->ev));
    const auto radial = [&](const QPointF &p) { return alongV ? p.x() - axisAt.x() : p.y() - axisAt.y(); };
    const QSet<int> explained(c.onAxis.cbegin(), c.onAxis.cend());
    QVector<QPointF> best;
    QVector<int> bestFaces;   // the face of each point (-1 at the axis ends)
    int bestScore = -1;
    double bestLength = 0;
    for (const auto &curve : curves) {
        QVector<QPointF> pts;
        QVector<int> faces = curve.face;
        for (const auto &p : curve.points)
            pts << QPointF(Fluid::dot(p - frame->origin, frame->eu), Fluid::dot(p - frame->origin, frame->ev));
        const int n = pts.size();
        if (n < 2)
            continue;
        // Runs on the positive side, each closed off where it meets the axis.
        const int count = curve.closed ? n : n - 1;
        int start = -1;
        for (int k = 0; k < count && start < 0; ++k)
            if (radial(pts[k]) <= 0 && radial(pts[(k + 1) % n]) > 0)
                start = k;
        if (start < 0)
            continue;
        QVector<QPointF> run;
        QVector<int> runFaces;
        int score = 0;
        double length = 0;
        const auto finish = [&] {
            if (run.size() >= 3 && (score > bestScore || (score == bestScore && length > bestLength))) {
                best = run;
                bestFaces = runFaces;
                bestScore = score;
                bestLength = length;
            }
            run.clear();
            runFaces.clear();
            score = 0;
            length = 0;
        };
        for (int s = 0; s < count; ++s) {
            const int k = (start + s) % n, k1 = (k + 1) % n;
            const double rk = radial(pts[k]), r1 = radial(pts[k1]);
            if (rk <= 0 && r1 > 0) {
                const double t = rk / (rk - r1);
                run << pts[k] + (pts[k1] - pts[k]) * t;
                runFaces << -1;
            }
            if (r1 > 0) {
                if (!run.isEmpty())
                    length += std::hypot(pts[k1].x() - run.last().x(), pts[k1].y() - run.last().y());
                run << pts[k1];
                runFaces << faces.value(k1, -1);
                score += explained.contains(faces.value(k1, -1));
            } else if (rk > 0) {
                const double t = rk / (rk - r1);
                run << pts[k] + (pts[k1] - pts[k]) * t;
                runFaces << -1;
                finish();
            }
        }
        finish();
    }
    if (best.isEmpty())
        return fail("the section through the axis has no side that leaves and meets the axis");
    // The ends lie on the axis exactly.
    for (auto *p : {&best.first(), &best.last()})
        (alongV ? p->rx() : p->ry()) = alongV ? axisAt.x() : axisAt.y();
    QVector<QPointF> scaled;
    for (const auto &p : best)
        scaled << p / metresPerUnit;
    QString report;
    // The profile is put on the exact surfaces below; fitted constraints
    // (horizontal, tangent) would fight that, so none are added.
    FitOptions fit = options;
    fit.constraints = false;
    auto sketch = fitSketch({scaled}, fit, &report);
    if (sketch.entities.isEmpty())
        return fail("the profile could not be fitted: " + report);
    snapToSurfaces(sketch, scaled, bestFaces, d, explained, *frame, alongV, axisAt / metresPerUnit, metresPerUnit, options.tolerance);
    // Snap the chain's two end points back onto the axis after rounding.
    const double axisCoordinate = (alongV ? axisAt.x() : axisAt.y()) / metresPerUnit;
    for (const QPointF end : {scaled.first(), scaled.last()}) {
        int nearest = -1;
        double dist = 1e300;
        for (int i = 0; i < sketch.points.size(); ++i) {
            const double e = std::hypot(sketch.points[i].x - end.x(), sketch.points[i].y - end.y());
            if (e < dist) {
                dist = e;
                nearest = i;
            }
        }
        if (nearest >= 0)
            (alongV ? sketch.points[nearest].x : sketch.points[nearest].y) = axisCoordinate;
    }
    // Points within round-off of the axis (ends, centres of arcs on it) lie on it exactly.
    double extent = 1;
    for (const auto &p : scaled)
        extent = std::max({extent, std::fabs(p.x()), std::fabs(p.y())});
    for (auto &p : sketch.points) {
        double &r = alongV ? p.x : p.y;
        if (std::fabs(r - axisCoordinate) < 1e-9 * extent)
            r = axisCoordinate;
    }
    // FIX-005: a line within round-off of axis-parallel (a shell) or of
    // axis-normal (a lid) is exactly so, so it revolves into a cylinder or a
    // plane, not a cone with a vanishing slope (k 1e-9, apex 50 km away).
    // Each arc's ends are first put on one circle, as the sketch solver would
    // at every evaluation by moving a shared end: an arc centred on the axis
    // (a sphere) moves its end off the axis, any other arc moves its centre
    // across the chord. The line's end shared with an arc then stays.
    const auto pointById = [&](int id) -> Fluid::SketchPoint * {
        for (auto &p : sketch.points)
            if (p.id == id)
                return &p;
        return nullptr;
    };
    const auto radialOf = [&](const Fluid::SketchPoint &p) { return alongV ? p.x : p.y; };
    for (const bool axial : {true, false})
        for (const auto &e : sketch.entities) {
            auto *pa = pointById(e.a), *pb = pointById(e.b), *pc = pointById(e.centre);
            if (e.construction || e.kind != Fluid::EntityKind::Arc || !pa || !pb || !pc || !(e.radius > 0) || (radialOf(*pc) == axisCoordinate) != axial)
                continue;
            const QPointF a(pa->x, pa->y), b(pb->x, pb->y), c(pc->x, pc->y);
            if (axial) {
                // The pole slides along the axis, the other end along its ray.
                for (auto *end : {pa, pb}) {
                    const QPointF d = QPointF(end->x, end->y) - c;
                    const double n = std::hypot(d.x(), d.y());
                    if (n > 0) {
                        end->x = c.x() + d.x() * e.radius / n;
                        end->y = c.y() + d.y() * e.radius / n;
                    }
                    if (std::fabs(radialOf(*end) - axisCoordinate) < 1e-9 * extent)
                        (alongV ? end->x : end->y) = axisCoordinate;
                }
            } else {
                // The centre at the arc's radius from both ends, nearest the old one.
                const QPointF m = (a + b) / 2, chord = b - a;
                const double l = std::hypot(chord.x(), chord.y());
                if (l > 0 && l <= 2 * e.radius) {
                    const QPointF normal(-chord.y() / l, chord.x() / l);
                    const double h = std::sqrt(std::max(0.0, e.radius * e.radius - l * l / 4));
                    const QPointF one = m + normal * h, two = m - normal * h;
                    const QPointF moved = QPointF::dotProduct(one - c, one - c) <= QPointF::dotProduct(two - c, two - c) ? one : two;
                    pc->x = moved.x();
                    pc->y = moved.y();
                }
            }
        }
    QSet<int> onArc;
    for (const auto &e : sketch.entities)
        if (!e.construction && e.kind != Fluid::EntityKind::Line)
            onArc << e.a << e.b;
    for (const auto &e : sketch.entities) {
        auto *pa = pointById(e.a), *pb = pointById(e.b);
        if (e.construction || e.kind != Fluid::EntityKind::Line || !pa || !pb)
            continue;
        for (const bool radialPart : {true, false}) {
            double &ca = (alongV == radialPart) ? pa->x : pa->y, &cb = (alongV == radialPart) ? pb->x : pb->y;
            if (ca == cb || std::fabs(ca - cb) >= 1e-8 * extent)
                continue;
            if (onArc.contains(e.a) && !onArc.contains(e.b))
                cb = ca;
            else if (onArc.contains(e.b) && !onArc.contains(e.a))
                ca = cb;
            else
                ca = cb = (ca + cb) / 2;
        }
    }
    // A construction line on the axis spanning the profile.
    double lo = 1e300, hi = -1e300;
    for (const auto &p : scaled) {
        lo = std::min(lo, alongV ? p.y() : p.x());
        hi = std::max(hi, alongV ? p.y() : p.x());
    }
    int pid = 0, eid = 0;
    for (const auto &p : sketch.points)
        pid = std::max(pid, p.id + 1);
    for (const auto &e : sketch.entities)
        eid = std::max(eid, e.id + 1);
    const QPointF a = alongV ? QPointF(axisCoordinate, lo) : QPointF(lo, axisCoordinate);
    const QPointF b = alongV ? QPointF(axisCoordinate, hi) : QPointF(hi, axisCoordinate);
    sketch.points.append({pid, a.x(), a.y()});
    sketch.points.append({pid + 1, b.x(), b.y()});
    Fluid::SketchEntity axisLine;
    axisLine.id = eid;
    axisLine.kind = Fluid::EntityKind::Line;
    axisLine.a = pid;
    axisLine.b = pid + 1;
    axisLine.construction = true;
    sketch.entities.append(axisLine);
    // The points on the axis are fixed and arcs about an axis point take
    // their exact radius, so the sketch solver cannot nudge the profile
    // across the axis while it reconciles the fitted arcs.
    QHash<int, int> at;
    for (int i = 0; i < sketch.points.size(); ++i)
        at[sketch.points[i].id] = i;
    const auto onAxisPoint = [&](int id) { const auto &p = sketch.points[at[id]]; return (alongV ? p.x : p.y) == axisCoordinate; };
    for (auto &e : sketch.entities) {
        if (e.construction || e.kind != Fluid::EntityKind::Arc || !onAxisPoint(e.centre))
            continue;
        const auto &c = sketch.points[at[e.centre]];
        for (int end : {e.a, e.b})
            if (onAxisPoint(end)) {
                const auto &q = sketch.points[at[end]];
                e.radius = std::hypot(q.x - c.x, q.y - c.y);
            }
    }
    int cid = 0;
    for (const auto &k : sketch.constraints)
        cid = std::max(cid, k.id + 1);
    for (const auto &p : sketch.points)
        if (onAxisPoint(p.id))
            sketch.constraints.append({cid++, Fluid::ConstraintKind::Fixed, {p.id},
                                       QString::number(p.x, 'g', 17) + "," + QString::number(p.y, 'g', 17)});
    sketch.plane = plane;
    sketch.offset = number(offset / metresPerUnit);
    sketch.name = "Profile";
    if (why)
        *why = report;
    return sketch;
}

std::optional<Fluid::Sketch> prismSection(const RefData &d, const BodyClass &c, const FitOptions &options, QString *why, double metresPerUnit,
                                          const QVector<int> &skin)
{
    const auto fail = [&](const QString &text) -> std::optional<Fluid::Sketch> { if (why) *why = text; return std::nullopt; };
    if (c.kind != BodyClass::Prismatic)
        return fail("the body is not prismatic");
    Fluid::SketchPlane plane;
    // The frames are fixed to +x, +y, +z: measure along the positive axis.
    const Vec3 positive = Fluid::dot(c.axis, Vec3{1, 1, 1}) < 0 ? c.axis * -1 : c.axis;
    const auto frame = crossPlane(positive, Fluid::dot(c.point, positive) + (Fluid::dot(c.axis, positive) > 0 ? 1 : -1) * c.length / 2, &plane);
    if (!frame)
        return fail("the prism direction must be parallel to x, y or z; turn the reference first");
    auto curves = sectionMesh(d.mesh, d.faces, *frame, 1e-6 * diagonal(d), true);
    // A thick wall cuts into two or more closed curves (inner and outer
    // skin, slots, ports): a Tube wall takes one, the closed curve with the
    // largest area on the chosen skin (its share of points on the skin's
    // faces times its enclosed area), so the main cavity wins over a slot.
    if (!skin.isEmpty() && curves.size() > 1) {
        int best = -1;
        double bestScore = 0;
        const auto planar = toPlane(curves, *frame);
        for (int i = 0; i < curves.size(); ++i) {
            if (!curves[i].closed || curves[i].points.isEmpty())
                continue;
            int on = 0;
            for (int f : curves[i].face)
                on += skin.contains(f);
            double area = 0;
            const auto &l = planar[i];
            for (int k = 0; k + 1 < l.size(); ++k)
                area += cross2(l[k], l[k + 1]) / 2;
            const double score = double(on) / curves[i].points.size() * std::fabs(area);
            if (best < 0 || score > bestScore * (1 + 1e-12))
                best = i, bestScore = score;
        }
        if (best >= 0)
            curves = {curves[best]};
    }
    QVector<QVector<QPointF>> polylines;
    for (auto l : toPlane(curves, *frame)) {
        for (auto &p : l)
            p /= metresPerUnit;
        polylines << l;
    }
    if (polylines.isEmpty())
        return fail("the mid-length section is empty");
    QString report;
    auto sketch = fitSketch(polylines, options, &report);
    if (sketch.entities.isEmpty())
        return fail("the section could not be fitted: " + report);
    const Vec3 o = frame->origin;
    sketch.plane = plane;
    sketch.offset = number((o.x + o.y + o.z) / metresPerUnit);
    sketch.name = "Section";
    if (why)
        *why = report;
    return sketch;
}
}

namespace Cad {
RefData placedData(const RefData &d, const Placement &place)
{
    RefData out = d;
    for (auto &p : out.mesh.v)
        p = Cad::place(place, p);
    const auto direction = [&](const Vec3 &at, const Vec3 &dir) { return Fluid::unit(Cad::place(place, at + dir) - Cad::place(place, at)); };
    for (auto &f : out.faces) {
        auto &s = f.surface;
        s.axis = direction(s.point, s.axis);
        s.point = Cad::place(place, s.point);
        s.radius *= place.scale;
        s.minor *= place.scale;
        s.s0 *= place.scale;
        for (auto &l : f.loops)
            for (auto &p : l.points)
                p = Cad::place(place, p);
        f.area *= place.scale * place.scale;
        f.residual *= place.scale;
    }
    const MeshReport box = inspect(out.mesh);
    out.report.boxMin = box.boxMin;
    out.report.boxMax = box.boxMax;
    return out;
}

std::optional<Fluid::FluidDesign> convertBody(const Fluid::FluidDesign &d, const Fluid::ReferenceBody &r, const RefData &data,
                                              const QMap<QString, QString> &values, QString *why, QStringList *report)
{
    const auto fail = [&](const QString &text) -> std::optional<Fluid::FluidDesign> { if (why) *why = text; return std::nullopt; };
    QString placeWhy;
    const auto where = placement(d, r, &placeWhy);
    if (!where)
        return fail(placeWhy);
    const RefData placed = placedData(data, *where);
    const double perUnit = Fluid::toSI(Fluid::Quantity::Length, Fluid::effectiveUnits(d.units).length, 1);
    bool ok = false;
    const double tolerance = values.value("tolerance", QString::number(5e-5 / perUnit)).toDouble(&ok);
    if (!ok || !(tolerance > 0))
        return fail("Fit tolerance must be a positive number");
    const QString name = values.value("name", "Converted wall").trimmed();
    if (name.isEmpty())
        return fail("Name is empty");
    // The wetted skin (faces towards the largest cavity) or the rest.
    const QVector<int> wetted = wettedSide(placed.mesh, placed.faces);
    QVector<int> surface = wetted;
    if (values.value("surface", "Wetted") == "Outer") {
        surface.clear();
        for (int i = 0; i < placed.faces.size(); ++i)
            if (!wetted.contains(i))
                surface << i;
        if (surface.isEmpty())
            surface = wetted;   // a single skin: both sides are the same faces
    }
    // Detected needs 90 % of the area; a class the user chose needs half, and
    // the faces it leaves are reported for Convert face.
    const QString as = values.value("classify", "Detected");
    const BodyClass::Kind chosen = as == "Axisymmetric" ? BodyClass::Axisymmetric : as == "Prismatic" ? BodyClass::Prismatic : BodyClass::FacesOnly;
    const double minimum = chosen == BodyClass::FacesOnly ? 0.9 : 0.5;
    BodyClass c = classify(placed, surface, minimum, chosen);
    // An open part (a trough, a bracket) has no enclosed cavity, and its
    // "wetted" faces may explain nothing: judge it by every face instead.
    const auto fits = [&](const BodyClass &k) { return k.kind != BodyClass::FacesOnly && (chosen == BodyClass::FacesOnly || k.kind == chosen); };
    bool everyFace = false;
    if (!fits(c)) {
        const BodyClass whole = classify(placed, {}, minimum, chosen);
        if (fits(whole)) {
            c = whole;
            everyFace = true;
            surface.clear();
            for (int i = 0; i < placed.faces.size(); ++i)
                surface << i;
        }
    }
    const auto percent = [](double f) { return QString::number(f * 100, 'f', 1) + " %"; };
    if (chosen != BodyClass::FacesOnly && c.kind != chosen)
        return fail(QString("The body is not %1 enough to convert (%2 of the area explained, at least 50 % needed); convert its faces one by one")
                        .arg(as.toLower(), percent(chosen == BodyClass::Axisymmetric ? c.axisFraction : c.prismFraction)));
    if (c.kind == BodyClass::FacesOnly)
        return fail(QString("The body is neither axisymmetric (%1 of the area) nor prismatic (%2) enough to detect (90 % needed); choose Axisymmetric or "
                            "Prismatic to convert the main part anyway, or use Convert face")
                        .arg(percent(c.axisFraction), percent(c.prismFraction)));
    FitOptions fit;
    fit.tolerance = tolerance;
    QString fitReport;
    const auto sketch = c.kind == BodyClass::Axisymmetric ? meridianProfile(placed, c, fit, &fitReport, perUnit)
                                                          : prismSection(placed, c, fit, &fitReport, perUnit, surface);
    if (!sketch)
        return fail(fitReport);
    Fluid::FluidDesign after = d;
    Fluid::Sketch s = *sketch;
    s.id = Authoring::newAuthorId();
    s.name = name + (c.kind == BodyClass::Axisymmetric ? " profile" : " section");
    s.source = {r.id, c.kind == BodyClass::Axisymmetric ? QString("profile") : QString("section"),
                s.plane == Fluid::SketchPlane::XY ? QString("XY") : s.plane == Fluid::SketchPlane::XZ ? QString("XZ") : QString("YZ")};
    after.sketches << s;
    Fluid::CommandContext ctx;
    ctx.sketch = s.id;
    QMap<QString, QString> feature{{"name", name}, {"role", "Wall"}};
    std::optional<Fluid::FluidDesign> made;
    QString solidWall;   // set when a prism falls back from a Tube to a solid wall
    QString madeWhy;
    if (c.kind == BodyClass::Axisymmetric) {
        int axis = -1;
        for (const auto &e : s.entities)
            if (e.construction)
                axis = e.id;
        ctx.profileOpen = true;
        ctx.profileIndex = 0;
        ctx.axisEntity = axis;
        feature["angle"] = "360";
        made = Fluid::applyCommand(after, Fluid::CommandKind::Revolve, feature, ctx, &madeWhy);
    } else {
        ctx.profileIndex = 0;
        feature["result"] = "Tube wall (fluid inside)";
        feature["extent"] = "Two sides";
        feature["distance"] = QString::number(c.length / 2 / perUnit, 'g', 12);
        made = Fluid::applyCommand(after, Fluid::CommandKind::Extrude, feature, ctx, &madeWhy);
        // A section that is the wall material itself (an open trough, a
        // bracket) or no star-shaped cavity cannot be a Tube wall: extrude it
        // as a solid wall, whose exact plane and cylinder faces a liquid can wet.
        if (!made) {
            feature["result"] = "Solid";
            QString solidWhy;
            made = Fluid::applyCommand(after, Fluid::CommandKind::Extrude, feature, ctx, &solidWhy);
            if (made)
                solidWall = "Solid wall: the section is not a closed cavity a Tube wall can hold (" + madeWhy + "); place liquid on its faces";
            else
                madeWhy += "; as a solid wall: " + solidWhy;
        }
    }
    if (!made)
        return fail("The converted wall does not evaluate: " + madeWhy);
    // The feature remembers its reference for re-import.
    auto &wall = made->features.last();
    wall.link.reference = r.id;
    wall.link.key = c.kind == BodyClass::Axisymmetric ? "profile" : "section";
    if (report) {
        report->clear();
        *report << QString("%1 about %2: %3 % of the %4 area")
                       .arg(c.kind == BodyClass::Axisymmetric ? "Axisymmetric" : "Prismatic")
                       .arg(c.kind == BodyClass::Axisymmetric ? "its axis" : "its direction")
                       .arg(c.fraction * 100, 0, 'f', 1)
                       .arg(everyFace ? QString("whole") : values.value("surface", "Wetted").toLower());
        *report << "Fit: " + fitReport;
        // Wall thickness: coaxial cylinders of the two skins.
        double inner = 0, outer = 0;
        for (int i = 0; i < placed.faces.size(); ++i) {
            const auto &f = placed.faces[i].surface;
            if (f.type != SurfaceType::Cylinder || !parallel(f.axis, c.axis) || lineDistance(f.point, c.point, c.axis) > 1e-3 * diagonal(placed))
                continue;
            (wetted.contains(i) ? inner : outer) = std::max(wetted.contains(i) ? inner : outer, f.radius);
        }
        *report << (inner > 0 && outer > inner ? QString("Wall thickness %1").arg((outer - inner) / perUnit, 0, 'g', 6) : QString("Single skin"));
        if (!solidWall.isEmpty())
            *report << solidWall;
        int left = 0;
        for (int i : c.offAxis)
            left += surface.contains(i);
        if (left)
            *report << QString("%1 faces are not part of the wall (ports, plates, blends): convert them with Convert face").arg(left);
    }
    return made;
}
}

namespace Cad {
double enclosedVolume(const TriMesh &m)
{
    double v = 0;
    for (const auto &t : m.t)
        v += Fluid::dot(m.v[t[0]], Fluid::cross(m.v[t[1]], m.v[t[2]])) / 6;
    return std::fabs(v);
}

Deviation deviation(const Fluid::FluidDesign &d, const Fluid::ReferenceBody &r, const RefData &data)
{
    Deviation out;
    const auto fail = [&](const QString &text) { out.why = text; return out; };
    const Fluid::Feature *wall = nullptr;
    for (const auto &f : d.features)
        if (f.link.reference == r.id && (f.kind == Fluid::FeatureKind::Revolve || f.kind == Fluid::FeatureKind::Extrude) && !f.suppressed)
            wall = &f;
    if (!wall)
        return fail("No wall converted from " + r.name + "; run Convert body first");
    out.feature = wall->name;
    const Fluid::Sketch *sketch = nullptr;
    for (const auto &s : d.sketches)
        if (s.id == wall->sketch)
            sketch = &s;
    QString why;
    const auto frame = sketch ? Fluid::sketchPlaneFrame(d, *sketch, &why) : std::nullopt;
    if (!frame)
        return fail("The converted wall's sketch has no plane: " + why);
    QString placeWhy;
    const auto where = placement(d, r, &placeWhy);
    if (!where)
        return fail(placeWhy);
    const RefData placed = placedData(data, *where);
    const double unit = Fluid::toSI(Fluid::Quantity::Length, Fluid::effectiveUnits(d.units).length, 1);
    const auto embed = [&](const QPointF &p) { return frame->origin + frame->eu * (p.x() * unit) + frame->ev * (p.y() * unit); };
    // The profile or section, finely sampled (SI, in the sketch plane).
    QStringList errors;
    QVector<QVector<Fluid::ProfileSegment>> chains;
    if (wall->profileOpen) {
        chains = Fluid::openChains(*sketch, &errors);
    } else {
        for (const auto &p : Fluid::profiles(*sketch, &errors)) {
            chains << p.outer;
            for (const auto &h : p.holes)
                chains << h;
        }
    }
    QVector<Vec3> samples;
    QVector<int> breaks;   // index where each chain starts
    for (const auto &chain : chains) {
        breaks << samples.size();
        for (const auto &seg : chain) {
            const int n = seg.kind == Fluid::EntityKind::Line ? 1 : 512;
            for (int i = 0; i <= n; ++i)
                samples << embed(Fluid::profilePoint(seg, double(i) / n));
        }
    }
    if (samples.size() < 2)
        return fail("The converted wall's sketch has no profile");
    breaks << samples.size();
    const auto toSegments = [&](const Vec3 &q) {
        double best = 1e300;
        for (int c = 0; c + 1 < breaks.size(); ++c)
            for (int i = breaks[c]; i + 1 < breaks[c + 1]; ++i) {
                const Vec3 a = samples[i], b = samples[i + 1], ab = b - a;
                const double ll = Fluid::dot(ab, ab);
                const double t = ll > 0 ? std::clamp(Fluid::dot(q - a, ab) / ll, 0.0, 1.0) : 0;
                best = std::min(best, Fluid::norm(a + ab * t - q));
            }
        return best;
    };
    out.sourceVolume = enclosedVolume(placed.mesh);
    if (wall->kind == Fluid::FeatureKind::Revolve) {
        // The axis: the sketch's construction line the Revolve turns about.
        Vec3 a0, a1;
        bool found = false;
        for (const auto &e : sketch->entities)
            if (e.id == wall->axisEntity) {
                a0 = embed(Fluid::pointAt(*sketch, e.a));
                a1 = embed(Fluid::pointAt(*sketch, e.b));
                found = true;
            }
        if (!found)
            return fail("The Revolve wall has no sketch axis");
        const Vec3 axis = Fluid::unit(a1 - a0);
        // The radial direction of the profile's side of the plane.
        Vec3 side;
        for (const auto &p : samples)
            side = side + (p - a0 - axis * Fluid::dot(p - a0, axis));
        side = Fluid::unit(side);
        for (const auto &p : placed.mesh.v) {
            const double s = Fluid::dot(p - a0, axis);
            const double rho = Fluid::norm(p - a0 - axis * s);
            out.perVertex << toSegments(a0 + axis * s + side * rho);
        }
        // Pappus: pi sum (r_i^2 + r_i r_j + r_j^2) / 3 dz over the profile.
        double v = 0;
        for (int c = 0; c + 1 < breaks.size(); ++c)
            for (int i = breaks[c]; i + 1 < breaks[c + 1]; ++i) {
                const double ri = Fluid::norm(samples[i] - a0 - axis * Fluid::dot(samples[i] - a0, axis));
                const double rj = Fluid::norm(samples[i + 1] - a0 - axis * Fluid::dot(samples[i + 1] - a0, axis));
                v += M_PI * (ri * ri + ri * rj + rj * rj) / 3 * (Fluid::dot(samples[i + 1] - samples[i], axis));
            }
        out.convertedVolume = std::fabs(v);
    } else {
        const Vec3 n = frame->n;
        for (const auto &p : placed.mesh.v)
            out.perVertex << toSegments(p - n * Fluid::dot(p - frame->origin, n));
        double area = 0;
        for (int c = 0; c + 1 < breaks.size(); ++c)
            for (int i = breaks[c]; i + 1 < breaks[c + 1]; ++i)
                area += Fluid::dot(Fluid::cross(samples[i] - frame->origin, samples[i + 1] - frame->origin), n) / 2;
        const double length = Fluid::Evaluator(d).length(wall->distance, nullptr).value_or(0) * (wall->dims.value("extent") == "two" ? 2 : 1);
        out.convertedVolume = std::fabs(area) * length;
    }
    double sum = 0;
    for (double e : out.perVertex) {
        out.max = std::max(out.max, e);
        sum += e * e;
    }
    out.rms = out.perVertex.isEmpty() ? 0 : std::sqrt(sum / out.perVertex.size());
    out.ok = true;
    return out;
}
}
