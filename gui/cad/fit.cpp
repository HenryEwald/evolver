#include "fit.h"
#include "../fluid/vecmath.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>

namespace Cad {
using Fluid::Vec3;
using Fluid::SurfaceType;
namespace {
using Matrix = std::vector<std::vector<double>>;

Matrix zeros(int n) { return Matrix(n, std::vector<double>(n, 0.0)); }

// Cyclic Jacobi rotations: eigenvalues ascending, eigenvectors as columns of v.
void eigen(Matrix a, std::vector<double> &values, Matrix &v)
{
    const int n = int(a.size());
    v = zeros(n);
    for (int i = 0; i < n; ++i)
        v[i][i] = 1;
    for (int sweep = 0; sweep < 100; ++sweep) {
        double off = 0, scale = 0;
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j)
                (i == j ? scale : off) += a[i][j] * a[i][j];
        if (off <= 1e-30 * scale || off == 0)
            break;
        for (int p = 0; p < n - 1; ++p)
            for (int q = p + 1; q < n; ++q) {
                if (a[p][q] == 0)
                    continue;
                const double theta = (a[q][q] - a[p][p]) / (2 * a[p][q]);
                const double t = (theta >= 0 ? 1 : -1) / (std::fabs(theta) + std::sqrt(theta * theta + 1));
                const double c = 1 / std::sqrt(t * t + 1), s = t * c;
                for (int k = 0; k < n; ++k) {
                    const double akp = a[k][p], akq = a[k][q];
                    a[k][p] = c * akp - s * akq;
                    a[k][q] = s * akp + c * akq;
                }
                for (int k = 0; k < n; ++k) {
                    const double apk = a[p][k], aqk = a[q][k];
                    a[p][k] = c * apk - s * aqk;
                    a[q][k] = s * apk + c * aqk;
                }
                for (int k = 0; k < n; ++k) {
                    const double vkp = v[k][p], vkq = v[k][q];
                    v[k][p] = c * vkp - s * vkq;
                    v[k][q] = s * vkp + c * vkq;
                }
            }
    }
    std::vector<int> order(n);
    for (int i = 0; i < n; ++i)
        order[i] = i;
    std::sort(order.begin(), order.end(), [&](int x, int y) { return a[x][x] < a[y][y]; });
    values.assign(n, 0);
    Matrix sorted = zeros(n);
    for (int j = 0; j < n; ++j) {
        values[j] = a[order[j]][order[j]];
        for (int i = 0; i < n; ++i)
            sorted[i][j] = v[i][order[j]];
    }
    v = sorted;
}

Vec3 column(const Matrix &v, int j) { return {v[0][j], v[1][j], v[2][j]}; }

// Gaussian elimination with partial pivoting; false when singular.
bool solve(Matrix a, std::vector<double> b, std::vector<double> &x)
{
    const int n = int(b.size());
    double big = 0;
    for (const auto &row : a)
        for (double e : row)
            big = std::max(big, std::fabs(e));
    if (!(big > 0) || !std::isfinite(big))
        return false;
    for (int c = 0; c < n; ++c) {
        int pivot = c;
        for (int r = c + 1; r < n; ++r)
            if (std::fabs(a[r][c]) > std::fabs(a[pivot][c]))
                pivot = r;
        if (std::fabs(a[pivot][c]) <= 1e-14 * big)
            return false;
        std::swap(a[pivot], a[c]);
        std::swap(b[pivot], b[c]);
        for (int r = c + 1; r < n; ++r) {
            const double f = a[r][c] / a[c][c];
            for (int k = c; k < n; ++k)
                a[r][k] -= f * a[c][k];
            b[r] -= f * b[c];
        }
    }
    x.assign(n, 0);
    for (int r = n - 1; r >= 0; --r) {
        double s = b[r];
        for (int k = r + 1; k < n; ++k)
            s -= a[r][k] * x[k];
        x[r] = s / a[r][r];
    }
    return true;
}

using Residuals = std::function<void(const std::vector<double> &, std::vector<double> &)>;

double cost(const std::vector<double> &r)
{
    double s = 0;
    for (double e : r)
        s += e * e;
    return s;
}

// Gauss-Newton with a central-difference Jacobian (steps from scales) and
// step halving; at most 50 iterations. False when the start is not finite.
bool gaussNewton(std::vector<double> &x, const std::vector<double> &scales, int m, const Residuals &f)
{
    const int n = int(x.size());
    std::vector<double> r(m), rp(m), rm(m), trial;
    f(x, r);
    double c = cost(r);
    if (!std::isfinite(c))
        return false;
    for (int iteration = 0; iteration < 50; ++iteration) {
        Matrix jt(n, std::vector<double>(m));
        for (int j = 0; j < n; ++j) {
            const double h = 1e-6 * scales[j];
            auto xp = x, xm = x;
            xp[j] += h;
            xm[j] -= h;
            f(xp, rp);
            f(xm, rm);
            for (int i = 0; i < m; ++i)
                jt[j][i] = (rp[i] - rm[i]) / (2 * h);
        }
        Matrix a = zeros(n);
        std::vector<double> g(n, 0);
        for (int j = 0; j < n; ++j) {
            for (int k = j; k < n; ++k) {
                double s = 0;
                for (int i = 0; i < m; ++i)
                    s += jt[j][i] * jt[k][i];
                a[j][k] = a[k][j] = s;
            }
            for (int i = 0; i < m; ++i)
                g[j] -= jt[j][i] * r[i];
        }
        for (int j = 0; j < n; ++j)
            a[j][j] *= 1 + 1e-12;
        std::vector<double> step;
        if (!solve(a, g, step))
            return true;
        double t = 1;
        bool improved = false;
        for (int halving = 0; halving < 40; ++halving, t *= 0.5) {
            trial = x;
            for (int j = 0; j < n; ++j)
                trial[j] += t * step[j];
            f(trial, rp);
            const double ct = cost(rp);
            if (std::isfinite(ct) && ct < c) {
                improved = true;
                const double gain = c - ct;
                x = trial;
                r = rp;
                c = ct;
                if (gain <= 1e-15 * ct)
                    return true;
                break;
            }
        }
        if (!improved)
            return true;
        double size = 0;
        for (int j = 0; j < n; ++j)
            size = std::max(size, std::fabs(t * step[j]) / scales[j]);
        if (size < 1e-13)
            return true;
    }
    return true;
}

struct Frame { Vec3 c, a, e1, e2; };
Frame axisFrame(Vec3 c, Vec3 a)
{
    const auto f = Fluid::frame(c, a);
    return {c, f.n, f.eu, f.ev};
}

Vec3 centroid(const QVector<Vec3> &p)
{
    Vec3 g;
    for (const auto &q : p)
        g = g + q;
    return p.isEmpty() ? g : g * (1.0 / p.size());
}

double extent(const QVector<Vec3> &p, Vec3 g)
{
    double r = 0;
    for (const auto &q : p)
        r = std::max(r, Fluid::norm(q - g));
    return r;
}

bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

bool finitePoints(const QVector<Vec3> &p)
{
    for (const auto &q : p)
        if (!finite(q))
            return false;
    return true;
}

Matrix covariance(const QVector<Vec3> &v, Vec3 mean)
{
    Matrix m = zeros(3);
    for (const auto &q : v) {
        const double d[3] = {q.x - mean.x, q.y - mean.y, q.z - mean.z};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                m[i][j] += d[i] * d[j];
    }
    return m;
}

void score(FitResult &out, const std::vector<double> &r)
{
    double s = 0, big = 0;
    for (double e : r) {
        s += e * e;
        big = std::max(big, std::fabs(e));
    }
    out.rms = r.empty() ? 0 : std::sqrt(s / r.size());
    out.maxError = big;
    out.ok = out.ok && std::isfinite(out.rms);
}

// The point closest (least squares) to the lines p_i + t n_i, all projected
// on the plane through c perpendicular to a; the axis of a surface of
// revolution meets every normal line. False when the lines are parallel.
bool axisPoint(const QVector<Vec3> &p, const QVector<Vec3> &n, const Frame &f, Vec3 &out)
{
    Matrix a = zeros(2);
    std::vector<double> b(2, 0);
    for (int i = 0; i < p.size(); ++i) {
        const Vec3 d = p[i] - f.c;
        const double px = Fluid::dot(d, f.e1), py = Fluid::dot(d, f.e2);
        double nx = Fluid::dot(n[i], f.e1), ny = Fluid::dot(n[i], f.e2);
        const double len = std::hypot(nx, ny);
        if (len < 1e-9)
            continue;
        nx /= len;
        ny /= len;
        const double m[2][2] = {{1 - nx * nx, -nx * ny}, {-nx * ny, 1 - ny * ny}};
        for (int r = 0; r < 2; ++r) {
            a[r][0] += m[r][0];
            a[r][1] += m[r][1];
            b[r] += m[r][0] * px + m[r][1] * py;
        }
    }
    std::vector<double> x;
    if (!solve(a, b, x))
        return false;
    out = f.c + f.e1 * x[0] + f.e2 * x[1];
    return true;
}

bool usable(const QVector<Vec3> &p, const QVector<Vec3> &n, int least)
{
    return p.size() >= least && n.size() == p.size() && finitePoints(p) && finitePoints(n);
}
}

