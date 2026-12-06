// D-259 Task 6: primitive fits recover synthetic surfaces.
#include "unit.h"
#include "cad/fit.h"
#include "fluid/vecmath.h"
#include <cmath>
using namespace Fluid;
using Cad::FitResult;

namespace {
struct Cloud { QVector<Vec3> p, n; };
// Deterministic noise in [-amp, amp] along the normal.
struct Noise {
    quint64 state = 88172645463325252ull;
    double next() { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return double(state % 2000001) / 1000000.0 - 1; }
};
void push(Cloud &c, Vec3 p, Vec3 n, double amp, Noise &noise)
{
    n = unit(n);
    c.p << p + n * (amp * noise.next());
    c.n << n;
}
// A tilted frame so no fit sees axis-aligned data.
const Vec3 A = unit({0.3, -0.2, 0.93});
PlaneFrame tilt(Vec3 origin) { return frame(origin, A); }

Cloud plane(double amp)
{
    Noise noise; Cloud c; const auto f = tilt({5, -3, 2});
    for (int i = 0; i < 40; ++i) for (int j = 0; j < 40; ++j)
        push(c, f.origin + f.eu * (i - 20) + f.ev * (j * 0.7), f.n, amp, noise);
    return c;
}
Cloud sphere(double amp, Vec3 centre, double R)
{
    Noise noise; Cloud c;
    for (int i = 1; i < 40; ++i) for (int j = 0; j < 60; ++j) {
        const double t = M_PI * i / 40 * 0.6, ph = 2 * M_PI * j / 60;   // a cap, not the whole sphere
        const Vec3 d{std::sin(t) * std::cos(ph), std::sin(t) * std::sin(ph), std::cos(t)};
        push(c, centre + d * R, d, amp, noise);
    }
    return c;
}
Cloud cylinder(double amp, Vec3 base, double R, double sweep)
{
    Noise noise; Cloud c; const auto f = tilt(base);
    for (int i = 0; i < 40; ++i) for (int j = 0; j < 60; ++j) {
        const double ph = sweep * j / 59;
        const Vec3 d = f.eu * std::cos(ph) + f.ev * std::sin(ph);
        push(c, f.origin + f.n * (i * 1.5) + d * R, d, amp, noise);
    }
    return c;
}
// rho = k (s - s0) about apex + s0 ... points for s in [s1, s2].
Cloud cone(double amp, Vec3 apex, double k, double s1, double s2)
{
    Noise noise; Cloud c; const auto f = tilt(apex);
    for (int i = 0; i < 40; ++i) for (int j = 0; j < 60; ++j) {
        const double s = s1 + (s2 - s1) * i / 39, ph = 2 * M_PI * j / 60;
        const Vec3 d = f.eu * std::cos(ph) + f.ev * std::sin(ph);
        push(c, f.origin + f.n * s + d * (k * s), d - f.n * k, amp, noise);
    }
    return c;
}
Cloud torus(double amp, Vec3 centre, double R, double r)
{
    Noise noise; Cloud c; const auto f = tilt(centre);
    for (int i = 0; i < 50; ++i) for (int j = 0; j < 36; ++j) {
        const double ph = 2 * M_PI * i / 50, th = 2 * M_PI * j / 36;
        const Vec3 d = f.eu * std::cos(ph) + f.ev * std::sin(ph), n = d * std::cos(th) + f.n * std::sin(th);
        push(c, f.origin + d * R + n * r, n, amp, noise);
    }
    return c;
}
bool near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }
bool parallel(Vec3 a, Vec3 b, double tol) { return norm(cross(unit(a), unit(b))) <= tol; }
double lineDistance(Vec3 p, Vec3 c, Vec3 a) { const Vec3 d = p - c; return norm(d - a * dot(d, a)); }
QString num(double x) { return QString::number(x, 'g', 3); }
}

