// D-259 Task 15: polylines to sketch lines, arcs and circles.
#include "unit.h"
#include "cad/curvefit.h"
#include "cad/meshreaders.h"
#include "cad/section.h"
#include "fluid/vecmath.h"
#include "fluid/profiles.h"
#include <cmath>
using namespace Fluid;
using namespace Cad;

namespace {
// The Section mockup bracket (bracket.dxf), sampled every 5 degrees on its arcs.
QVector<QPointF> bracketOutline()
{
    QVector<QPointF> p{{0, 0}, {284, 0}, {284, 38}, {74, 38}};
    for (int k = 1; k < 18; ++k) {                          // fillet R14 about (74, 52), 270 -> 180 degrees
        const double a = (270 - 5 * k) * M_PI / 180;
        p << QPointF(74 + 14 * std::cos(a), 52 + 14 * std::sin(a));
    }
    p << QPointF(60, 52) << QPointF(60, 190);
    for (int k = 1; k < 36; ++k) {                          // top R30 about (30, 190), 0 -> 180 degrees
        const double a = 5 * k * M_PI / 180;
        p << QPointF(30 + 30 * std::cos(a), 190 + 30 * std::sin(a));
    }
    p << QPointF(0, 190) << QPointF(0, 0);
    return p;
}
QVector<QPointF> circle(QPointF c, double r, int n, double noise)
{
    QVector<QPointF> p;
    for (int k = 0; k <= n; ++k) {
        const double a = 2 * M_PI * (k % n) / n, d = noise * std::sin(7.3 * (k % n) + 0.4);   // deterministic noise
        p << c + QPointF(std::cos(a), std::sin(a)) * (r + d);
    }
    return p;
}
int count(const Sketch &s, EntityKind k)
{
    int n = 0;
    for (const auto &e : s.entities)
        n += e.kind == k;
    return n;
}
int count(const Sketch &s, ConstraintKind k)
{
    int n = 0;
    for (const auto &c : s.constraints)
        n += c.kind == k;
    return n;
}
}

UNIT_SUITE(curveFitBracket)
{
    QString report;
    const auto s = fitSketch({bracketOutline(), circle({30, 166}, 10, 72, 0)}, {0.05, false, 0, true}, &report);
    u.check(count(s, EntityKind::Line) == 5 && count(s, EntityKind::Arc) == 2 && count(s, EntityKind::Circle) == 1,
            "bracket fits 5 lines, 2 arcs and 1 circle: " + report);
    u.check(report.startsWith("5 lines, 2 arcs, 1 circle"), "report names the counts: " + report);
    for (const auto &e : s.entities) {
        if (e.kind == EntityKind::Arc && std::fabs(e.radius - 14) < 0.05)
            u.check(std::hypot(s.points[e.centre].x - 74, s.points[e.centre].y - 52) < 0.05, "fillet centre (74, 52)");
        if (e.kind == EntityKind::Arc && std::fabs(e.radius - 30) < 0.05)
            u.check(std::hypot(s.points[e.centre].x - 30, s.points[e.centre].y - 190) < 0.05, "top arc centre (30, 190)");
        if (e.kind == EntityKind::Circle)
            u.near(e.radius, 10, 1e-9, "hole radius");
    }
    int arcRadii = 0;
    for (const auto &e : s.entities)
        arcRadii += e.kind == EntityKind::Arc && (std::fabs(e.radius - 14) < 0.05 || std::fabs(e.radius - 30) < 0.05);
    u.check(arcRadii == 2, "arc radii 14 and 30");
    u.check(count(s, ConstraintKind::Horizontal) == 2 && count(s, ConstraintKind::Vertical) == 3, "2 horizontal and 3 vertical lines");
    u.check(count(s, ConstraintKind::Tangent) >= 3, "tangent joints at both ends of the fillet and the top arc");
    // The fitted sketch is one closed profile with the hole, as Extrude reads it.
    QStringList why;
    const auto loops = profiles(s, &why);
    u.check(why.isEmpty() && loops.size() == 1 && loops[0].outer.size() == 7 && loops[0].holes.size() == 1,
            "profiles reads one outline of 7 segments with the hole: " + why.join("; "));
    const auto snapped = fitSketch({bracketOutline()}, {0.05, false, 0.1, true}, &report);
    bool onGrid = true;
    for (const auto &p : snapped.points)
        onGrid &= std::fabs(p.x * 10 - std::round(p.x * 10)) < 1e-6 && std::fabs(p.y * 10 - std::round(p.y * 10)) < 1e-6;
    u.check(onGrid, "snap 0.1 puts every point on the 0.1 grid");
}

