#include "obstacle.h"
#include <algorithm>
#include <cmath>
#include <limits>
namespace Fluid {
namespace {
struct Segment { QPointF a, b; };
double dot2(QPointF a, QPointF b)
{
    return a.x() * b.x() + a.y() * b.y();
}
double cross2(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}
QVector<Segment> boundary(const PlateObstacle &o)
{
    QVector<Segment> edges;
    double extent = 0;
    for (const auto &piece : o.pieces) {
        for (int i = 0; i < piece.size(); ++i) {
            const Segment edge{piece[i], piece[(i + 1) % piece.size()]};
            const double length = std::hypot(edge.b.x() - edge.a.x(), edge.b.y() - edge.a.y());
            if (length > 0) {
                edges.append(edge);
                extent = std::max(extent, length);
            }
        }
    }
    const double tolerance = 64 * std::numeric_limits<double>::epsilon() * extent;
    QVector<Segment> result;
    for (const auto &edge : edges) {
        const QPointF d = edge.b - edge.a;
        const double length2 = dot2(d, d);
        const double length = std::sqrt(length2);
        const double parameterTolerance = tolerance / length;
        auto snap = [&](double value) {
            if (value <= parameterTolerance)
                return 0.0;
            if (value >= 1 - parameterTolerance)
                return 1.0;
            return value;
        };
        QVector<QPointF> covered;
        QVector<double> cuts{0, 1};
        for (const auto &other : edges) {
            // Only oppositely directed collinear edges can be shared in a CCW partition.
            if (dot2(d, other.b - other.a) >= 0)
                continue;
            if (std::fabs(cross2(d, other.a - edge.a)) > tolerance * length
                || std::fabs(cross2(d, other.b - edge.a)) > tolerance * length)
                continue;
            const double low = snap(std::max(0.0, dot2(other.b - edge.a, d) / length2));
            const double high = snap(std::min(1.0, dot2(other.a - edge.a, d) / length2));
            if (high > low) {
                covered.append({low, high});
                cuts.append(low);
                cuts.append(high);
            }
        }
        std::sort(cuts.begin(), cuts.end());
        for (int i = 1; i < cuts.size(); ++i) {
            if (cuts[i] - cuts[i - 1] <= parameterTolerance)
                continue;
            const double middle = (cuts[i - 1] + cuts[i]) / 2;
            bool shared = false;
            for (const auto &interval : covered)
                shared = shared || (middle >= interval.x() && middle <= interval.y());
            if (!shared) {
                const Segment exposed{edge.a + d * cuts[i - 1], edge.a + d * cuts[i]};
                if (dot2(exposed.b - exposed.a, exposed.b - exposed.a) > 0)
                    result.append(exposed);
            }
        }
    }
    return result;
}
bool inside(const PlateObstacle &o, QPointF p)
{
    for (const auto &piece : o.pieces) {
        bool inPiece = piece.size() >= 3;
        for (int i = 0; i < piece.size(); ++i)
            inPiece = inPiece && cross2(piece[(i + 1) % piece.size()] - piece[i], p - piece[i]) >= 0;
        if (inPiece)
            return true;
    }
    return false;
}
double boundaryDistance(const PlateObstacle &o, QPointF p)
{
    double best = INFINITY;
    for (const auto &edge : boundary(o)) {
        const QPointF d = edge.b - edge.a;
        const double t = std::clamp(dot2(p - edge.a, d) / dot2(d, d), 0.0, 1.0);
        const QPointF delta = p - (edge.a + d * t);
        best = std::min(best, std::hypot(delta.x(), delta.y()));
    }
    return best;
}
QString num(double value)
{
    return QString::number(value, 'g', 17);
}
QString linear(Vec3 e, Vec3 origin, const QStringList &names)
{
    const double coefficients[3] = {e.x, e.y, e.z};
    const double offsets[3] = {origin.x, origin.y, origin.z};
    QStringList terms;
    for (int k = 0; k < 3; ++k) {
        if (std::fabs(coefficients[k]) < 1e-15)
            continue;
        const QString coordinate = offsets[k] == 0 ? names[k] : "(" + names[k] + "-(" + num(offsets[k]) + "))";
        terms.append("(" + num(coefficients[k]) + ")*" + coordinate);
    }
    return terms.isEmpty() ? QString("0") : "(" + terms.join("+") + ")";
}
QString reduce(const QStringList &terms, const QString &operation, const QString &empty)
{
    if (terms.isEmpty())
        return empty;
    if (terms.size() == 1)
        return terms[0];
    const int half = terms.size() / 2;
    return operation + "(" + reduce(terms.mid(0, half), operation, empty) + ","
        + reduce(terms.mid(half), operation, empty) + ")";
}
QString insideText(const PlateObstacle &o, const QString &u, const QString &v)
{
    QStringList pieces;
    for (const auto &piece : o.pieces) {
        if (piece.size() < 3)
            continue;
        QStringList edges;
        for (int i = 0; i < piece.size(); ++i) {
            const QPointF a = piece[i];
            const QPointF d = piece[(i + 1) % piece.size()] - a;
            edges.append("((" + num(d.x()) + ")*(" + v + "-(" + num(a.y())
                + "))-(" + num(d.y()) + ")*(" + u + "-(" + num(a.x()) + "))) >= 0");
        }
        pieces.append("(" + edges.join(" and ") + ")");
    }
    return pieces.isEmpty() ? QString("0") : "(" + pieces.join(" or ") + ")";
}
QString boundarySquaredText(const PlateObstacle &o, const QString &u, const QString &v)
{
    QStringList distances;
    for (const auto &edge : boundary(o)) {
        const QPointF d = edge.b - edge.a;
        const QString du = "(" + u + "-(" + num(edge.a.x()) + "))";
        const QString dv = "(" + v + "-(" + num(edge.a.y()) + "))";
        const QString projection = "((" + num(d.x()) + ")*" + du + "+(" + num(d.y()) + ")*" + dv + ")";
        const QString t = "minimum(1,maximum(0," + projection + "/(" + num(dot2(d, d)) + ")))";
        distances.append("(" + du + "-(" + num(d.x()) + ")*" + t + ")^2+("
            + dv + "-(" + num(d.y()) + ")*" + t + ")^2");
    }
    return reduce(distances, "minimum", "1e60");
}
Vec3 rotate(Vec3 v, Vec3 k, double radians)
{
    return v * std::cos(radians) + cross(k, v) * std::sin(radians)
        + k * (dot(k, v) * (1 - std::cos(radians)));
}
}
double plateDistance(const PlateObstacle &o, Vec3 x)
{
    const Vec3 y = x - o.origin;
    const double h = dot(y, o.n);
    const QPointF p{dot(y, o.eu), dot(y, o.ev)};
    const double d = inside(o, p) ? 0 : boundaryDistance(o, p);
    return std::hypot(h, d);
}
QString plateDistanceText(const PlateObstacle &o, const QStringList &names)
{
    const QString u = linear(o.eu, o.origin, names);
    const QString v = linear(o.ev, o.origin, names);
    const QString h = linear(o.n, o.origin, names);
    return "sqrt(" + h + "^2+(" + insideText(o, u, v) + " ? 0 : " + boundarySquaredText(o, u, v) + "))";
}
QString plateFormula(const PlateObstacle &o)
{
    return plateDistanceText(o) + "-(" + num(o.halfThickness) + ") = 0";
}
PlateObstacle rotatedCopy(const PlateObstacle &o, Vec3 point, Vec3 axis, double radians)
{
    const Vec3 k = unit(axis);
    PlateObstacle result = o;
    result.origin = point + rotate(o.origin - point, k, radians);
    result.eu = rotate(o.eu, k, radians);
    result.ev = rotate(o.ev, k, radians);
    result.n = rotate(o.n, k, radians);
    return result;
}
double crossingDepth(const PlateObstacle &o, Vec3 a, Vec3 b)
{
    const double ha = dot(a - o.origin, o.n);
    const double hb = dot(b - o.origin, o.n);
    if (!((ha < 0 && hb > 0) || (ha > 0 && hb < 0)))
        return -INFINITY;
    const double t = ha / (ha - hb);
    const Vec3 c = a + (b - a) * t - o.origin;
    const QPointF p{dot(c, o.eu), dot(c, o.ev)};
    const double d = boundaryDistance(o, p);
    return inside(o, p) ? d : -d;
}
QString crossingDepthText(const PlateObstacle &o)
{
    const QString h1 = linear(o.n, o.origin, {"x1", "y1", "z1"});
    const QString h2 = linear(o.n, o.origin, {"x2", "y2", "z2"});
    const QString t = "(" + h1 + "/(" + h1 + "-" + h2 + "))";
    const QStringList at{"(x1+" + t + "*(x2-x1))", "(y1+" + t + "*(y2-y1))", "(z1+" + t + "*(z2-z1))"};
    const QString u = linear(o.eu, o.origin, at);
    const QString v = linear(o.ev, o.origin, at);
    const QString distance = "sqrt(" + boundarySquaredText(o, u, v) + ")";
    const QString crosses = "((" + h1 + "<0 and " + h2 + ">0) or (" + h1 + ">0 and " + h2 + "<0))";
    return "(" + crosses + " ? (" + insideText(o, u, v) + " ? " + distance + " : -(" + distance + ")) : -1e30)";
}
}
