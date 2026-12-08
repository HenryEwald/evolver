#include "booleans.h"
#include "constraintrole.h"
#include "vecmath.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace Fluid {
double surfaceLevel(const Surface &s, const Vec3 &p)
{
    const Vec3 a = unit(s.axis), y = p - s.point;
    const double along = dot(y, a);
    const double rho = norm(y - a * along);
    switch (s.type) {
    case SurfaceType::Plane: return along;
    case SurfaceType::Cylinder: return rho - s.radius;
    case SurfaceType::Sphere: return norm(y) - s.radius;
    case SurfaceType::Cone: return rho - std::fabs(s.k * (along - s.s0));
    case SurfaceType::Torus: return std::hypot(rho - s.radius, along) - s.minor;
    default: return std::numeric_limits<double>::quiet_NaN();
    }
}

namespace {
Vec3 levelGradient(const Surface &s, const Vec3 &p, double h)
{
    const auto g = [&](const Vec3 &q) { return surfaceLevel(s, q); };
    return Vec3{g(p + Vec3{h, 0, 0}) - g(p - Vec3{h, 0, 0}), g(p + Vec3{0, h, 0}) - g(p - Vec3{0, h, 0}),
                g(p + Vec3{0, 0, h}) - g(p - Vec3{0, 0, h})} * (1 / (2 * h));
}

// The face's outward normal at a point on it.
Vec3 outwardAt(const Face &f, const Vec3 &p, double h)
{
    if (f.surface.type == SurfaceType::Plane)
        return unit(f.outward);
    return unit(levelGradient(f.surface, p, h)) * (f.outwardAway ? 1 : -1);
}

// A convex extrusion: profile samples on the bottom cap, the extrusion
// direction and length, and the lateral face of each sample.
struct Tool {
    QVector<Vec3> profile;
    QVector<int> lateral;                    // index into faces, -1 at a corner
    Vec3 axis;
    double length = 0;
    QVector<Face> faces;
    double scale = 1;
};

std::optional<Tool> extrusionTool(const Solid &s, QString *why)
{
    const auto fail = [&](const QString &text) -> std::optional<Tool> { *why = text; return std::nullopt; };
    Tool t;
    t.faces = s.faces;
    int bottom = -1, top = -1;
    for (int i = 0; i < s.faces.size() && bottom < 0; ++i)
        for (int j = 0; j < s.faces.size(); ++j)
            if (i != j && s.faces[i].surface.type == SurfaceType::Plane && s.faces[j].surface.type == SurfaceType::Plane
                && dot(unit(s.faces[i].outward), unit(s.faces[j].outward)) < -1 + 1e-12) {
                // The caps: every other face runs along their normal.
                const Vec3 a = unit(s.faces[j].outward);
                bool lateral = true;
                for (int k = 0; k < s.faces.size(); ++k) {
                    if (k == i || k == j)
                        continue;
                    const auto &f = s.faces[k];
                    if (f.surface.type == SurfaceType::Plane)
                        lateral &= std::fabs(dot(unit(f.surface.axis), a)) < 1e-9;
                    else if (f.surface.type == SurfaceType::Cylinder)
                        lateral &= std::fabs(std::fabs(dot(unit(f.surface.axis), a)) - 1) < 1e-9;
                    else
                        lateral = false;
                }
                if (lateral) {
                    bottom = i;
                    top = j;
                    break;
                }
            }
    if (bottom < 0)
        return fail("the Cut tool must be an extrusion with two caps (a Revolve tool is not supported yet)");
    const Face &b = s.faces[bottom];
    if (b.loops.size() != 1)
        return fail("the Cut tool's profile must be one closed curve without holes");
    t.axis = unit(s.faces[top].outward);
    t.length = dot(s.faces[top].surface.point - b.surface.point, t.axis);
    if (!(t.length > 0))
        return fail("the Cut tool has no length");
    const auto &loop = b.loops[0].points;
    double lo = 1e300, hi = -1e300;
    for (const auto &p : loop) {
        lo = std::min({lo, p.x, p.y, p.z});
        hi = std::max({hi, p.x, p.y, p.z});
    }
    t.scale = std::max(hi - lo, t.length);
    const double tol = 1e-9 * t.scale;
    // Convex: every profile point is on or inside every lateral face.
    for (int k = 0; k < s.faces.size(); ++k) {
        if (k == bottom || k == top)
            continue;
        const auto &f = s.faces[k];
        for (const auto &p : loop) {
            const double g = surfaceLevel(f.surface, p) * (f.surface.type == SurfaceType::Plane ? (dot(f.outward, f.surface.axis) < 0 ? -1 : 1)
                                                                                              : (f.outwardAway ? 1 : -1));
            if (g > tol)
                return fail("the Cut tool must be convex");
        }
    }
    // Profile samples, arcs subdivided on their lateral cylinder (2 degree steps).
    double perimeter = 0;
    for (int i = 0; i < loop.size(); ++i)
        perimeter += norm(loop[(i + 1) % loop.size()] - loop[i]);
    const auto lateralOf = [&](const Vec3 &p, const Vec3 &q) {
        for (int k = 0; k < s.faces.size(); ++k)
            if (k != bottom && k != top && std::fabs(surfaceLevel(s.faces[k].surface, p)) < tol && std::fabs(surfaceLevel(s.faces[k].surface, q)) < tol)
                return k;
        return -1;
    };
    for (int i = 0; i < loop.size(); ++i) {
        const Vec3 p = loop[i], q = loop[(i + 1) % loop.size()];
        const int k = lateralOf(p, q);
        const bool arc = k >= 0 && s.faces[k].surface.type == SurfaceType::Cylinder;
        if (arc) {
            const auto &c = s.faces[k].surface;
            const Vec3 a = unit(c.axis);
            const auto radial = [&](const Vec3 &x) { const Vec3 y = x - c.point; return y - a * dot(y, a); };
            const Vec3 rp = radial(p), rq = radial(q), base = p - rp;
            const double angle = std::atan2(dot(cross(rp, rq), a), dot(rp, rq));
            const int n = std::max(1, int(std::ceil(std::fabs(angle) / (2 * M_PI / 180))));
            const Vec3 e1 = unit(rp), e2 = cross(a, e1);
            for (int j = 0; j < n; ++j) {
                const double th = angle * j / n;
                t.profile << base + (e1 * std::cos(th) + e2 * std::sin(th)) * c.radius;
                t.lateral << k;
            }
        } else {
            const int n = std::max(1, int(std::ceil(norm(q - p) / (perimeter / 720))));
            for (int j = 0; j < n; ++j) {
                t.profile << p + (q - p) * (double(j) / n);
                t.lateral << (j == 0 ? -1 : k);
            }
        }
    }
    return t;
}

// Inside the convex tool (lateral faces and caps).
bool insideTool(const Tool &t, const Vec3 &p)
{
    const double tol = 1e-9 * t.scale;
    for (const auto &f : t.faces) {
        const double sign = f.surface.type == SurfaceType::Plane ? (dot(f.outward, f.surface.axis) < 0 ? -1 : 1) : (f.outwardAway ? 1 : -1);
        if (surfaceLevel(f.surface, p) * sign > tol)
            return false;
    }
    return true;
}

// Roots of the face's level along a tool line, inside the face; grazing lines set why.
QVector<double> lineRoots(const Face &f, const Tool &t, const Vec3 &p0, QString *why)
{
    QVector<double> roots;
    const int steps = 400;
    const auto g = [&](double w) { return surfaceLevel(f.surface, p0 + t.axis * w); };
    double w0 = 0, g0 = g(0);
    for (int i = 1; i <= steps; ++i) {
        const double w1 = t.length * i / steps, g1 = g(w1);
        if ((g0 <= 0 && g1 > 0) || (g0 > 0 && g1 <= 0)) {
            double a = w0, b = w1, ga = g0;
            for (int k = 0; k < 200 && b - a > 1e-15 * t.scale; ++k) {
                const double m = 0.5 * (a + b), gm = g(m);
                if ((ga <= 0) == (gm <= 0)) {
                    a = m;
                    ga = gm;
                } else {
                    b = m;
                }
            }
            const double w = 0.5 * (a + b);
            const Vec3 x = p0 + t.axis * w;
            if (insideFace(x, f, 1e-9 * t.scale)) {
                const Vec3 n = unit(levelGradient(f.surface, x, 1e-6 * t.scale));
                if (std::fabs(dot(n, t.axis)) < std::sin(M_PI / 180))
                    *why = "the tool grazes the face (its lines run along the surface)";
                roots << w;
            }
        }
        w0 = w1;
        g0 = g1;
    }
    return roots;
}

// The signed area vector of a closed loop.
Vec3 loopArea(const QVector<Vec3> &l)
{
    Vec3 s;
    for (int i = 0; i < l.size(); ++i)
        s = s + cross(l[i], l[(i + 1) % l.size()]);
    return s * 0.5;
}

struct Curve {
    int solid = -1, face = -1;
    QVector<Vec3> points;
    double meanW = 0;
};

// Cuts one tool into the target solids; false with why when refused.
bool cutWith(const Feature &tool, const Tool &t, QVector<Solid> &solids, const QVector<int> &targets, QString *why)
{
    QVector<Curve> curves;
    QVector<QVector<int>> removed(solids.size());
    for (int si : targets) {
        auto &solid = solids[si];
        for (int fi = 0; fi < solid.faces.size(); ++fi) {
            const Face &f = solid.faces[fi];
            if (std::isnan(surfaceLevel(f.surface, f.surface.point))) {
                // Profile-backed faces cannot be cut; one away from the tool is left alone.
                QVector<Vec3> samples;
                for (const auto &l : f.loops)
                    samples += l.points;
                if (f.patch)
                    for (int i = 0; i <= 16; ++i)
                        for (int j = 0; j <= 16; ++j)
                            samples << f.patch(i / 16.0, j / 16.0);
                QVector<Vec3> reach;
                for (const auto &p : t.profile)
                    reach << p << p + t.axis * t.length;
                const auto box = [](const QVector<Vec3> &v, Vec3 &lo, Vec3 &hi) {
                    lo = {1e300, 1e300, 1e300};
                    hi = {-1e300, -1e300, -1e300};
                    for (const auto &p : v) {
                        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                    }
                };
                Vec3 flo, fhi, tlo, thi;
                box(samples, flo, fhi);
                box(reach, tlo, thi);
                const bool clear = samples.isEmpty() || flo.x > thi.x || tlo.x > fhi.x || flo.y > thi.y || tlo.y > fhi.y || flo.z > thi.z || tlo.z > fhi.z;
                if (!clear) {
                    *why = QString("face %1 of the target has no exact primitive surface to cut").arg(fi);
                    return false;
                }
                continue;
            }
            // A face wholly inside the tool goes away.
            bool inside = !f.loops.isEmpty();
            for (const auto &l : f.loops)
                for (const auto &p : l.points)
                    inside = inside && insideTool(t, p);
            if (inside) {
                removed[si] << fi;
                continue;
            }
            QVector<QVector<double>> roots;
            int count = -1;
            for (const auto &p : t.profile) {
                QString grazing;
                roots << lineRoots(f, t, p, &grazing);
                if (!grazing.isEmpty()) {
                    *why = grazing;
                    return false;
                }
                if (count < 0)
                    count = roots.last().size();
                else if (roots.last().size() != count) {
                    *why = QString("the cut crosses the edge of face %1 of the target; trimmed outer loops are not supported").arg(fi);
                    return false;
                }
            }
            for (int k = 0; k < count; ++k) {
                Curve c;
                c.solid = si;
                c.face = fi;
                for (int i = 0; i < t.profile.size(); ++i) {
                    c.points << t.profile[i] + t.axis * roots[i][k];
                    c.meanW += roots[i][k] / t.profile.size();
                }
                curves << c;
            }
        }
    }
    if (curves.isEmpty() && std::all_of(removed.cbegin(), removed.cend(), [](const QVector<int> &r) { return r.isEmpty(); })) {
        *why = "the tool does not cut the target";
        return false;
    }
    const QString rim = tool.rim.isEmpty() ? QString("seal") : tool.rim;
    // The lateral surface along a curve, when the profile is one surface.
    int lateral = t.lateral.value(0);
    bool single = lateral >= 0;
    for (int k : t.lateral)
        single = single && k == lateral;
    if (rim != "seal" && !single) {
        *why = "a pinned or bored rim needs a tool whose side is one surface (a circle)";
        return false;
    }
    for (const auto &c : curves) {
        Face &f = solids[c.solid].faces[c.face];
        QVector<Vec3> points = c.points;
        // Holes run clockwise about the face's outward normal.
        Vec3 centre;
        for (const auto &p : points)
            centre = centre + p;
        centre = centre * (1.0 / points.size());
        if (dot(loopArea(points), outwardAt(f, points[0], 1e-6 * t.scale)) > 0)
            std::reverse(points.begin(), points.end());
        Loop l;
        l.points = points;
        l.curveKind = QVector<int>(points.size(), 0);
        l.sampled = true;
        f.loops << l;
        HoleRim r;
        r.tool = tool.id;
        r.role = rim;
        r.singleSurface = single;
        if (single)
            r.lateral = t.faces[lateral].surface;
        r.loop = f.loops.size() - 1;
        r.boreDegrees = tool.dims.value("bore_angle", "90");
        f.rims << r;
    }
    if (rim == "bore") {
        // The tool's side between consecutive curves along the extrusion is the bore.
        auto ordered = curves;
        std::sort(ordered.begin(), ordered.end(), [](const Curve &a, const Curve &b) { return a.meanW < b.meanW; });
        if (ordered.size() % 2 || ordered.isEmpty()) {
            *why = "a bored rim needs the tool to pass through the wall";
            return false;
        }
        for (int i = 0; i + 1 < ordered.size(); i += 2) {
            Face bore;
            bore.feature = tool.id;
            bore.boreOf = solids[ordered[i].solid].feature;
            bore.surface = t.faces[lateral].surface;
            bore.outwardAway = false;   // out of the wall material is into the hole
            bore.loops = {{ordered[i].points, QVector<int>(ordered[i].points.size(), 0), true},
                          {ordered[i + 1].points, QVector<int>(ordered[i + 1].points.size(), 0), true}};
            const Vec3 y = ordered[i].points[0] - bore.surface.point, a = unit(bore.surface.axis);
            bore.outward = unit(y - a * dot(y, a)) * -1;
            auto &into = solids[ordered[i].solid];
            bore.index = into.faces.size();
            into.faces << bore;
        }
    }
    for (int si = 0; si < solids.size(); ++si)
        for (int k = removed[si].size() - 1; k >= 0; --k)
            solids[si].faces.removeAt(removed[si][k]);
    return true;
}
}

