#include "bodyconvert.h"
#include "section.h"
#include "../fluid/vecmath.h"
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

BodyClass classify(const RefData &d, const QVector<int> &wetted)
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
    if (bestAxis / total >= 0.9) {
        out.kind = BodyClass::Axisymmetric;
        out.point = axisPoint;
        out.axis = axisDir;
        out.fraction = bestAxis / total;
        split([&](const RefFace &f) { return onAxis(f, axisPoint, axisDir, tol); });
    } else if (bestLateral > 0 && bestPrism / total >= 0.9) {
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
        int score = 0;
        double length = 0;
        const auto finish = [&] {
            if (run.size() >= 3 && (score > bestScore || (score == bestScore && length > bestLength))) {
                best = run;
                bestScore = score;
                bestLength = length;
            }
            run.clear();
            score = 0;
            length = 0;
        };
        for (int s = 0; s < count; ++s) {
            const int k = (start + s) % n, k1 = (k + 1) % n;
            const double rk = radial(pts[k]), r1 = radial(pts[k1]);
            if (rk <= 0 && r1 > 0) {
                const double t = rk / (rk - r1);
                run << pts[k] + (pts[k1] - pts[k]) * t;
            }
            if (r1 > 0) {
                if (!run.isEmpty())
                    length += std::hypot(pts[k1].x() - run.last().x(), pts[k1].y() - run.last().y());
                run << pts[k1];
                score += explained.contains(faces.value(k1, -1));
            } else if (rk > 0) {
                const double t = rk / (rk - r1);
                run << pts[k] + (pts[k1] - pts[k]) * t;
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
    auto sketch = fitSketch({scaled}, options, &report);
    if (sketch.entities.isEmpty())
        return fail("the profile could not be fitted: " + report);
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
    sketch.plane = plane;
    sketch.offset = number(offset / metresPerUnit);
    sketch.name = "Profile";
    if (why)
        *why = report;
    return sketch;
}

std::optional<Fluid::Sketch> prismSection(const RefData &d, const BodyClass &c, const FitOptions &options, QString *why, double metresPerUnit)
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
    const auto curves = sectionMesh(d.mesh, d.faces, *frame, 1e-6 * diagonal(d), true);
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
