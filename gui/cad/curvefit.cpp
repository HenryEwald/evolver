#include "curvefit.h"
#include "../authoring/generatedauthorids.h"
#include <QHash>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Cad {
using Fluid::ConstraintKind;
using Fluid::EntityKind;
namespace {
constexpr double MaxEdgeDegrees = 40;
double cross2(QPointF a, QPointF b) { return a.x() * b.y() - a.y() * b.x(); }
double dot2(QPointF a, QPointF b) { return a.x() * b.x() + a.y() * b.y(); }
double len(QPointF a) { return std::hypot(a.x(), a.y()); }

struct Circle { QPointF c; double r = 0; bool ok = false; };
// Algebraic (Kasa) fit about the mean, then Gauss-Newton on the geometric distance.
Circle fitCircle(const QVector<QPointF> &p, int i, int j)
{
    const int n = j - i + 1;
    QPointF mean;
    for (int k = i; k <= j; ++k)
        mean += p[k];
    mean /= n;
    double sxx = 0, sxy = 0, syy = 0, sxz = 0, syz = 0, sz = 0;
    for (int k = i; k <= j; ++k) {
        const double x = p[k].x() - mean.x(), y = p[k].y() - mean.y(), z = x * x + y * y;
        sxx += x * x; sxy += x * y; syy += y * y; sxz += x * z; syz += y * z; sz += z;
    }
    // Centre (a, b) of x^2 + y^2 - 2 a x - 2 b y + c = 0 with mean-free data.
    const double det = 4 * (sxx * syy - sxy * sxy);
    if (!(std::fabs(det) > 1e-300))
        return {};
    Circle out;
    double a = 2 * (sxz * syy - syz * sxy) / det, b = 2 * (syz * sxx - sxz * sxy) / det;
    double r = std::sqrt(a * a + b * b + sz / n);
    for (int it = 0; it < 20; ++it) {
        // Normal equations of d_k = |p_k - c| - r in (a, b, r).
        double JtJ[3][3] = {}, Jtd[3] = {};
        for (int k = i; k <= j; ++k) {
            const double x = p[k].x() - mean.x() - a, y = p[k].y() - mean.y() - b, d = std::hypot(x, y);
            if (!(d > 0))
                return {};
            const double J[3] = {-x / d, -y / d, -1}, res = d - r;
            for (int u = 0; u < 3; ++u) {
                Jtd[u] += J[u] * res;
                for (int v = 0; v < 3; ++v)
                    JtJ[u][v] += J[u] * J[v];
            }
        }
        // Solve JtJ s = -Jtd by Cramer's rule.
        const auto det3 = [](const double m[3][3]) {
            return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
                 + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
        };
        const double D = det3(JtJ);
        if (!(std::fabs(D) > 1e-300))
            break;
        double s[3];
        for (int c = 0; c < 3; ++c) {
            double m[3][3];
            for (int u = 0; u < 3; ++u)
                for (int v = 0; v < 3; ++v)
                    m[u][v] = v == c ? -Jtd[u] : JtJ[u][v];
            s[c] = det3(m) / D;
        }
        a += s[0]; b += s[1]; r += s[2];
        if (std::fabs(s[0]) + std::fabs(s[1]) + std::fabs(s[2]) <= 1e-15 * (std::fabs(r) + 1))
            break;
    }
    if (!(r > 0) || !std::isfinite(r))
        return {};
    out.c = mean + QPointF(a, b);
    out.r = r;
    out.ok = true;
    return out;
}

double lineError(const QVector<QPointF> &p, int i, int j)
{
    const QPointF d = p[j] - p[i];
    const double L = len(d);
    if (!(L > 0))
        return std::numeric_limits<double>::infinity();
    double worst = 0, last = -1;
    for (int k = i; k <= j; ++k) {
        const QPointF y = p[k] - p[i];
        const double t = dot2(y, d) / L;
        if (t < last - 1e-12 * L)                // folding back is no line
            return std::numeric_limits<double>::infinity();
        last = std::max(last, t);
        worst = std::max(worst, std::fabs(cross2(d, y)) / L);
    }
    return worst;
}

// Error of the arc through points i..j, or infinity when they are no arc:
// fewer than four points, an edge over 40 degrees or with a sagitta over
// twice the tolerance, turning back, or a full turn.
double arcError(const QVector<QPointF> &p, int i, int j, double tol, bool closedCircle, Circle *fit)
{
    if (j - i < 3)
        return std::numeric_limits<double>::infinity();
    const Circle c = fitCircle(p, i, j);
    if (!c.ok)
        return std::numeric_limits<double>::infinity();
    // Nearly collinear points fit a circle of enormous radius (centres near
    // 1e17 seen); a run that straight is a line, never an arc. The extent is
    // the farthest point from the start, so a full circle (ends equal) passes.
    double extent = 0;
    for (int k = i + 1; k <= j; ++k)
        extent = std::max(extent, len(p[k] - p[i]));
    if (c.r > 1e3 * extent)
        return std::numeric_limits<double>::infinity();
    double worst = 0, sweep = 0;
    int sign = 0;
    QVector<double> steps;
    for (int k = i; k <= j; ++k) {
        worst = std::max(worst, std::fabs(len(p[k] - c.c) - c.r));
        if (k == i)
            continue;
        const double step = std::atan2(cross2(p[k - 1] - c.c, p[k] - c.c), dot2(p[k - 1] - c.c, p[k] - c.c));
        if (std::fabs(step) > MaxEdgeDegrees * M_PI / 180 || step == 0)
            return std::numeric_limits<double>::infinity();
        const int s = step > 0 ? 1 : -1;
        if (sign != 0 && s != sign)
            return std::numeric_limits<double>::infinity();
        sign = s;
        sweep += step;
        steps << std::fabs(step);
    }
    // Polyline edges are straight: an edge's midpoint lies inside the circle
    // by its sagitta. Over twice the tolerance, the run is no tessellated arc
    // (a line joined to an arc fits a huge circle through the points only).
    for (double step : steps)
        if (c.r * (1 - std::cos(step / 2)) > 2 * tol)
            return std::numeric_limits<double>::infinity();
    if (closedCircle ? std::fabs(std::fabs(sweep) - 2 * M_PI) > 1e-6 : std::fabs(sweep) >= 2 * M_PI - 1e-9)
        return std::numeric_limits<double>::infinity();
    if (fit)
        *fit = c;
    return worst;
}

struct Piece { EntityKind kind = EntityKind::Line; int i = 0, j = 0; Circle circle; bool ccw = true; };
}

