#include "obstacleunion.h"
#include <algorithm>
#include <cmath>
#include <limits>
namespace Fluid {
namespace {
constexpr double frameTolerance = 512 * std::numeric_limits<double>::epsilon();
using Pieces = QVector<QVector<QPointF>>;
enum class Relation { Separate, Touching, Overlapping };
bool finite(Vec3 v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
double dot2(QPointF a, QPointF b)
{
    return a.x() * b.x() + a.y() * b.y();
}
double cross2(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}
double length(QPointF p)
{
    return std::hypot(p.x(), p.y());
}
double extent(const Pieces &pieces)
{
    double result = 0;
    for (const auto &piece : pieces) {
        for (int i = 0; i < piece.size(); ++i)
            result = std::max(result, length(piece[(i + 1) % piece.size()] - piece[i]));
    }
    return result;
}
double tolerance(double scale)
{
    return 64 * std::numeric_limits<double>::epsilon() * scale;
}
bool validFrame(const PlateObstacle &o)
{
    if (!finite(o.origin) || !finite(o.eu) || !finite(o.ev) || !finite(o.n))
        return false;
    if (!std::isfinite(o.halfThickness) || o.halfThickness <= 0)
        return false;
    return std::fabs(dot(o.eu, o.eu) - 1) <= frameTolerance
        && std::fabs(dot(o.ev, o.ev) - 1) <= frameTolerance
        && std::fabs(dot(o.n, o.n) - 1) <= frameTolerance
        && std::fabs(dot(o.eu, o.ev)) <= frameTolerance
        && std::fabs(dot(o.eu, o.n)) <= frameTolerance
        && std::fabs(dot(o.ev, o.n)) <= frameTolerance
        && norm(cross(o.eu, o.ev) - o.n) <= frameTolerance;
}
bool validPieces(const Pieces &pieces)
{
    if (pieces.isEmpty())
        return false;
    for (const auto &piece : pieces) {
        if (piece.size() < 3)
            return false;
        for (const auto &p : piece) {
            if (!std::isfinite(p.x()) || !std::isfinite(p.y()))
                return false;
        }
        const double scale = extent({piece});
        if (!std::isfinite(scale) || scale <= 0)
            return false;
        const double epsilon = tolerance(scale);
        double twiceArea = 0;
        for (int i = 0; i < piece.size(); ++i) {
            const QPointF edge = piece[(i + 1) % piece.size()] - piece[i];
            const double edgeLength = length(edge);
            if (!std::isfinite(edgeLength) || edgeLength <= epsilon)
                return false;
            // All vertices must lie on the CCW side of every convex edge.
            for (const auto &p : piece) {
                const double side = cross2(edge, p - piece[i]);
                if (!std::isfinite(side) || side < -epsilon * edgeLength)
                    return false;
            }
            twiceArea += cross2(piece[i] - piece[0], piece[(i + 1) % piece.size()] - piece[0]);
        }
        if (!std::isfinite(twiceArea) || twiceArea <= epsilon * scale)
            return false;
    }
    return true;
}
Relation relation(const QVector<QPointF> &a, const QVector<QPointF> &b, double epsilon)
{
    bool touching = false;
    // Separating axes distinguish a shared edge/point from interior overlap,
    // including containment and coincident polygons (no vertex-only shortcut).
    for (const auto *piece : {&a, &b}) {
        for (int i = 0; i < piece->size(); ++i) {
            const QPointF edge = (*piece)[(i + 1) % piece->size()] - (*piece)[i];
            const QPointF axis(-edge.y() / length(edge), edge.x() / length(edge));
            double minA = INFINITY;
            double maxA = -INFINITY;
            double minB = INFINITY;
            double maxB = -INFINITY;
            // Offset projections to avoid loss from a large common translation.
            for (const auto &p : a) {
                const double projection = dot2(p - a[0], axis);
                minA = std::min(minA, projection);
                maxA = std::max(maxA, projection);
            }
            for (const auto &p : b) {
                const double projection = dot2(p - a[0], axis);
                minB = std::min(minB, projection);
                maxB = std::max(maxB, projection);
            }
            const double overlap = std::min(maxA, maxB) - std::max(minA, minB);
            if (overlap < -epsilon)
                return Relation::Separate;
            touching = touching || overlap <= epsilon;
        }
    }
    return touching ? Relation::Touching : Relation::Overlapping;
}
double snappedCoefficient(double value)
{
    for (double exact : {-1.0, 0.0, 1.0}) {
        if (std::fabs(value - exact) <= frameTolerance)
            return exact;
    }
    return value;
}
Pieces mapped(const PlateObstacle &o, const PlateObstacle &basis)
{
    const Vec3 offset = o.origin - basis.origin;
    const QPointF translation(dot(offset, basis.eu), dot(offset, basis.ev));
    const QPointF eu(snappedCoefficient(dot(o.eu, basis.eu)), snappedCoefficient(dot(o.eu, basis.ev)));
    const QPointF ev(snappedCoefficient(dot(o.ev, basis.eu)), snappedCoefficient(dot(o.ev, basis.ev)));
    Pieces result;
    for (const auto &piece : o.pieces) {
        QVector<QPointF> transformed;
        for (const auto &p : piece)
            transformed.append(translation + eu * p.x() + ev * p.y());
        if (cross2(eu, ev) < 0)
            std::reverse(transformed.begin(), transformed.end());
        result.append(transformed);
    }
    return result;
}
bool coplanar(const PlateObstacle &a, const PlateObstacle &b)
{
    if (norm(cross(a.n, b.n)) > frameTolerance)
        return false;
    const Vec3 normalDifference = a.n - b.n * (dot(a.n, b.n) < 0 ? -1 : 1);
    const double flatteningBudget = frameTolerance * std::min(a.halfThickness, b.halfThickness);
    // A small normal angle can still move a large/thin plate substantially.
    // Allow only arithmetic roundoff relative to the physical half thickness,
    // checked over the actual local vertices in both directions. This does
    // not add tangential extent to the distinct-plane offset tolerance.
    for (const auto *o : {&a, &b}) {
        const double uDeviation = dot(normalDifference, o->eu);
        const double vDeviation = dot(normalDifference, o->ev);
        for (const auto &piece : o->pieces) {
            for (const auto &p : piece) {
                const double deviation = p.x() * uDeviation + p.y() * vDeviation;
                if (!std::isfinite(deviation) || std::fabs(deviation) > flatteningBudget)
                    return false;
            }
        }
    }
    const Vec3 delta = b.origin - a.origin;
    if (!finite(delta))
        return false;
    // A common tangential translation cannot make distinct planes coplanar.
    // Nearby coordinate subtraction is exact (Sterbenz); bound rounding in
    // the local projection, including cancellation for rotated/distant planes.
    const double projectionScale = std::fabs(delta.x * a.n.x)
        + std::fabs(delta.y * a.n.y) + std::fabs(delta.z * a.n.z);
    if (!std::isfinite(projectionScale))
        return false;
    const double separation = dot(delta, a.n);
    // Tangential plate dimensions likewise cannot round an exact normal
    // separation away; only the projection arithmetic contributes this bound.
    return std::isfinite(separation) && std::fabs(separation) <= tolerance(projectionScale)
        && std::fabs(separation) <= flatteningBudget;
}
int leader(QVector<int> &parents, int i)
{
    while (parents[i] != i) {
        parents[i] = parents[parents[i]];
        i = parents[i];
    }
    return i;
}
void snapToPrevious(Pieces &pieces, const Pieces &previous, double epsilon)
{
    // Remove transform roundoff at shared seams before D-189's split/cancel.
    // Vertex snaps come first so partial-edge endpoints remain common vertices.
    for (auto &piece : pieces) {
        for (auto &p : piece) {
            bool snapped = false;
            for (const auto &prior : previous) {
                for (const auto &q : prior) {
                    if (length(p - q) <= epsilon) {
                        p = q;
                        snapped = true;
                        break;
                    }
                }
                if (snapped)
                    break;
            }
            if (snapped)
                continue;
            for (const auto &prior : previous) {
                for (int i = 0; i < prior.size(); ++i) {
                    const QPointF edge = prior[(i + 1) % prior.size()] - prior[i];
                    const double parameter = dot2(p - prior[i], edge) / dot2(edge, edge);
                    if (parameter < 0 || parameter > 1)
                        continue;
                    const QPointF projection = prior[i] + edge * parameter;
                    if (length(p - projection) <= epsilon) {
                        p = projection;
                        snapped = true;
                        break;
                    }
                }
                if (snapped)
                    break;
            }
        }
    }
}
}
QVector<PlateObstacle> obstacleCrossingGroups(const QVector<PlateObstacle> &inputs, QStringList *errors)
{
    auto fail = [&](const QString &message) {
        if (errors)
            errors->append(message);
        return QVector<PlateObstacle>{};
    };
    for (int i = 0; i < inputs.size(); ++i) {
        if (!validFrame(inputs[i]) || !validPieces(inputs[i].pieces))
            return fail(QString("Obstacle %1 has invalid/nonfinite frame, thickness or convex CCW pieces.").arg(i + 1));
    }
    QVector<int> planes;
    QVector<int> parents;
    QVector<Pieces> transformed;
    for (int i = 0; i < inputs.size(); ++i) {
        int plane = i;
        for (int j = 0; j < i; ++j) {
            if (planes[j] == j && coplanar(inputs[j], inputs[i])) {
                plane = j;
                break;
            }
        }
        planes.append(plane);
        parents.append(i);
        transformed.append(plane == i ? inputs[i].pieces : mapped(inputs[i], inputs[plane]));
        if (!validPieces(transformed.last()))
            return fail(QString("Obstacle %1 cannot be mapped to a finite convex coplanar frame.").arg(i + 1));
    }
    for (int i = 0; i < inputs.size(); ++i) {
        const double ownTolerance = tolerance(extent(transformed[i]));
        for (int a = 0; a < transformed[i].size(); ++a) {
            for (int b = 0; b < a; ++b) {
                if (relation(transformed[i][a], transformed[i][b], ownTolerance) == Relation::Overlapping)
                    return fail(QString("Obstacle %1 has overlapping convex piece interiors; physical union is unsupported.").arg(i + 1));
            }
        }
        for (int j = 0; j < i; ++j) {
            if (planes[i] != planes[j])
                continue;
            const double epsilon = tolerance(std::max(extent(transformed[i]), extent(transformed[j])));
            bool connected = false;
            for (const auto &a : transformed[i]) {
                for (const auto &b : transformed[j]) {
                    const Relation contact = relation(a, b, epsilon);
                    if (contact == Relation::Overlapping)
                        return fail(QString("Obstacles %1 and %2 have overlapping coplanar interiors; physical union is unsupported.").arg(j + 1).arg(i + 1));
                    connected = connected || contact == Relation::Touching;
                }
            }
            if (!connected)
                continue;
            if (inputs[i].halfThickness != inputs[j].halfThickness)
                return fail(QString("Obstacles %1 and %2 touch in one plane with unequal half thickness; weighted physical union is unsupported.").arg(j + 1).arg(i + 1));
            const int a = leader(parents, i);
            const int b = leader(parents, j);
            parents[std::max(a, b)] = std::min(a, b);
        }
    }
    QVector<PlateObstacle> result = inputs;
    for (int first = 0; first < inputs.size(); ++first) {
        if (leader(parents, first) != first)
            continue;
        PlateObstacle group = inputs[first];
        group.pieces.clear();
        for (int i = first; i < inputs.size(); ++i) {
            if (leader(parents, i) != first)
                continue;
            Pieces pieces = i == first ? inputs[i].pieces : mapped(inputs[i], inputs[first]);
            snapToPrevious(pieces, group.pieces, tolerance(std::max(extent(pieces), extent(group.pieces))));
            if (!validPieces(pieces))
                return fail(QString("Obstacle %1 loses convexity or finite geometry at its coplanar seam.").arg(i + 1));
            if (i != first)
                group.ringOpening = group.ringOuter = 0;   // a joined region is no longer one annulus
            group.pieces += pieces;
        }
        for (int i = first; i < inputs.size(); ++i) {
            if (leader(parents, i) == first) {
                result[i] = group;
                result[i].halfThickness = inputs[i].halfThickness;
            }
        }
    }
    return result;
}
}
