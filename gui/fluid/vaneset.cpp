#include "vaneset.h"
#include "vaneprofiles.h"
#include "vecmath.h"
#include <QMap>
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
double cross2(QPointF o, QPointF a, QPointF b)
{
    return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
}
bool insideConvex(const QVector<QPointF> &polygon, QPointF p)
{
    for (int i = 0; i < polygon.size(); ++i) {
        if (cross2(polygon[i], polygon[(i + 1) % polygon.size()], p) < -1e-12)
            return false;
    }
    return !polygon.isEmpty();
}
bool inVane(const VaneSet &set, QPointF p)
{
    for (const auto &piece : set.pieces) {
        if (insideConvex(piece, p))
            return true;
    }
    return false;
}
std::optional<double> snap(double value, const QVector<double> &candidates, double tolerance)
{
    std::optional<double> best;
    for (double candidate : candidates) {
        const double distance = std::fabs(candidate - value);
        if (distance <= tolerance && (!best || distance < std::fabs(*best - value)))
            best = candidate;
    }
    return best;
}
QString minusConstant(const QString &expression, double constant)
{
    if (constant == 0)
        return expression;
    if (constant > 0)
        return expression + "-" + shortest(constant);
    return expression + "+" + shortest(-constant);
}
QString constantMinus(double constant, const QString &expression)
{
    static const QStringList bare{"x", "y", "z"};
    if (bare.contains(expression))
        return shortest(constant) + "-" + expression;
    if (expression.startsWith('-') && bare.contains(expression.mid(1)))
        return shortest(constant) + "+" + expression.mid(1);
    return shortest(constant) + "-(" + expression + ")";
}
QVector<QPointF> rectangle(double s0, double s1, double t0, double t1)
{
    return {QPointF(s0, t0), QPointF(s1, t0), QPointF(s1, t1), QPointF(s0, t1)};
}
}
QString shortest(double value)
{
    if (value == 0)
        return "0";
    for (int precision = 1; precision <= 17; ++precision) {
        const QString text = QString::number(value, 'g', precision);
        if (text.toDouble() == value)
            return text;
    }
    return QString::number(value, 'g', 17);
}
QString linearText(Vec3 coefficients, double constant)
{
    const double c[] = {coefficients.x, coefficients.y, coefficients.z};
    const QStringList names{"x", "y", "z"};
    QString text;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(c[i]) < 1e-12)
            continue;
        QString term;
        if (std::fabs(c[i] - 1) < 1e-12)
            term = names[i];
        else if (std::fabs(c[i] + 1) < 1e-12)
            term = "-" + names[i];
        else
            term = shortest(c[i]) + "*" + names[i];
        if (!text.isEmpty() && !term.startsWith('-'))
            text += "+";
        text += term;
    }
    if (std::fabs(constant) > 1e-15) {
        if (!text.isEmpty() && constant > 0)
            text += "+";
        text += shortest(constant);
    }
    return text.isEmpty() ? QString("0") : text;
}
Vec3 vaneDirection(const VaneSet &set, int copy)
{
    const double angle = 2 * std::acos(-1.0) * copy / set.count;
    return set.e1 * std::cos(angle) + set.e2 * std::sin(angle);
}
Vec3 vaneNormal(const VaneSet &set, int copy)
{
    return cross(set.axis, vaneDirection(set, copy));
}
QString vaneLabel(const VaneSet &set, int copy)
{
    const Vec3 d = vaneDirection(set, copy);
    const Vec3 axes[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const QStringList names{"x", "y", "z"};
    for (int i = 0; i < 3; ++i) {
        if (norm(d - axes[i]) < 1e-9)
            return "+" + names[i];
        if (norm(d + axes[i] * 1) < 1e-9)
            return "-" + names[i];
    }
    return QString::number(360.0 * copy / set.count, 'g', 6) + QChar(0x00b0);
}
std::optional<VaneSet> radialVanes(const PlateObstacle &plate, Vec3 axisPoint, Vec3 axisDirection, int count, QString *error)
{
    auto fail = [&](const QString &why) -> std::optional<VaneSet> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    if (count < 2)
        return fail("zero-thickness vanes need at least 2 copies");
    const double length = norm(axisDirection);
    if (!(length > 0) || !std::isfinite(length))
        return fail("copy axis must be finite and nonzero");
    VaneSet set;
    set.count = count;
    set.point = axisPoint;
    set.axis = axisDirection * (1 / length);
    const Vec3 normal = unit(plate.n);
    if (std::fabs(dot(normal, set.axis)) > 1e-9)
        return fail("vane plane must contain the copy axis");
    QVector<Vec3> corners;
    double scale = 1;
    for (const auto &piece : plate.pieces) {
        for (const auto &p : piece) {
            const Vec3 x = plate.origin + plate.eu * p.x() + plate.ev * p.y();
            corners.append(x);
            scale = std::max(scale, norm(x - axisPoint));
        }
    }
    if (corners.isEmpty())
        return fail("vane outline is empty");
    if (std::fabs(dot(axisPoint - plate.origin, normal)) > 1e-9 * scale)
        return fail("vane plane must contain the copy axis");
    Vec3 radial = unit(cross(normal, set.axis));
    double low = 0;
    double high = 0;
    for (const auto &x : corners) {
        const double s = dot(x - axisPoint, radial);
        low = std::min(low, s);
        high = std::max(high, s);
    }
    const double tolerance = 1e-9 * scale;
    if (low < -tolerance && high > tolerance)
        return fail("vane outline must lie on one side of the copy axis");
    if (std::max(high, -low) <= tolerance)
        return fail("vane outline has no radial extent");
    if (high <= tolerance)
        radial = radial * -1;
    set.e1 = radial;
    set.e2 = cross(set.axis, set.e1);
    for (const auto &piece : plate.pieces) {
        QVector<QPointF> local;
        for (const auto &p : piece) {
            const Vec3 x = plate.origin + plate.eu * p.x() + plate.ev * p.y();
            local.append(QPointF(dot(x - axisPoint, set.e1), dot(x - axisPoint, set.axis)));
        }
        double area = 0;
        for (int i = 0; i < local.size(); ++i) {
            const QPointF a = local[i];
            const QPointF b = local[(i + 1) % local.size()];
            area += a.x() * b.y() - b.x() * a.y();
        }
        if (area < 0)
            std::reverse(local.begin(), local.end());
        set.pieces.append(local);
    }
    return set;
}
std::optional<QVector<QPointF>> sectionPolygon(const VaneSet &set, const Containment &container, int samples, QString *error)
{
    auto fail = [&](const QString &why) -> std::optional<QVector<QPointF>> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    const double alignment = dot(unit(container.axis), set.axis);
    const Vec3 offset = container.c0 - set.point;
    const double size = std::max(1.0, container.R);
    if (std::fabs(std::fabs(alignment) - 1) > 1e-9 || norm(offset - set.axis * dot(offset, set.axis)) > 1e-9 * size)
        return fail("the vanes' copy axis must be the tank axis");
    if (container.pieces.isEmpty() || samples < 2)
        return fail("the tank has no section");
    const double shift = dot(offset, set.axis);
    const double sign = alignment > 0 ? 1 : -1;
    QVector<QPointF> side;
    for (const auto &piece : container.pieces) {
        for (int i = 0; i <= samples; ++i) {
            const double s = piece.sFrom + (piece.sTo - piece.sFrom) * i / samples;
            double r2 = 0;
            double power = 1;
            for (double coefficient : piece.r2) {
                r2 += coefficient * power;
                power *= s - piece.polynomialOrigin;
            }
            side.append(QPointF(std::sqrt(std::max(0.0, r2)), shift + sign * s));
        }
    }
    if (sign < 0)
        std::reverse(side.begin(), side.end());
    QVector<QPointF> polygon{QPointF(0, side.first().y())};
    for (const auto &p : side) {
        if (std::hypot(p.x() - polygon.last().x(), p.y() - polygon.last().y()) > 1e-12)
            polygon.append(p);
    }
    if (polygon.last().x() > 1e-12)
        polygon.append(QPointF(0, side.last().y()));
    for (int i = 0; i < polygon.size(); ++i) {
        const QPointF a = polygon[i];
        const QPointF b = polygon[(i + 1) % polygon.size()];
        const QPointF c = polygon[(i + 2) % polygon.size()];
        if (cross2(a, b, c) < -1e-9 * size * size)
            return fail("the tank section is not convex");
    }
    return polygon;
}
std::optional<VaneWindow> vaneWindow(const VaneSet &set, const Containment &container, QString *error)
{
    auto fail = [&](const QString &why) -> std::optional<VaneWindow> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    const auto section = sectionPolygon(set, container, 64, error);
    if (!section)
        return std::nullopt;
    double sMax = 0;
    double tMin = section->first().y();
    double tMax = tMin;
    for (const auto &p : *section) {
        sMax = std::max(sMax, p.x());
        tMin = std::min(tMin, p.y());
        tMax = std::max(tMax, p.y());
    }
    const int cells = 400;
    const double ds = sMax / cells;
    const double dt = (tMax - tMin) / cells;
    if (!(ds > 0) || !(dt > 0))
        return fail("the tank has no section");
    double s0 = INFINITY;
    double s1 = -INFINITY;
    double t0 = INFINITY;
    double t1 = -INFINITY;
    for (int i = 0; i < cells; ++i) {
        for (int j = 0; j < cells; ++j) {
            const QPointF p((i + 0.5) * ds, tMin + (j + 0.5) * dt);
            if (!insideConvex(*section, p) || inVane(set, p))
                continue;
            s0 = std::min(s0, p.x());
            s1 = std::max(s1, p.x());
            t0 = std::min(t0, p.y());
            t1 = std::max(t1, p.y());
        }
    }
    if (!std::isfinite(s0))
        return fail("the vanes leave no opening");
    QVector<double> sCandidates{0, sMax};
    QVector<double> tCandidates{tMin, tMax};
    for (const auto &piece : set.pieces) {
        for (const auto &p : piece) {
            sCandidates.append(p.x());
            tCandidates.append(p.y());
        }
    }
    const auto snappedS0 = snap(s0 - ds / 2, sCandidates, 1.5 * ds);
    const auto snappedS1 = snap(s1 + ds / 2, sCandidates, 1.5 * ds);
    const auto snappedT0 = snap(t0 - dt / 2, tCandidates, 1.5 * dt);
    const auto snappedT1 = snap(t1 + dt / 2, tCandidates, 1.5 * dt);
    if (!snappedS0 || !snappedS1 || !snappedT0 || !snappedT1)
        return fail("the opening's edges must follow vane edges");
    // The opening reaches the tank wall (s1 = sMax) or, for a vane drawn as a
    // frame around it, stops at the frame's outer strip.
    VaneWindow window{*snappedS0, *snappedS1, *snappedT0, *snappedT1, sMax};
    for (int i = 0; i < cells; ++i) {
        for (int j = 0; j < cells; ++j) {
            const QPointF p((i + 0.5) * ds, tMin + (j + 0.5) * dt);
            if (!insideConvex(*section, p))
                continue;
            if (std::fabs(p.x() - window.s0) < ds || std::fabs(p.x() - window.s1) < ds
                || std::fabs(p.y() - window.t0) < dt || std::fabs(p.y() - window.t1) < dt)
                continue;
            const bool expected = p.x() >= window.s0 && p.x() <= window.s1 && p.y() >= window.t0 && p.y() <= window.t1;
            if (expected == inVane(set, p))
                return fail("the opening between vanes must be one rectangle of the vane plane, clipped by the tank");
        }
    }
    return window;
}
VaneConstraints vaneConstraints(const VaneSet &set)
{
    VaneConstraints out;
    QMap<QString, QString> names;
    int locks = 0;
    int planes = 0;
    int radial = 0;
    auto add = [&](const QString &prefix, int *counter, const QString &expression, bool nonnegative) {
        const QString key = expression + (nonnegative ? "|>=" : "|=");
        if (names.contains(key))
            return names.value(key);
        const QString name = counter ? prefix + QString::number(++*counter) : prefix;
        names[key] = name;
        out.list.append({name, expression, nonnegative});
        return name;
    };
    auto side = [&](Vec3 normal) {
        return linearText(normal, -dot(normal, set.point));
    };
    for (int k = 0; k < set.count; ++k) {
        const int next = (k + 1) % set.count;
        QStringList sector;
        sector.append(add("zv_lock_", &locks, side(vaneNormal(set, k)), true));
        sector.append(add("zv_lock_", &locks, side(vaneNormal(set, next) * -1), true));
        sector.removeDuplicates();
        out.sectorLocks.append(sector);
    }
    for (int k = 0; k < set.count; ++k) {
        Vec3 normal = vaneNormal(set, k);
        const double c[] = {normal.x, normal.y, normal.z};
        for (double value : c) {
            if (std::fabs(value) < 1e-12)
                continue;
            if (value < 0)
                normal = normal * -1;
            break;
        }
        out.planes.append(add("zv_plane_", &planes, side(normal), false));
    }
    for (int k = 0; k < set.count; ++k) {
        const QString s = side(vaneDirection(set, k));
        const QString expression = set.profiles.isEmpty()
            ? "(" + minusConstant(s, set.window.s0) + ")*(" + constantMinus(set.window.s1, s) + ")"
            : vaneOpeningText(set,k);
        out.radial.append(add("zv_win_", &radial, expression, true));
    }
    const QString t = side(set.axis);
    out.axial = add("zv_height", nullptr, "(" + constantMinus(set.window.t1, t) + ")*(" + minusConstant(t, set.window.t0) + ")", true);
    for (int k = 0; k < set.count; ++k)
        out.seam.append({out.planes[k], out.radial[k], out.axial});
    return out;
}
QVector<QPointF> clipConvex(const QVector<QPointF> &subject, const QVector<QPointF> &clip)
{
    QVector<QPointF> output = subject;
    for (int i = 0; i < clip.size() && !output.isEmpty(); ++i) {
        const QPointF a = clip[i];
        const QPointF b = clip[(i + 1) % clip.size()];
        const QVector<QPointF> input = output;
        output.clear();
        for (int j = 0; j < input.size(); ++j) {
            const QPointF p = input[j];
            const QPointF q = input[(j + 1) % input.size()];
            const double dp = cross2(a, b, p);
            const double dq = cross2(a, b, q);
            if (dp >= 0)
                output.append(p);
            if ((dp >= 0) != (dq >= 0)) {
                const double u = dp / (dp - dq);
                output.append(p + (q - p) * u);
            }
        }
    }
    return output;
}
QVector<QVector<QPointF>> vaneRegion(const VaneSet &set, const QVector<QPointF> &section, int copy)
{
    if(!set.profiles.isEmpty()) {
        QVector<QVector<QPointF>> out;
        for(const auto &piece:set.profiles[copy]) {
            const auto clipped=clipConvex(piece,section);
            if(clipped.size()>=3)out.append(clipped);
        }
        return out;
    }
    double tMin = section.isEmpty() ? 0 : section.first().y();
    double tMax = tMin;
    for (const auto &p : section) {
        tMin = std::min(tMin, p.y());
        tMax = std::max(tMax, p.y());
    }
    const auto &w = set.window;
    QVector<QVector<QPointF>> boxes;
    if (w.s0 > 0)
        boxes.append(rectangle(0, w.s0, w.t0, w.t1));
    if (w.t0 > tMin)
        boxes.append(rectangle(0, w.wall, tMin, w.t0));
    if (w.t1 < tMax)
        boxes.append(rectangle(0, w.wall, w.t1, tMax));
    if (w.s1 < w.wall)
        boxes.append(rectangle(w.s1, w.wall, w.t0, w.t1));
    QVector<QVector<QPointF>> out;
    for (const auto &box : boxes) {
        const auto clipped = clipConvex(box, section);
        if (clipped.size() >= 3)
            out.append(clipped);
    }
    return out;
}
QVector<QPointF> windowRegion(const VaneSet &set, const QVector<QPointF> &section)
{
    if(!set.profiles.isEmpty())return {}; // general boundaries are the exposed vane edges
    const auto &w = set.window;
    return clipConvex(rectangle(w.s0, w.s1, w.t0, w.t1), section);
}
}