CutResult applyBooleans(const FluidDesign &d, QVector<Solid> solids)
{
    CutResult out;
    QVector<Solid> tools;
    for (int i = 0; i < solids.size();) {
        const Feature *f = d.feature(solids[i].feature);
        if (f && (f->operation == "cut" || f->operation == "intersect")) {
            tools << solids.takeAt(i);
            continue;
        }
        ++i;
    }
    for (const auto &toolSolid : tools) {
        const Feature &tool = *d.feature(toolSolid.feature);
        const QString op = tool.operation == "cut" ? QString("Cut") : QString("Intersect");
        const auto refuse = [&](const QString &why) { out.refused << tool.name + ": " + op + " refused: " + why; };
        QString why;
        const auto t = extrusionTool(toolSolid, &why);
        if (!t) {
            refuse(why);
            continue;
        }
        // The listed bodies, else every wall and constraint surface (an
        // untouched one gains no curve).
        QVector<int> targets;
        bool fluid = false;
        for (int i = 0; i < solids.size(); ++i) {
            const bool cuttable = solids[i].role == Role::Wall || solids[i].role == Role::Constraint;
            if (tool.targets.isEmpty() ? cuttable : tool.targets.contains(solids[i].feature)) {
                targets << i;
                fluid = fluid || !cuttable;
            }
        }
        if (fluid) {
            refuse("only walls and constraint surfaces can be cut");
            continue;
        }
        if (targets.isEmpty()) {
            refuse("there is no wall to cut");
            continue;
        }
        if (tool.operation == "intersect") {
            // Only the case where the target lies inside the tool is exact here.
            bool inside = true;
            for (int i : targets)
                for (const auto &f : solids[i].faces)
                    for (const auto &l : f.loops)
                        for (const auto &p : l.points)
                            inside = inside && insideTool(*t, p);
            if (!inside)
                refuse("the bodies cross; Intersect keeps a target only when it lies inside the tool");
            continue;
        }
        auto trial = solids;
        if (!cutWith(tool, *t, trial, targets, &why)) {
            refuse(why);
            continue;
        }
        solids = trial;
    }
    out.solids = solids;
    return out;
}
}