UNIT_SUITE(curveFitCircles)
{
    QString report;
    const auto noisy = fitSketch({circle({5, -3}, 20, 90, 0.01)}, {0.05, false, 0, true}, &report);
    u.check(noisy.entities.size() == 1 && count(noisy, EntityKind::Circle) == 1, "noisy circle fits one circle: " + report);
    if (count(noisy, EntityKind::Circle) == 1) {
        const auto &e = noisy.entities[0];
        u.near(e.radius, 20, 0.01, "noisy circle radius");
        u.check(std::hypot(noisy.points[e.centre].x - 5, noisy.points[e.centre].y + 3) < 0.01, "noisy circle centre");
    }
    // A square's corners are cocircular, but its edges turn 90 degrees: four lines.
    const auto square = fitSketch({{{0, 0}, {10, 0}, {10, 10}, {0, 10}, {0, 0}}}, {0.05, false, 0, true}, &report);
    u.check(count(square, EntityKind::Line) == 4 && square.entities.size() == 4, "square stays four lines: " + report);
    // A wavy open curve: lines only without splines, one spline with them.
    QVector<QPointF> wave;
    for (int k = 0; k <= 40; ++k)
        wave << QPointF(k, 3 * std::sin(k * 0.15) + 0.4 * std::sin(k * 0.9));
    const auto plain = fitSketch({wave}, {0.01, false, 0, false}, &report);
    u.check(count(plain, EntityKind::Spline) == 0, "spline option off never emits splines: " + report);
    const auto smooth = fitSketch({wave}, {0.01, true, 0, false}, &report);
    u.check(count(smooth, EntityKind::Spline) >= 1, "spline option on turns the smooth run into a spline: " + report);
    u.check(fitSketch({}, {0.05, false, 0, true}, &report).entities.isEmpty() && report.startsWith("nothing"), "no polylines, no entities");
}

// The bracket STL cut at mid-thickness, fitted as Section to sketch does it.
UNIT_SUITE(curveFitBracketSection)
{
    QString format, error;
    auto m = readMesh(":/cad/bracket-binary.stl", {}, &format, &error);
    u.check(m.has_value(), "bracket STL reads: " + error);
    if (!m)
        return;
    heal(*m, 1e-6, true);
    const auto fr = frame({0, 0, 5}, {0, 0, 1});
    const auto curves = toPlane(sectionMesh(*m, fr, 1e-9), fr);
    u.check(curves.size() == 2, "mid-plane section gives the outline and the hole");
    QString report;
    const auto s = fitSketch(curves, {0.05, false, 0.1, true}, &report);
    u.check(count(s, EntityKind::Line) == 5 && count(s, EntityKind::Arc) == 2 && count(s, EntityKind::Circle) == 1,
            "bracket section fits 5 lines, 2 arcs and 1 circle: " + report);
    QStringList why;
    const auto loops = profiles(s, &why);
    u.check(why.isEmpty() && loops.size() == 1 && loops[0].holes.size() == 1, "the fitted section is one profile with a hole: " + why.join("; "));
}

// A straight run is a line, never an arc of enormous radius, and a section
// spike a -> b -> a folds away (seen on a sectioned STL: arc centres at 5e17).
UNIT_SUITE(curveFitStraightRuns)
{
    QVector<QPointF> p;
    for (int k = 0; k <= 20; ++k)
        p << QPointF(0, 85 - 2.8 * k + 1e-13 * (k % 3));   // collinear, with round-off
    p << QPointF(50, 29) << QPointF(50, 85) << QPointF(1.65, 85) << QPointF(0, 85) << QPointF(1.65, 85) << QPointF(0, 85);
    FitOptions options;
    options.tolerance = 0.05;
    QString report;
    const auto s = fitSketch({p}, options, &report);
    u.check(count(s, EntityKind::Arc) == 0 && count(s, EntityKind::Circle) == 0, "no arcs on straight runs: " + report);
    bool finite = true;
    for (const auto &q : s.points)
        finite &= std::fabs(q.x) < 1e3 && std::fabs(q.y) < 1e3;
    u.check(finite, "no far-away arc centres");
    u.check(count(s, EntityKind::Line) == 4, "the spike folds away, four lines remain: " + report);
}
