#include "lensseed.h"
#include "constraintrole.h"
#include "evaluator.h"
#include "generator.h"
#include "junctionchecks.h"
#include "units.h"
#include "vecmath.h"
#include <algorithm>
#include <array>
namespace Fluid {
namespace {
constexpr int Steps = 2000;          // RK4 steps per meridian
constexpr double AxisStart = 1e-6;   // series start off the axis, as lens_drop_ref.py
struct Side { double p, b; };        // pressure p - b z; the ambient is {0, 0}
using State = std::array<double, 6>; // r, z, phi, area, volume, gravity moment
State rhs(const State &y, Side left, Side right, double sigma)
{
    const double r = y[0], z = y[1], phi = y[2];
    const double dp = (left.p - left.b * z) - (right.p - right.b * z);
    const double azimuthal = r > 1e-9 ? std::sin(phi) / r : dp / (2 * sigma);
    return {std::cos(phi), std::sin(phi), dp / sigma - azimuthal, 2 * M_PI * r, M_PI * r * r * std::sin(phi), M_PI * r * r * z * std::sin(phi)};
}
// Shoots one meridian; from the axis when r0 == 0.
State shoot(double r0, double z0, double phi0, double length, Side left, Side right, double sigma, LensCurve *curve)
{
    State y{r0, z0, phi0, 0, 0, 0};
    double s0 = 0;
    if (r0 == 0) {
        const double k0 = ((left.p - left.b * z0) - (right.p - right.b * z0)) / (2 * sigma);
        const double e = AxisStart;
        y = {e, z0 + k0 * e * e / 2, k0 * e, M_PI * e * e, 0, 0};
        s0 = e;
    }
    const double h = (length - s0) / Steps;
    if (curve) {
        curve->r = {r0 == 0 ? 0.0 : y[0]}; curve->z = {r0 == 0 ? z0 : y[1]}; curve->phi = {r0 == 0 ? 0.0 : y[2]};
        curve->length = length;
    }
    auto add = [](const State &a, const State &k, double f) { State o; for (int i = 0; i < 6; ++i) o[i] = a[i] + f * k[i]; return o; };
    for (int k = 0; k < Steps; ++k) {
        const auto k1 = rhs(y, left, right, sigma), k2 = rhs(add(y, k1, h / 2), left, right, sigma);
        const auto k3 = rhs(add(y, k2, h / 2), left, right, sigma), k4 = rhs(add(y, k3, h), left, right, sigma);
        for (int i = 0; i < 6; ++i) y[i] += h / 6 * (k1[i] + 2 * k2[i] + 2 * k3[i] + k4[i]);
        if (curve) { curve->r << y[0]; curve->z << y[1]; curve->phi << y[2]; }
    }
    return y;
}
struct Shot { State wa, wo, oa; };
Shot shots(const LensProblem &p, const std::array<double, 8> &x, LensSolution *keep = nullptr)
{
    const Side lower{x[0], p.bLower}, upper{x[1], p.bUpper}, ambient{0, 0};
    return {shoot(x[2], 0, M_PI - p.theta, x[5], lower, ambient, p.sWA, keep ? &keep->wa : nullptr),
            shoot(0, x[3], 0, x[6], upper, lower, p.sWO, keep ? &keep->wo : nullptr),
            shoot(0, x[4], 0, x[7], ambient, upper, p.sOA, keep ? &keep->oa : nullptr)};
}
std::array<double, 8> residual(const LensProblem &p, const std::array<double, 8> &x)
{
    for (int i : {2, 5, 6, 7}) if (!(x[i] > 0)) return {10, 10, 10, 10, 10, 10, 10, 10};
    const auto s = shots(p, x);
    if (!std::isfinite(s.wa[0] + s.wo[0] + s.oa[0])) return {10, 10, 10, 10, 10, 10, 10, 10};
    const double fx = p.sWA * std::cos(s.wa[2]) + p.sWO * std::cos(s.wo[2]) + p.sOA * std::cos(s.oa[2]);
    const double fy = p.sWA * std::sin(s.wa[2]) + p.sWO * std::sin(s.wo[2]) + p.sOA * std::sin(s.oa[2]);
    return {s.wa[0] - s.wo[0], s.wa[1] - s.wo[1], s.oa[0] - s.wo[0], s.oa[1] - s.wo[1], fx, fy,
            s.wa[4] - s.wo[4] - p.vLower, s.wo[4] - s.oa[4] - p.vUpper};
}
double maxAbs(const std::array<double, 8> &f) { double m = 0; for (double v : f) m = std::max(m, std::fabs(v)); return std::isfinite(m) ? m : INFINITY; }
bool solveLinear(std::array<std::array<double, 8>, 8> a, std::array<double, 8> b, std::array<double, 8> &x)
{
    for (int c = 0; c < 8; ++c) {
        int pivot = c;
        for (int r = c + 1; r < 8; ++r) if (std::fabs(a[r][c]) > std::fabs(a[pivot][c])) pivot = r;
        if (!(std::fabs(a[pivot][c]) > 0)) return false;
        std::swap(a[c], a[pivot]); std::swap(b[c], b[pivot]);
        for (int r = c + 1; r < 8; ++r) {
            const double f = a[r][c] / a[c][c];
            for (int k = c; k < 8; ++k) a[r][k] -= f * a[c][k];
            b[r] -= f * b[c];
        }
    }
    for (int r = 7; r >= 0; --r) {
        double v = b[r];
        for (int k = r + 1; k < 8; ++k) v -= a[r][k] * x[k];
        x[r] = v / a[r][r];
    }
    return true;
}
// Damped Newton with a forward-difference Jacobian.
bool newton(const LensProblem &p, std::array<double, 8> &x, int *iterations)
{
    auto f = residual(p, x);
    for (int it = 0; it < 60; ++it) {
        *iterations = it;
        if (maxAbs(f) < 1e-12) return true;
        std::array<std::array<double, 8>, 8> jacobian{};
        for (int j = 0; j < 8; ++j) {
            auto y = x;
            const double h = 1e-7 * std::max(1.0, std::fabs(x[j]));
            y[j] += h;
            const auto g = residual(p, y);
            for (int i = 0; i < 8; ++i) jacobian[i][j] = (g[i] - f[i]) / h;
        }
        std::array<double, 8> step{}, minus;
        for (int i = 0; i < 8; ++i) minus[i] = -f[i];
        if (!solveLinear(jacobian, minus, step)) return false;
        double lambda = 1;
        bool better = false;
        for (int k = 0; k < 30 && !better; ++k, lambda /= 2) {
            auto y = x;
            for (int i = 0; i < 8; ++i) y[i] += lambda * step[i];
            const auto g = residual(p, y);
            if (maxAbs(g) < maxAbs(f)) { x = y; f = g; better = true; }
        }
        if (!better) return maxAbs(f) < 1e-10;
    }
    return maxAbs(f) < 1e-10;
}
// Starting guesses: a zero-gravity spherical cap holding both volumes, with
// the upper liquid as its top cap; then the reference script's guess scaled
// by the total volume; then the cap guess with its pressures rescaled.
QVector<std::array<double, 8>> guesses(const LensProblem &p)
{
    QVector<std::array<double, 8>> out;
    const double v = p.vLower + p.vUpper, c = std::cos(p.theta);
    const double radius = std::cbrt(3 * v / (M_PI * (2 - 3 * c + c * c * c)));
    const double height = radius * (1 - c), centre = -radius * c, floorR = radius * std::sin(p.theta);
    double lo = 0, hi = std::min(height, 2 * radius);
    for (int k = 0; k < 200; ++k) { const double t = (lo + hi) / 2; (M_PI * t * t * (3 * radius - t) / 3 < p.vUpper ? lo : hi) = t; }
    const double cap = (lo + hi) / 2, interface = height - cap;
    const double ring = std::sqrt(std::max(1e-12, radius * radius - (interface - centre) * (interface - centre)));
    const double floorAngle = std::atan2(floorR, -centre), ringAngle = std::atan2(ring, interface - centre);
    const double pressure = 2 / radius;
    const std::array<double, 8> sphere{pressure * p.sWA + p.bLower * height / 2, pressure * p.sOA + p.bUpper * height / 2, floorR, interface, height,
                                       std::max(1e-3 * radius, radius * (floorAngle - ringAngle)), 1.05 * ring, std::max(1e-3 * radius, radius * ringAngle)};
    out << sphere;
    const double scale = std::cbrt(v / 0.69653117833876622);
    out << std::array<double, 8>{1.2 / scale, 1.0 / scale, 0.75 * scale, 0.35 * scale, 0.55 * scale, 0.5 * scale, 0.6 * scale, 0.8 * scale};
    for (double f : {0.7, 1.4}) { auto g = sphere; g[0] *= f; g[1] *= f; out << g; }
    return out;
}
double hermite(const QVector<double> &x, const QVector<double> &phi, bool radial, double s, double length)
{
    const int n = x.size() - 1;
    if (n < 1) return x.value(0);
    const double h = length / n;
    // The first interval of an axis meridian starts at the series point; the
    // grid is uniform from there, which the Hermite form ignores at 1e-6.
    double u = std::clamp(s / h, 0.0, double(n));
    const int k = std::min(n - 1, int(u));
    const double t = u - k;
    const double d0 = (radial ? std::cos(phi[k]) : std::sin(phi[k])) * h, d1 = (radial ? std::cos(phi[k + 1]) : std::sin(phi[k + 1])) * h;
    const double t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * x[k] + (t3 - 2 * t2 + t) * d0 + (-2 * t3 + 3 * t2) * x[k + 1] + (t3 - t2) * d1;
}
}
double LensCurve::rAt(double s) const { return hermite(r, phi, true, s, length); }
double LensCurve::zAt(double s) const { return hermite(z, phi, false, s, length); }

LensSolution solveLens(const LensProblem &p)
{
    LensSolution out;
    if (!(p.sWA > 0 && p.sWO > 0 && p.sOA > 0 && p.vLower > 0 && p.vUpper > 0 && p.theta > 0 && p.theta < M_PI && p.bLower >= 0 && p.bUpper >= 0)) {
        out.why = "lens inputs out of range";
        return out;
    }
    const auto starts = guesses(p);
    std::array<double, 8> x{};
    bool converged = false;
    for (int k = 0; k < starts.size() && !converged; ++k) {
        x = starts[k];
        converged = newton(p, x, &out.iterations);
        if (converged) out.start = k;
    }
    out.residual = maxAbs(residual(p, x));
    if (!converged) { out.why = QString("no lens root (residual %1)").arg(out.residual, 0, 'g', 3); return out; }
    const auto s = shots(p, x, &out);
    out.pLower = x[0]; out.pUpper = x[1]; out.floorR = x[2]; out.apexWO = x[3]; out.apexOA = x[4];
    out.ringR = s.wo[0]; out.ringZ = s.wo[1];
    // Interior angles between the ring tangents that point back along each curve.
    auto between = [](double a, double b) { return std::acos(std::clamp(std::cos(a - b), -1.0, 1.0)) * 180 / M_PI; };
    const double ow = s.wa[2] + M_PI, oo = s.wo[2] + M_PI, oa = s.oa[2] + M_PI;
    out.angle[0] = between(ow, oo); out.angle[1] = between(oo, oa); out.angle[2] = between(oa, ow);
    out.energy = p.sWA * s.wa[3] + p.sOA * s.oa[3] + p.sWO * s.wo[3] - p.sWA * std::cos(p.theta) * M_PI * x[2] * x[2]
                 + p.bLower * (s.wa[5] - s.wo[5]) + p.bUpper * (s.wo[5] - s.oa[5]);
    // Root checks: positive lengths, both lens interfaces graphs over r with
    // the upper liquid between them, the lower meridian above the floor and
    // off the axis, and no crossing away from the ring.
    auto fail = [&](const QString &why) { out.why = why; return out; };
    if (!(x[2] > 0 && x[5] > 0 && x[6] > 0 && x[7] > 0 && out.ringR > 0)) return fail("lens root has a nonpositive length");
    for (const auto *c : {&out.wo, &out.oa})
        for (int k = 1; k < c->r.size(); ++k) if (!(c->r[k] > c->r[k - 1])) return fail("a lens interface folds back over the axis");
    for (int k = 0; k < out.wa.r.size(); ++k) if (!(out.wa.r[k] > 0) || out.wa.z[k] < -1e-12) return fail("the lower meridian leaves the floor or reaches the axis");
    auto zOn = [](const LensCurve &c, double r) {
        const auto it = std::lower_bound(c.r.cbegin(), c.r.cend(), r);
        const int k = std::clamp(int(it - c.r.cbegin()), 1, int(c.r.size()) - 1);
        const double t = (r - c.r[k - 1]) / (c.r[k] - c.r[k - 1]);
        return c.z[k - 1] + t * (c.z[k] - c.z[k - 1]);
    };
    for (int k = 0; k < out.wo.r.size(); ++k)
        if (out.wo.r[k] < out.ringR * (1 - 1e-3) && !(zOn(out.oa, out.wo.r[k]) > out.wo.z[k])) return fail("the upper liquid has no thickness");
    const double away = 0.05 * out.ringR;
    double closest = INFINITY;
    const LensCurve *curves[3] = {&out.wa, &out.wo, &out.oa};
    for (int a = 0; a < 3; ++a)
        for (int b = a + 1; b < 3; ++b)
            for (int i = 0; i < curves[a]->r.size(); i += 10)
                for (int j = 0; j < curves[b]->r.size(); j += 10) {
                    const double ra = curves[a]->r[i], za = curves[a]->z[i], rb = curves[b]->r[j], zb = curves[b]->z[j];
                    if (std::hypot(ra - out.ringR, za - out.ringZ) <= away || std::hypot(rb - out.ringR, zb - out.ringZ) <= away) continue;
                    closest = std::min(closest, std::hypot(ra - rb, za - zb));
                }
    if (!(closest > 1e-3 * out.ringR)) return fail("lens interfaces touch away from the ring");
    out.ok = true;
    return out;
}

QString applyLensSeed(const FluidDesign &d, GeneratedStudy &study)
{
    if (!study.errors.isEmpty()) return "generation failed";
    if (study.model.bodies.size() != 2) return "not two bodies";
    QVector<const Feature *> bodies;
    for (const auto &f : d.features)
        if (!f.suppressed && (f.role == Role::Liquid || f.role == Role::Gas)) bodies << &f;
    if (bodies.size() != 2) return "not two body features";
    const auto *lower = d.feature(study.bodyFeatures.value("1")), *upper = d.feature(study.bodyFeatures.value("2"));
    if (!lower || !upper || lower->role != Role::Liquid || upper->role != Role::Liquid) return "not two liquids";
    if (lower->kind != FeatureKind::Cylinder || upper->kind != FeatureKind::Cylinder) return "not two cylinders";
    if (!d.acceleration.model.isEmpty() && d.acceleration.model != "uniform" && d.acceleration.model != "off") return "acceleration model";
    Evaluator e(d);
    auto value = [&](const QString &x) { return e.value(x, nullptr).value_or(NAN); };
    auto length = [&](const QString &x) { return e.length(x, nullptr).value_or(NAN); };
    for (const auto *f : {lower, upper})
        if (value(f->rotationDegrees) != 0) return "rotated cylinder";
    const double L0 = study.scales.L0;
    const double radius = length(lower->dims.value("radius")), radiusUpper = length(upper->dims.value("radius"));
    const double hLower = length(lower->dims.value("height")), hUpper = length(upper->dims.value("height"));
    const Vec3 o1{length(lower->origin.x), length(lower->origin.y), length(lower->origin.z)}, o2{length(upper->origin.x), length(upper->origin.y), length(upper->origin.z)};
    const double tolerance = 1e-9 * std::max(radius, 1e-30);
    if (!(radius > 0 && hLower > 0 && hUpper > 0 && L0 > 0)) return "cylinder dimensions";
    if (std::fabs(radius - radiusUpper) > tolerance || std::fabs(o1.x - o2.x) > tolerance || std::fabs(o1.y - o2.y) > tolerance || std::fabs(o2.z - (o1.z + hLower)) > tolerance)
        return "cylinders not stacked coaxially";
    // One planar floor contact for the lower liquid, none for the upper.
    if (study.reportWalls.size() != 1) return "not a single wall contact";
    const auto &wall = study.reportWalls[0];
    if (wall.body != "1" || !wall.planar || wall.face.surface.type != SurfaceType::Plane) return "contact is not a planar floor under the lower liquid";
    const Vec3 normal = unit(wall.face.outward);
    if (std::fabs(std::fabs(normal.z) - 1) > 1e-12 || std::fabs(wall.face.surface.point.z - o1.z) > tolerance) return "floor is not horizontal at the lower cylinder's base";
    double thetaDegrees = NAN;
    for (const auto &p : study.model.parameters) if (p.name == wall.theta) thetaDegrees = p.value.toDouble();
    if (!(thetaDegrees > 0 && thetaDegrees < 180)) return "floor contact angle";
    // Gravity along -z or none.
    const bool dimensionless = d.units.system == "dimensionless";
    const double g = !d.gravity.enabled ? 0 : (!dimensionless || d.gravity.bond.isEmpty()) ? value(d.gravity.magnitude) : std::fabs(value(d.gravity.bond));
    const Vec3 direction{value(d.gravity.direction.x), value(d.gravity.direction.y), value(d.gravity.direction.z)};
    if (g > 0 && (std::fabs(direction.x) > 0 || std::fabs(direction.y) > 0 || !(direction.z < 0))) return "gravity is not along -z";
    if (!(g >= 0)) return "gravity";
    const auto *ambient = d.ambient();
    const auto *fl = d.fluid(lower->fluid), *fu = d.fluid(upper->fluid);
    if (!ambient || !fl || !fu) return "fluids";
    const auto junctions = materialJunctions(d);
    const MaterialJunction *junction = nullptr;
    int iLower = -1, iUpper = -1, iAmbient = -1;
    for (const auto &j : junctions) {
        int a = -1, b = -1, c = -1;
        for (int i = 0; i < 3; ++i) { if (j.fluid[i] == lower->fluid) a = i; else if (j.fluid[i] == upper->fluid) b = i; else if (j.fluid[i] == ambient->id) c = i; }
        if (a >= 0 && b >= 0 && c >= 0) { junction = &j; iLower = a; iUpper = b; iAmbient = c; }
    }
    if (!junction || junction->kind != MaterialJunction::Triangle) return "no strict tension triangle";
    const auto units = d.units;
    const double sigma0 = study.scales.sigma0;
    auto tension = [&](double designValue) { return toSI(Quantity::Tension, units.tension, designValue) / sigma0; };
    auto density = [&](const FluidSpec *f) { return toSI(Quantity::Density, units.density, value(f->density)); };
    LensProblem p;
    p.sWA = tension(junction->sigma[iUpper]); p.sOA = tension(junction->sigma[iLower]); p.sWO = tension(junction->sigma[iAmbient]);
    const double rhoA = density(ambient);
    p.bLower = (density(fl) - rhoA) * g * L0 * L0 / sigma0;
    p.bUpper = (density(fu) - rhoA) * g * L0 * L0 / sigma0;
    p.theta = thetaDegrees * M_PI / 180;
    const double R = radius / L0, h1 = hLower / L0, h2 = hUpper / L0, z0 = o1.z / L0;
    p.vLower = M_PI * R * R * h1; p.vUpper = M_PI * R * R * h2;
    if (!std::isfinite(p.sWA + p.sOA + p.sWO + p.bLower + p.bUpper)) return "nonfinite lens inputs";
    if (p.bLower < 0 || p.bUpper < 0) return "a liquid lighter than the ambient";
    const auto lens = solveLens(p);
    study.lensSeed.energy = lens.energy; study.lensSeed.floorR = lens.floorR; study.lensSeed.ringR = lens.ringR; study.lensSeed.ringZ = lens.ringZ;
    if (!lens.ok) return lens.why;
    const int order[3] = {iLower, iUpper, iAmbient};
    for (int i = 0; i < 3; ++i)
        if (std::fabs(lens.angle[i] - junction->neumann[order[i]]) > 1e-6) return "lens ring angles disagree with the Neumann angles";
    // Map every seed vertex by its place on the stacked cylinders.
    const double cx = o1.x / L0, cy = o1.y / L0, eps = 1e-9 * R;
    QVector<QVector<QString>> moved;
    for (const auto &v : study.model.vertices) {
        const double x = v.coordinates.value(0).toDouble() - cx, y = v.coordinates.value(1).toDouble() - cy, z = v.coordinates.value(2).toDouble() - z0;
        const double r = std::hypot(x, y);
        double nr, nz;
        if (std::fabs(r - R) <= eps && z >= -eps && z <= h1 + eps) { const double s = std::clamp(z / h1, 0.0, 1.0) * lens.wa.length; nr = lens.wa.rAt(s); nz = std::fabs(z) <= eps ? 0 : lens.wa.zAt(s); }
        else if (std::fabs(z - h1) <= eps && r <= R + eps) { const double s = std::clamp(r / R, 0.0, 1.0) * lens.wo.length; nr = lens.wo.rAt(s); nz = lens.wo.zAt(s); }
        else if (std::fabs(r - R) <= eps && z > h1 && z <= h1 + h2 + eps) { const double s = (1 - (z - h1) / (h2 + R)) * lens.oa.length; nr = lens.oa.rAt(s); nz = lens.oa.zAt(s); }
        else if (std::fabs(z - h1 - h2) <= eps && r <= R + eps) { const double s = std::clamp(r / (h2 + R), 0.0, 1.0) * lens.oa.length; nr = lens.oa.rAt(s); nz = lens.oa.zAt(s); }
        else return "a seed vertex is off the stacked cylinders";
        const double c = r > 0 ? x / r : 1, sn = r > 0 ? y / r : 0;
        const Vec3 q{cx + nr * c, cy + nr * sn, z0 + nz};
        if (!std::isfinite(q.x + q.y + q.z)) return "nonfinite mapped vertex";
        moved << QVector<QString>{QString::number(q.x, 'g', 17), QString::number(q.y, 'g', 17), QString::number(q.z, 'g', 17)};
    }
    // The lens is wider than the seed: keep it clear of every other wall face.
    QStringList errors;
    auto walls = d;
    walls.features.removeIf([](const Feature &f) { return f.role != Role::Wall; });
    const auto solids = evaluate(walls, &errors);
    if (!errors.isEmpty()) return "walls";
    double h = length(d.mesh.targetLength);
    if (!(h > 0)) h = radius;
    // Faces the stacked seed already comes within 2h of (the floor, a thin
    // tank's outer bottom) are the generator's own business; any other face
    // the lens would reach keeps the existing seed.
    for (const auto &solid : solids)
        for (const auto &face : solid.faces) {
            bool before = false;
            for (const auto &v : study.model.vertices)
                before |= onConstraintFace(Vec3{v.coordinates.value(0).toDouble() * L0, v.coordinates.value(1).toDouble() * L0, v.coordinates.value(2).toDouble() * L0}, face, 2 * h);
            if (before) continue;
            for (const auto &m : moved)
                if (onConstraintFace(Vec3{m[0].toDouble() * L0, m[1].toDouble() * L0, m[2].toDouble() * L0}, face, 2 * h)) return "the lens would reach another wall";
        }
    for (int k = 0; k < study.model.vertices.size(); ++k) study.model.vertices[k].coordinates = moved[k];
    study.lensSeed.applied = true;
    return {};
}
}