UNIT_SUITE(cadFitPrimitives)
{
    for (const double amp : {0.0, 0.01}) {
        const double tol = amp == 0 ? 1e-6 : 1e-3;
        const QString tag = amp == 0 ? " (exact)" : " (0.01 mm noise)";
        {
            const auto c = plane(amp);
            const auto f = Cad::fitPlane(c.p);
            u.check(f.ok && f.surface.type == SurfaceType::Plane, "plane fits" + tag);
            u.check(parallel(f.surface.axis, A, tol), "plane normal" + tag);
            u.check(near(dot(f.surface.point - Vec3{5, -3, 2}, A), 0, tol), "plane offset" + tag);
        }
        {
            const Vec3 centre{12, -4, 7};
            const auto c = sphere(amp, centre, 25);
            const auto f = Cad::fitSphere(c.p);
            u.check(f.ok && f.surface.type == SurfaceType::Sphere, "sphere fits" + tag);
            u.check(near(f.surface.radius, 25, tol) && norm(f.surface.point - centre) <= tol,
                    "sphere centre and radius" + tag + ": " + num(f.surface.radius - 25) + " " + num(norm(f.surface.point - centre)));
        }
        {
            const Vec3 base{-6, 2, 1};
            const auto c = cylinder(amp, base, 18, 2 * M_PI);
            const auto f = Cad::fitCylinder(c.p, c.n);
            u.check(f.ok && f.surface.type == SurfaceType::Cylinder, "cylinder fits" + tag);
            u.check(near(f.surface.radius, 18, tol), "cylinder radius" + tag + ": " + num(f.surface.radius - 18));
            u.check(parallel(f.surface.axis, A, tol) && lineDistance(base, f.surface.point, f.surface.axis) <= tol, "cylinder axis" + tag);
            const auto half = cylinder(amp, base, 18, M_PI * 0.6);
            const auto h = Cad::fitCylinder(half.p, half.n);
            u.check(h.ok && near(h.surface.radius, 18, 2 * tol), "partial cylinder (108 degrees)" + tag + ": " + num(h.surface.radius - 18));
        }
        {
            const Vec3 apex{3, 3, -2};
            const auto c = cone(amp, apex, 0.5, 10, 40);
            const auto f = Cad::fitCone(c.p, c.n);
            u.check(f.ok && f.surface.type == SurfaceType::Cone, "cone fits" + tag);
            const Vec3 found = f.surface.point + f.surface.axis * f.surface.s0;
            u.check(near(f.surface.k, 0.5, tol) && norm(found - apex) <= 10 * tol,
                    "cone slope and apex" + tag + ": " + num(f.surface.k - 0.5) + " " + num(norm(found - apex)));
            u.check(parallel(f.surface.axis, A, tol) && dot(f.surface.axis, A) > 0, "cone axis points to the opening" + tag);
        }
        {
            const Vec3 centre{-2, 8, 4};
            const auto c = torus(amp, centre, 30, 8);
            const auto f = Cad::fitTorus(c.p, c.n);
            u.check(f.ok && f.surface.type == SurfaceType::Torus, "torus fits" + tag);
            u.check(near(f.surface.radius, 30, tol) && near(f.surface.minor, 8, tol), "torus radii" + tag + ": " + num(f.surface.radius - 30) + " " + num(f.surface.minor - 8));
            u.check(norm(f.surface.point - centre) <= tol && parallel(f.surface.axis, A, tol), "torus centre and axis" + tag);
        }
    }
}