Fluid::Sketch fitSketch(const QVector<QVector<QPointF>> &polylines, const FitOptions &o, QString *report)
{
    Fluid::Sketch sketch;
    sketch.id = Authoring::newAuthorId();
    sketch.name = "Section";
    const double tol = std::max(o.tolerance, 0.0);
    double maxError = 0;
    int lines = 0, arcs = 0, circles = 0, splines = 0;
    const auto addPoint = [&](QPointF q) {
        const int id = sketch.points.size();
        sketch.points.append({id, q.x(), q.y()});
        return id;
    };
    const auto addEntity = [&](Fluid::SketchEntity e) {
        e.id = sketch.entities.size();
        sketch.entities.append(e);
        return e.id;
    };
    QVector<QPair<int, int>> joints;   // consecutive entity ids sharing an end point, for tangents
    for (QVector<QPointF> p : polylines) {
        // Drop repeated points; a polyline whose ends meet is closed.
        QVector<QPointF> q;
        for (const auto &x : p)
            if (q.isEmpty() || len(x - q.last()) > 1e-12 * std::max(1.0, len(x)))
                q << x;
        bool closed = q.size() > 2 && len(q.first() - q.last()) <= std::max(tol * 1e-3, 1e-12 * std::max(1.0, len(q.first())));
        if (closed)
            q.removeLast();
        // A zero-width spike a -> b -> a (a section grazing a face edge)
        // folds back on itself: drop b and the repeated a.
        for (int k = 1; k + 1 < q.size();) {
            if (len(q[k - 1] - q[k + 1]) <= std::max(tol * 1e-3, 1e-12 * std::max(1.0, len(q[k]))))
                q.remove(k, 2);
            else
                ++k;
        }
        if (q.size() < 2)
            continue;
        if (closed && q.size() >= 8) {
            QVector<QPointF> ring = q;
            ring << q.first();
            Circle c;
            const double e = arcError(ring, 0, ring.size() - 1, tol, true, &c);
            if (e <= tol) {
                Fluid::SketchEntity circle{};
                circle.kind = EntityKind::Circle;
                circle.centre = addPoint(c.c);
                circle.radius = c.r;
                addEntity(circle);
                ++circles;
                maxError = std::max(maxError, e);
                continue;
            }
        }
        if (closed) {
            // Start at the sharpest corner, so no piece straddles the start.
            int best = 0;
            double sharpest = -1;
            for (int k = 0; k < q.size(); ++k) {
                const QPointF a = q[k] - q[(k + q.size() - 1) % q.size()], b = q[(k + 1) % q.size()] - q[k];
                const double turn = std::fabs(std::atan2(cross2(a, b), dot2(a, b)));
                if (turn > sharpest) {
                    sharpest = turn;
                    best = k;
                }
            }
            std::rotate(q.begin(), q.begin() + best, q.end());
            q << q.first();
        }
        // Greedy pieces: the longest line or arc from each start.
        QVector<Piece> pieces;
        for (int i = 0; i + 1 < q.size();) {
            int jl = i + 1;
            double el = lineError(q, i, jl);
            while (jl + 1 < q.size()) {
                const double e = lineError(q, i, jl + 1);
                if (!(e <= tol))
                    break;
                ++jl;
                el = e;
            }
            int ja = -1;
            double ea = 0;
            Circle ca;
            for (int j = i + 3; j < q.size(); ++j) {
                Circle c;
                const double e = arcError(q, i, j, tol, false, &c);
                if (!(e <= tol))
                    break;
                ja = j;
                ea = e;
                ca = c;
            }
            // The arc wins only when the line covers under half its length: at a
            // tangent joint a nearly straight circle runs a few points past the line.
            double arcLength = 0;
            for (int k = i; k < ja; ++k)
                arcLength += len(q[k + 1] - q[k]);
            Piece piece;
            if (ja > jl && len(q[jl] - q[i]) < 0.5 * arcLength) {
                piece = {EntityKind::Arc, i, ja, ca, cross2(q[i + 1] - ca.c, q[i] - ca.c) < 0};
                maxError = std::max(maxError, ea);
            } else {
                piece = {EntityKind::Line, i, jl, {}, true};
                maxError = std::max(maxError, std::isfinite(el) ? el : 0.0);
            }
            pieces << piece;
            i = piece.j;
        }
        if (o.splines) {
            // Runs of three or more single-edge lines turning under 30 degrees become one spline.
            QVector<Piece> merged;
            for (int k = 0; k < pieces.size();) {
                int m = k;
                while (m + 1 < pieces.size() && pieces[m].kind == EntityKind::Line && pieces[m + 1].kind == EntityKind::Line
                       && pieces[m].j - pieces[m].i == 1 && pieces[m + 1].j - pieces[m + 1].i == 1) {
                    const QPointF a = q[pieces[m].j] - q[pieces[m].i], b = q[pieces[m + 1].j] - q[pieces[m + 1].i];
                    if (std::fabs(std::atan2(cross2(a, b), dot2(a, b))) >= M_PI / 6)
                        break;
                    ++m;
                }
                if (m - k + 1 >= 3) {
                    merged << Piece{EntityKind::Spline, pieces[k].i, pieces[m].j, {}, true};
                    k = m + 1;
                } else {
                    merged << pieces[k++];
                }
            }
            pieces = merged;
        }
        // Points: each piece end once (the closing end is the start point).
        QHash<int, int> pointAt;
        const auto pointOf = [&](int index) {
            if (closed && index == q.size() - 1)
                index = 0;
            if (!pointAt.contains(index))
                pointAt[index] = addPoint(q[index]);
            return pointAt[index];
        };
        int previous = -1, firstEntity = -1;
        for (const auto &piece : pieces) {
            Fluid::SketchEntity e{};
            e.kind = piece.kind;
            const int a = pointOf(piece.i), b = pointOf(piece.j);
            if (piece.kind == EntityKind::Arc) {
                // Arcs run counterclockwise from a to b; the ends sit on the fitted circle.
                for (int id : {a, b}) {
                    auto &pt = sketch.points[id];
                    const QPointF d = QPointF(pt.x, pt.y) - piece.circle.c;
                    const QPointF on = piece.circle.c + d * (piece.circle.r / len(d));
                    pt.x = on.x();
                    pt.y = on.y();
                }
                e.a = piece.ccw ? a : b;
                e.b = piece.ccw ? b : a;
                e.centre = addPoint(piece.circle.c);
                e.radius = piece.circle.r;
                ++arcs;
            } else if (piece.kind == EntityKind::Spline) {
                e.a = a;
                e.b = b;
                for (int k = piece.i; k <= piece.j; ++k) {
                    e.fit << (k == piece.i ? a : k == piece.j ? b : addPoint(q[k]));
                    e.handles << -1;
                }
                ++splines;
            } else {
                e.a = a;
                e.b = b;
                ++lines;
            }
            const int id = addEntity(e);
            if (previous >= 0)
                joints << qMakePair(previous, id);
            else
                firstEntity = id;
            previous = id;
        }
        if (closed && firstEntity >= 0 && previous != firstEntity)
            joints << qMakePair(previous, firstEntity);
    }
    // Orientation: horizontal and vertical lines are made exact.
    int constraintId = 0;
    const auto constrain = [&](ConstraintKind kind, QVector<int> refs) {
        Fluid::SketchConstraint c{};
        c.id = constraintId++;
        c.kind = kind;
        c.refs = refs;
        sketch.constraints.append(c);
    };
    if (o.constraints) {
        for (const auto &e : sketch.entities) {
            if (e.kind != EntityKind::Line)
                continue;
            auto &a = sketch.points[e.a];
            auto &b = sketch.points[e.b];
            if (std::fabs(a.y - b.y) <= tol && std::fabs(a.x - b.x) > tol) {
                a.y = b.y = (a.y + b.y) / 2;
                constrain(ConstraintKind::Horizontal, {e.id});
            } else if (std::fabs(a.x - b.x) <= tol && std::fabs(a.y - b.y) > tol) {
                a.x = b.x = (a.x + b.x) / 2;
                constrain(ConstraintKind::Vertical, {e.id});
            }
        }
    }
    if (o.snap > 0) {
        const auto round = [&](double v) { return std::round(v / o.snap) * o.snap; };
        for (auto &pt : sketch.points) {
            pt.x = round(pt.x);
            pt.y = round(pt.y);
        }
        for (auto &e : sketch.entities)
            if (e.kind == EntityKind::Arc || e.kind == EntityKind::Circle)
                e.radius = std::max(o.snap, round(e.radius));
    }
    // Arcs keep their (snapped) radius; the centre moves onto the bisector of
    // the end points, so both ends lie on the circle exactly.
    for (auto &e : sketch.entities) {
        if (e.kind != EntityKind::Arc)
            continue;
        const QPointF a(sketch.points[e.a].x, sketch.points[e.a].y), b(sketch.points[e.b].x, sketch.points[e.b].y);
        auto &centre = sketch.points[e.centre];
        const double L = len(b - a);
        if (!(L > 0))
            continue;
        e.radius = std::max(e.radius, L / 2);
        const double h = std::sqrt(std::max(0.0, e.radius * e.radius - L * L / 4));
        const QPointF mid = (a + b) / 2, n = QPointF(-(b - a).y(), (b - a).x()) / L, old(centre.x, centre.y);
        const QPointF c = len(mid + n * h - old) <= len(mid - n * h - old) ? mid + n * h : mid - n * h;
        centre.x = c.x();
        centre.y = c.y();
    }
    if (o.constraints) {
        // Tangent joints: the directions at the shared point agree within 2 degrees.
        const auto direction = [&](const Fluid::SketchEntity &e, int at) -> QPointF {
            const auto P = [&](int id) { return QPointF(sketch.points[id].x, sketch.points[id].y); };
            if (e.kind == EntityKind::Line)
                return P(e.b) - P(e.a);
            if (e.kind == EntityKind::Arc) {
                const QPointF r = P(at) - P(e.centre);
                return QPointF(-r.y(), r.x());                  // counterclockwise travel
            }
            return {};
        };
        for (const auto &[first, second] : joints) {
            const auto &e1 = sketch.entities[first], &e2 = sketch.entities[second];
            if ((e1.kind != EntityKind::Line && e1.kind != EntityKind::Arc) || (e2.kind != EntityKind::Line && e2.kind != EntityKind::Arc)
                || (e1.kind == EntityKind::Line && e2.kind == EntityKind::Line))
                continue;
            int shared = -1;
            for (int x : {e1.a, e1.b})
                if (x == e2.a || x == e2.b)
                    shared = x;
            if (shared < 0)
                continue;
            const QPointF d1 = direction(e1, shared), d2 = direction(e2, shared);
            if (!(len(d1) > 0) || !(len(d2) > 0))
                continue;
            const double angle = std::acos(std::clamp(std::fabs(dot2(d1, d2)) / (len(d1) * len(d2)), 0.0, 1.0));
            if (angle < 2 * M_PI / 180)
                constrain(ConstraintKind::Tangent, {first, second});
        }
    }
    if (report) {
        QStringList parts;
        const auto count = [&](int n, const char *one, const char *many) { if (n) parts << QString("%1 %2").arg(n).arg(n == 1 ? one : many); };
        count(lines, "line", "lines");
        count(arcs, "arc", "arcs");
        count(circles, "circle", "circles");
        count(splines, "spline", "splines");
        *report = (parts.isEmpty() ? QString("nothing fitted") : parts.join(", ")) + QString("; max error %1").arg(maxError, 0, 'g', 3);
    }
    return sketch;
}
}