FitResult fitPlane(const QVector<Vec3> &p)
{
    FitResult out;
    if (p.size() < 3 || !finitePoints(p))
        return out;
    const Vec3 g = centroid(p);
    std::vector<double> values;
    Matrix v;
    eigen(covariance(p, g), values, v);
    // Collinear (or coincident) points leave the normal undetermined.
    if (!(values[1] > 1e-20 * std::max(values[2], 1e-300)) || values[2] <= 0)
        return out;
    out.surface.type = SurfaceType::Plane;
    out.surface.point = g;
    out.surface.axis = Fluid::unit(column(v, 0));
    out.ok = true;
    std::vector<double> r;
    for (const auto &q : p)
        r.push_back(Fluid::dot(q - g, out.surface.axis));
    score(out, r);
    return out;
}

FitResult fitSphere(const QVector<Vec3> &p)
{
    FitResult out;
    if (p.size() < 4 || !finitePoints(p))
        return out;
    const Vec3 g = centroid(p);
    const double L = extent(p, g);
    if (!(L > 0))
        return out;
    // Algebraic start: |q|^2 + D x + E y + F z + G = 0 in centred, scaled coordinates.
    Matrix a = zeros(4);
    std::vector<double> b(4, 0);
    for (const auto &q : p) {
        const Vec3 d = (q - g) * (1 / L);
        const double row[4] = {d.x, d.y, d.z, 1};
        const double rhs = -Fluid::dot(d, d);
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j)
                a[i][j] += row[i] * row[j];
            b[i] += row[i] * rhs;
        }
    }
    std::vector<double> s;
    if (!solve(a, b, s))
        return out;
    // Coplanar points make the 4x4 system nearly singular rather than exactly.
    if (fitPlane(p).ok && fitPlane(p).maxError < 1e-9 * L)
        return out;
    const Vec3 c{-s[0] / 2, -s[1] / 2, -s[2] / 2};
    const double r2 = Fluid::dot(c, c) - s[3];
    if (!(r2 > 0))
        return out;
    std::vector<double> x{g.x + L * c.x, g.y + L * c.y, g.z + L * c.z, L * std::sqrt(r2)};
    const int m = p.size();
    const auto f = [&](const std::vector<double> &y, std::vector<double> &r) {
        r.resize(m);
        for (int i = 0; i < m; ++i)
            r[i] = Fluid::norm(p[i] - Vec3{y[0], y[1], y[2]}) - y[3];
    };
    if (!gaussNewton(x, {L, L, L, L}, m, f))
        return out;
    out.surface.type = SurfaceType::Sphere;
    out.surface.point = {x[0], x[1], x[2]};
    out.surface.axis = {0, 0, 1};
    out.surface.radius = std::fabs(x[3]);
    out.ok = finite(out.surface.point) && out.surface.radius > 0 && out.surface.radius < 1e6 * L;
    std::vector<double> r;
    f(x, r);
    score(out, r);
    return out;
}

