#include "featuremods.h"
#include "booleans.h"
#include "evaluator.h"
#include "vecmath.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace Fluid {
namespace {
Vec3 planeNormal(const QString &plane)
{
    const QString p = plane.toLower();
    return p == "xz" ? Vec3{0, 1, 0} : p == "yz" ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
}

// A whole solid moved by a point map and its linear part; reflect reverses loops.
void transformSolid(Solid &s, const std::function<Vec3(const Vec3 &)> &point, const std::function<Vec3(const Vec3 &)> &linear, bool reflect)
{
    for (auto &f : s.faces) {
        f.surface.point = point(f.surface.point);
        f.surface.axis = unit(linear(f.surface.axis));
        f.outward = unit(linear(f.outward));
        for (auto &l : f.loops) {
            for (auto &p : l.points)
                p = point(p);
            if (reflect) {
                std::reverse(l.points.begin(), l.points.end());
                if (!l.curveKind.isEmpty()) {
                    // Segment i ran from point i to i+1: after reversal it runs from n-2-i to n-1-i.
                    QVector<int> kinds(l.curveKind.size());
                    for (int i = 0; i < kinds.size(); ++i)
                        kinds[i] = l.curveKind[(2 * kinds.size() - 2 - i) % kinds.size()];
                    l.curveKind = kinds;
                }
            }
        }
        for (auto &r : f.rims) {
            r.lateral.point = point(r.lateral.point);
            r.lateral.axis = unit(linear(r.lateral.axis));
        }
        if (f.patch) {
            auto patch = f.patch;
            f.patch = [patch, point](double u, double v) { return point(patch(u, v)); };
            if (reflect)
                f.patchForward = !f.patchForward;
        }
        for (auto &t : f.displayTriangles) {
            for (auto &p : t)
                p = point(p);
            if (reflect)
                std::swap(t[1], t[2]);
        }
    }
}

Vec3 rotateAbout(const Vec3 &v, const Vec3 &axis, double angle)
{
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) + axis * (dot(axis, v) * (1 - std::cos(angle)));
}

// Sutherland-Hodgman of one closed loop against the half-space keep >= 0;
// chords along the plane are appended to `cuts`.
QVector<Vec3> clipLoop(const QVector<Vec3> &loop, const std::function<double(const Vec3 &)> &keep, QVector<std::array<Vec3, 2>> &cuts)
{
    QVector<Vec3> out;
    const int n = loop.size();
    std::optional<Vec3> exit;
    for (int i = 0; i < n; ++i) {
        const Vec3 a = loop[i], b = loop[(i + 1) % n];
        const double ga = keep(a), gb = keep(b);
        if (ga >= 0)
            out << a;
        if ((ga >= 0) != (gb >= 0)) {
            const Vec3 x = a + (b - a) * (ga / (ga - gb));
            out << x;
            if (ga >= 0)
                exit = x;
            else if (exit) {
                cuts.append({*exit, x});
                exit.reset();
            }
        }
    }
    // A chord that wraps past the loop's start.
    if (exit && !out.isEmpty()) {
        for (int i = 0; i < n; ++i) {
            const Vec3 a = loop[i], b = loop[(i + 1) % n];
            const double ga = keep(a), gb = keep(b);
            if (ga < 0 && gb >= 0) {
                cuts.append({*exit, a + (b - a) * (ga / (ga - gb))});
                break;
            }
        }
    }
    return out;
}