UNIT_SUITE(cadFitBest)
{
    const auto p = plane(0.0);
    const auto bp = Cad::fitBest(p.p, p.n, 0.05);
    u.check(bp.ok && bp.surface.type == SurfaceType::Plane, "plane chosen for planar points");
    // A huge-radius cylinder patch is a plane within tolerance.
    const auto big = cylinder(0, {0, 0, 0}, 1e6, 3e-5);
    const auto bc = Cad::fitBest(big.p, big.n, 0.05);
    u.check(bc.ok && bc.surface.type == SurfaceType::Plane, "plane chosen over a huge-radius cylinder");
    // A cone with k = 1e-6 and radius 18: apex 18 km away along the axis.
    const auto nearCyl = cone(0, Vec3{0, 0, 0} - A * 18e6, 1e-6, 18e6, 18e6 + 40);
    const auto bk = Cad::fitBest(nearCyl.p, nearCyl.n, 0.05);
    u.check(bk.ok && bk.surface.type == SurfaceType::Cylinder, "cylinder chosen over a cone with k near 0");
    const auto cyl = cylinder(0.01, {1, 2, 3}, 18, 2 * M_PI);
    u.check(Cad::fitBest(cyl.p, cyl.n, 0.05).surface.type == SurfaceType::Cylinder, "cylinder chosen for noisy cylinder points");
    const auto co = cone(0.01, {1, 2, 3}, 0.5, 10, 40);
    u.check(Cad::fitBest(co.p, co.n, 0.05).surface.type == SurfaceType::Cone, "cone chosen for noisy cone points");
    const auto to = torus(0.01, {1, 2, 3}, 30, 8);
    u.check(Cad::fitBest(to.p, to.n, 0.05).surface.type == SurfaceType::Torus, "torus chosen for noisy torus points");
    const auto sp = sphere(0.01, {1, 2, 3}, 25);
    u.check(Cad::fitBest(sp.p, sp.n, 0.05).surface.type == SurfaceType::Sphere, "sphere chosen for noisy sphere points");
    // Nothing fits a wavy sheet.
    Cloud wave;
    for (int i = 0; i < 30; ++i) for (int j = 0; j < 30; ++j) {
        const double x = i, y = j, z = 3 * std::sin(x / 3) * std::cos(y / 4);
        wave.p << Vec3{x, y, z};
        wave.n << unit({-std::cos(x / 3) * std::cos(y / 4), 0.75 * std::sin(x / 3) * std::sin(y / 4), 1});
    }
    const auto bw = Cad::fitBest(wave.p, wave.n, 0.05);
    u.check(!bw.ok && bw.surface.type == SurfaceType::Freeform && bw.rms > 0.05, "a wavy sheet is freeform: rms " + num(bw.rms));
}

UNIT_SUITE(cadFitDegenerate)
{
    QVector<Vec3> line, n;
    for (int i = 0; i < 20; ++i) { line << Vec3{double(i), 2.0 * i, 0}; n << Vec3{0, 0, 1}; }
    u.check(!Cad::fitPlane(line).ok, "collinear points: no plane");
    u.check(!Cad::fitSphere(line).ok, "collinear points: no sphere");
    u.check(!Cad::fitPlane({{0, 0, 0}, {1, 0, 0}}).ok, "two points: no plane");
    const auto flat = plane(0.0);
    u.check(!Cad::fitSphere(flat.p).ok, "coplanar points: no sphere");
    u.check(!Cad::fitCylinder(flat.p, flat.n).ok, "parallel normals: no cylinder");
    u.check(!Cad::fitCone(flat.p, flat.n).ok, "parallel normals: no cone");
    u.check(!Cad::fitTorus(flat.p, flat.n).ok, "parallel normals: no torus");
    const auto cyl = cylinder(0, {0, 0, 0}, 5, 2 * M_PI);
    u.check(!Cad::fitCone(cyl.p, cyl.n).ok, "an exact cylinder has no cone apex");
    QVector<Vec3> bad = flat.p;
    bad[3].x = std::nan("");
    u.check(!Cad::fitPlane(bad).ok && !Cad::fitCylinder(bad, flat.n).ok, "a NaN point refuses");
    u.check(!Cad::fitCylinder(cyl.p, cyl.n.mid(1)).ok, "mismatched normals refuse");
}