FitResult fitCylinder(const QVector<Vec3> &p, const QVector<Vec3> &n)
{
    FitResult out;
    if (!usable(p, n, 5))
        return out;
    const Vec3 g = centroid(p);
    const double L = extent(p, g);
    if (!(L > 0))
        return out;
    // Normals are perpendicular to the axis: smallest principal direction of sum n n^T.
    std::vector<double> values;
    Matrix v;
    eigen(covariance(n, {}), values, v);
    if (!(values[1] > 1e-8 * values[2]))
        return out;   // parallel normals: a plane, no axis
    Frame f0 = axisFrame(g, column(v, 0));
    Vec3 c0;
    if (!axisPoint(p, n, f0, c0))
        return out;
    f0 = axisFrame(c0, f0.a);
    double R0 = 0;
    for (const auto &q : p) {
        const Vec3 d = q - c0;
        R0 += Fluid::norm(d - f0.a * Fluid::dot(d, f0.a));
    }
    R0 /= p.size();
    const int m = p.size();
    const auto shape = [&](const std::vector<double> &y, Vec3 &c, Vec3 &a) {
        a = Fluid::unit(f0.a + f0.e1 * y[0] + f0.e2 * y[1]);
        c = f0.c + f0.e1 * y[2] + f0.e2 * y[3];
    };
    const auto f = [&](const std::vector<double> &y, std::vector<double> &r) {
        Vec3 c, a;
        shape(y, c, a);
        r.resize(m);
        for (int i = 0; i < m; ++i) {
            const Vec3 d = p[i] - c;
            r[i] = Fluid::norm(d - a * Fluid::dot(d, a)) - y[4];
        }
    };
    std::vector<double> x{0, 0, 0, 0, R0};
    if (!gaussNewton(x, {1, 1, L, L, L}, m, f))
        return out;
    Vec3 c, a;
    shape(x, c, a);
    out.surface.type = SurfaceType::Cylinder;
    out.surface.axis = a;
    out.surface.point = c + a * Fluid::dot(g - c, a);   // the axis point level with the centroid
    out.surface.radius = std::fabs(x[4]);
    out.ok = finite(c) && finite(a) && out.surface.radius > 0;
    std::vector<double> r;
    f(x, r);
    score(out, r);
    return out;
}