// The solid's part on the keep side of the plane (n . p - c >= 0 for sign +1).
std::optional<Solid> clipSolid(const Solid &s, const Vec3 &n, double c, double sign, double scale, QString *why)
{
    const auto keep = [&](const Vec3 &p) { const double g = sign * (dot(p, n) - c); return std::fabs(g) < 1e-12 * scale ? 0.0 : g; };
    Solid out = s;
    out.faces.clear();
    QVector<std::array<Vec3, 2>> cuts;
    QVector<QVector<Vec3>> circles;
    for (const auto &f : s.faces) {
        bool any = false, all = true;
        for (const auto &l : f.loops)
            for (const auto &p : l.points) {
                any = any || keep(p) > 0;
                all = all && keep(p) >= 0;
            }
        if (all) {
            out.faces << f;
            continue;
        }
        if (!any)
            continue;
        if (f.surface.type == SurfaceType::Plane) {
            Face g = f;
            g.loops.clear();
            g.rims.clear();
            for (int i = 0; i < f.loops.size(); ++i) {
                auto pts = clipLoop(f.loops[i].points, keep, cuts);
                if (pts.size() >= 3)
                    g.loops << Loop{pts, QVector<int>(pts.size(), 0), true};
                else if (i == 0)
                    break;
            }
            if (!g.loops.isEmpty())
                out.faces << g;
            continue;
        }
        const bool across = (f.surface.type == SurfaceType::Cylinder || f.surface.type == SurfaceType::Cone)
            && std::fabs(std::fabs(dot(unit(f.surface.axis), n)) - 1) < 1e-9;
        if (!across) {
            if (why)
                *why = "the plane crosses a curved face along its length; Split cuts curved faces only across their axis";
            return std::nullopt;
        }
        // Loops beyond the plane become the circle where the plane meets the surface.
        Face g = f;
        const Vec3 a = unit(f.surface.axis);
        const double along = (c - dot(f.surface.point, n)) / dot(a, n);   // axial position of the plane
        const double radius = f.surface.type == SurfaceType::Cylinder ? f.surface.radius : std::fabs(f.surface.k * (along - f.surface.s0));
        const Vec3 centre = f.surface.point + a * along;
        for (auto &l : g.loops) {
            bool beyond = false;
            for (const auto &p : l.points)
                beyond = beyond || keep(p) < 0;
            if (!beyond)
                continue;
            QVector<Vec3> circle;
            for (const auto &p : l.points) {
                const Vec3 y = p - f.surface.point;
                const Vec3 radial = unit(y - a * dot(y, a));
                circle << centre + radial * radius;
            }
            l.points = circle;
            circles << circle;
        }
        g.rims.clear();
        out.faces << g;
    }
    // The cut face: chords chained into loops, and the circles.
    QVector<QVector<Vec3>> loops = circles;
    const double tol = 1e-9 * scale;
    QVector<bool> used(cuts.size(), false);
    for (int i = 0; i < cuts.size(); ++i) {
        if (used[i])
            continue;
        used[i] = true;
        QVector<Vec3> loop{cuts[i][0], cuts[i][1]};
        bool grown = true;
        while (grown) {
            grown = false;
            for (int j = 0; j < cuts.size(); ++j)
                if (!used[j]) {
                    if (norm(cuts[j][0] - loop.last()) < tol) {
                        loop << cuts[j][1];
                        used[j] = grown = true;
                    } else if (norm(cuts[j][1] - loop.last()) < tol) {
                        loop << cuts[j][0];
                        used[j] = grown = true;
                    }
                }
        }
        if (norm(loop.first() - loop.last()) < tol)
            loop.removeLast();
        if (loop.size() >= 3)
            loops << loop;
    }
    if (!loops.isEmpty()) {
        // The largest loop is the outer boundary; loops inside it are holes.
        const Vec3 outward = n * -sign;
        const auto area = [&](const QVector<Vec3> &l) {
            Vec3 sum;
            for (int i = 0; i < l.size(); ++i)
                sum = sum + cross(l[i], l[(i + 1) % l.size()]);
            return dot(sum, outward) / 2;
        };
        std::sort(loops.begin(), loops.end(), [&](const auto &x, const auto &y) { return std::fabs(area(x)) > std::fabs(area(y)); });
        Face cut;
        cut.feature = s.feature;
        cut.surface.type = SurfaceType::Plane;
        cut.surface.axis = outward;
        cut.surface.point = loops[0][0];
        cut.outward = outward;
        cut.splitFace = true;
        for (int i = 0; i < loops.size(); ++i) {
            auto l = loops[i];
            // Outer loop counter-clockwise about the outward normal, holes clockwise.
            if ((area(l) > 0) != (i == 0))
                std::reverse(l.begin(), l.end());
            cut.loops << Loop{l, QVector<int>(l.size(), 0), true};
        }
        cut.index = s.faces.size() + 500;
        out.faces << cut;
    }
    return out;
}
}