FitResult fitCone(const QVector<Vec3> &p, const QVector<Vec3> &n)
{
    FitResult out;
    if (!usable(p, n, 6))
        return out;
    const Vec3 g = centroid(p);
    const double L = extent(p, g);
    if (!(L > 0))
        return out;
    // Normals make a constant angle with the axis: n - mean(n) is perpendicular to it.
    std::vector<double> values;
    Matrix v;
    eigen(covariance(n, centroid(n)), values, v);
    if (!(values[1] > 1e-8 * values[2]))
        return out;
    Frame f0 = axisFrame(g, column(v, 0));
    Vec3 c0;
    if (!axisPoint(p, n, f0, c0))
        return out;
    f0 = axisFrame(c0, f0.a);
    // rho = k s + b along the axis.
    double ss = 0, sr = 0, s1 = 0, r1 = 0;
    for (const auto &q : p) {
        const Vec3 d = q - c0;
        const double s = Fluid::dot(d, f0.a), rho = Fluid::norm(d - f0.a * s);
        ss += s * s;
        sr += s * rho;
        s1 += s;
        r1 += rho;
    }
    const double N = p.size(), den = N * ss - s1 * s1;
    if (!(std::fabs(den) > 0))
        return out;
    double k = (N * sr - s1 * r1) / den, b = (r1 - k * s1) / N;
    if (!(std::fabs(k) > 1e-9))
        return out;   // a cylinder: no apex
    const int m = p.size();
    const auto shape = [&](const std::vector<double> &y, Vec3 &c, Vec3 &a) {
        a = Fluid::unit(f0.a + f0.e1 * y[0] + f0.e2 * y[1]);
        c = f0.c + f0.e1 * y[2] + f0.e2 * y[3];
    };
    const auto f = [&](const std::vector<double> &y, std::vector<double> &r) {
        Vec3 c, a;
        shape(y, c, a);
        r.resize(m);
        const double kk = y[4], h = std::sqrt(1 + kk * kk);
        for (int i = 0; i < m; ++i) {
            const Vec3 d = p[i] - c;
            const double s = Fluid::dot(d, a), rho = Fluid::norm(d - a * s);
            r[i] = (rho - kk * (s - y[5])) / h;
        }
    };
    std::vector<double> x{0, 0, 0, 0, k, -b / k};
    if (!gaussNewton(x, {1, 1, L, L, 1, L}, m, f))
        return out;
    Vec3 c, a;
    shape(x, c, a);
    k = x[4];
    double s0 = x[5];
    if (k < 0) {   // the same cone with the axis reversed, so k > 0
        a = a * -1;
        k = -k;
        s0 = -s0;
    }
    out.surface.type = SurfaceType::Cone;
    out.surface.axis = a;
    // The axis point level with the centroid; s0 shifts by the same amount.
    out.surface.point = c + a * Fluid::dot(g - c, a);
    s0 -= Fluid::dot(g - c, a);
    out.surface.k = k;
    out.surface.s0 = s0;
    out.ok = finite(c) && finite(a) && std::isfinite(k) && std::isfinite(s0) && k > 1e-9;
    std::vector<double> r;
    f(x, r);
    score(out, r);
    return out;
}

FitResult fitTorus(const QVector<Vec3> &p, const QVector<Vec3> &n)
{
    FitResult out;
    if (!usable(p, n, 7))
        return out;
    const Vec3 g = centroid(p);
    const double L = extent(p, g);
    if (!(L > 0))
        return out;
    // Every normal line meets the axis: a . (q x n) - n . m = 0 for the
    // axis direction a and moment m = a x c (centred, scaled points q).
    Matrix M = zeros(6);
    for (int i = 0; i < p.size(); ++i) {
        const Vec3 q = (p[i] - g) * (1 / L), mi = Fluid::cross(q, n[i]);
        const double w[6] = {mi.x, mi.y, mi.z, -n[i].x, -n[i].y, -n[i].z};
        for (int r = 0; r < 6; ++r)
            for (int s = 0; s < 6; ++s)
                M[r][s] += w[r] * w[s];
    }
    std::vector<double> values;
    Matrix v;
    eigen(M, values, v);
    if (!(values[1] > 1e-10 * values[5]))
        return out;   // a sphere or a plane: every line through one point
    Vec3 a{v[0][0], v[1][0], v[2][0]}, mo{v[3][0], v[4][0], v[5][0]};
    const double len = Fluid::norm(a);
    if (len < 1e-6)
        return out;
    a = a * (1 / len);
    mo = mo * (1 / len);
    const Vec3 c = g + Fluid::cross(mo, a) * L;
    // Generating circle in the (s, rho) half-plane: s^2 + rho^2 + A s + B rho + C = 0.
    Matrix A = zeros(3);
    std::vector<double> b(3, 0);
    for (const auto &q : p) {
        const Vec3 d = (q - c) * (1 / L);
        const double s = Fluid::dot(d, a), rho = Fluid::norm(d - a * s);
        const double row[3] = {s, rho, 1};
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j)
                A[i][j] += row[i] * row[j];
            b[i] -= row[i] * (s * s + rho * rho);
        }
    }
    std::vector<double> circle;
    if (!solve(A, b, circle))
        return out;
    const double sc = -circle[0] / 2, R0 = -circle[1] / 2, r2 = sc * sc + R0 * R0 - circle[2];
    if (!(r2 > 0) || !(R0 > 0))
        return out;
    Frame f0 = axisFrame(c + a * (sc * L), a);
    const int m = p.size();
    const auto shape = [&](const std::vector<double> &y, Vec3 &cc, Vec3 &aa) {
        aa = Fluid::unit(f0.a + f0.e1 * y[0] + f0.e2 * y[1]);
        cc = f0.c + f0.e1 * y[2] + f0.e2 * y[3] + f0.a * y[4];
    };
    const auto f = [&](const std::vector<double> &y, std::vector<double> &r) {
        Vec3 cc, aa;
        shape(y, cc, aa);
        r.resize(m);
        for (int i = 0; i < m; ++i) {
            const Vec3 d = p[i] - cc;
            const double s = Fluid::dot(d, aa), rho = Fluid::norm(d - aa * s);
            r[i] = std::hypot(rho - y[5], s) - y[6];
        }
    };
    std::vector<double> x{0, 0, 0, 0, 0, R0 * L, std::sqrt(r2) * L};
    if (!gaussNewton(x, {1, 1, L, L, L, L, L}, m, f))
        return out;
    Vec3 cc, aa;
    shape(x, cc, aa);
    out.surface.type = SurfaceType::Torus;
    out.surface.point = cc;
    out.surface.axis = aa;
    out.surface.radius = x[5];
    out.surface.minor = std::fabs(x[6]);
    out.ok = finite(cc) && finite(aa) && x[5] > 0 && out.surface.minor > 0;
    std::vector<double> r;
    f(x, r);
    score(out, r);
    return out;
}

FitResult fitBest(const QVector<Vec3> &p, const QVector<Vec3> &n, double tolerance)
{
    FitResult best;
    best.surface.type = SurfaceType::Freeform;
    best.rms = std::numeric_limits<double>::infinity();
    const std::function<FitResult()> fits[] = {
        [&] { return fitPlane(p); }, [&] { return fitSphere(p); }, [&] { return fitCylinder(p, n); },
        [&] { return fitCone(p, n); }, [&] { return fitTorus(p, n); }};
    for (const auto &fit : fits) {
        const auto r = fit();
        if (!r.ok)
            continue;
        if (r.rms <= tolerance)
            return r;
        if (r.rms < best.rms) {
            best.rms = r.rms;
            best.maxError = r.maxError;
        }
    }
    if (!std::isfinite(best.rms))
        best.rms = 0;
    best.ok = false;
    return best;
}
}