std::optional<Surface> offsetSurface(const Surface &s, double d, QString *why)
{
    Surface out = s;
    const auto fail = [&](const QString &text) -> std::optional<Surface> { if (why) *why = text; return std::nullopt; };
    switch (s.type) {
    case SurfaceType::Plane: out.point = s.point + unit(s.axis) * d; break;
    case SurfaceType::Cylinder:
    case SurfaceType::Sphere:
        out.radius = s.radius + d;
        if (!(out.radius > 0))
            return fail("the offset surface would have no radius");
        break;
    case SurfaceType::Torus:
        out.minor = s.minor + d;
        if (!(out.minor > 0) || out.minor >= s.radius)
            return fail("the offset torus would have no tube or cross its axis");
        break;
    case SurfaceType::Cone: {
        const double k = std::fabs(s.k);
        if (!(k > 0))
            return fail("the cone has no slope");
        out.s0 = s.s0 + (s.k > 0 ? -1 : 1) * d * std::sqrt(1 + k * k) / k;
        break;
    }
    default: return fail("only plane, cylinder, cone, sphere and torus faces can be offset exactly");
    }
    return out;
}

void applyFeatureModifiers(const Feature &f, const Evaluator &e, Solid &s, QVector<Solid> &extra, QStringList &errors)
{
    const auto length = [&](const QString &key) { return e.length(f.dims.value(key, "0"), nullptr).value_or(0); };
    const auto value = [&](const QString &key, const QString &fallback) { return e.value(f.dims.value(key, fallback), nullptr).value_or(0); };
    double scale = 0;
    for (const auto &face : s.faces)
        for (const auto &l : face.loops)
            for (const auto &p : l.points)
                scale = std::max(scale, norm(p));
    scale = std::max(scale, 1e-9);
    const QString pattern = f.dims.value("pattern");
    if (!pattern.isEmpty()) {
        for (const auto &face : s.faces)
            if (face.surface.prism) {
                errors.append(f.name + ": Pattern and Mirror do not copy tube walls");
                return;
            }
        const auto copy = [&](int k, const std::function<Vec3(const Vec3 &)> &point, const std::function<Vec3(const Vec3 &)> &linear, bool reflect) {
            Solid c = s;
            transformSolid(c, point, linear, reflect);
            for (auto &face : c.faces)
                face.index += 1000 * k;
            extra << c;
        };
        if (pattern == "linear") {
            const int n = int(value("pattern_count", "2"));
            const Vec3 step{length("pattern_dx"), length("pattern_dy"), length("pattern_dz")};
            for (int k = 1; k < n; ++k)
                copy(k, [=](const Vec3 &p) { return p + step * k; }, [](const Vec3 &v) { return v; }, false);
        } else if (pattern == "circular") {
            const int n = int(value("pattern_count", "2"));
            const double total = value("pattern_angle", "360") * M_PI / 180;
            const Vec3 axis = planeNormal(f.dims.value("pattern_axis") == "x" ? "yz" : f.dims.value("pattern_axis") == "y" ? "xz" : "xy");
            const double step = std::fabs(total - 2 * M_PI) < 1e-12 ? total / n : total / std::max(1, n - 1);
            for (int k = 1; k < n; ++k)
                copy(k, [=](const Vec3 &p) { return rotateAbout(p, axis, step * k); }, [=](const Vec3 &v) { return rotateAbout(v, axis, step * k); }, false);
        } else if (pattern == "mirror") {
            const Vec3 n = planeNormal(f.dims.value("pattern_axis", "xy"));
            const double offset = length("pattern_offset");
            copy(1, [=](const Vec3 &p) { return p - n * (2 * (dot(p, n) - offset)); }, [=](const Vec3 &v) { return v - n * (2 * dot(v, n)); }, true);
        }
    }
    const QString split = f.dims.value("split_plane");
    if (!split.isEmpty()) {
        const Vec3 n = planeNormal(split);
        const double c = length("split_offset");
        const QString keep = f.dims.value("split_keep", "positive");
        QVector<Solid> sides;
        for (double sign : {1.0, -1.0}) {
            if ((sign > 0 && keep == "negative") || (sign < 0 && keep == "positive"))
                continue;
            QString why;
            auto side = clipSolid(s, n, c, sign, scale, &why);
            if (!side) {
                errors.append(f.name + ": Split refused: " + why);
                return;
            }
            if (side->faces.isEmpty()) {
                errors.append(f.name + ": Split leaves nothing on the kept side");
                return;
            }
            sides << *side;
        }
        s = sides[0];
        if (sides.size() > 1) {
            for (auto &face : sides[1].faces)
                face.index += 2000;
            extra << sides[1];
        }
    }
}
}
