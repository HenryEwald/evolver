#include "sketchedit.h"
#include "sketchgeom.h"
#include <QSet>
#include <algorithm>
#include <cmath>

namespace Fluid {
namespace {
constexpr double eps = 1e-12;
double cross(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}
double length(QPointF p)
{
    return std::hypot(p.x(), p.y());
}
bool finite(QPointF p)
{
    return std::isfinite(p.x()) && std::isfinite(p.y());
}
std::optional<Sketch> refuse(QString *why, const QString &message)
{
    if (why)
        *why = message;
    return {};
}
struct Ids {
    int point = 0;
    int entity = 0;
    int constraint = 0;
    explicit Ids(const Sketch &s)
    {
        for (const auto &p : s.points)
            point = std::max(point, p.id + 1);
        for (const auto &e : s.entities)
            entity = std::max(entity, e.id + 1);
        for (const auto &c : s.constraints)
            constraint = std::max(constraint, c.id + 1);
    }
    int addPoint(Sketch &s, QPointF p)
    {
        const int id = point++;
        s.points.append({id, p.x(), p.y()});
        return id;
    }
    void constrain(Sketch &s, ConstraintKind kind, QVector<int> refs, const QString &expression = {})
    {
        SketchConstraint c;
        c.id = constraint++;
        c.kind = kind;
        c.refs = refs;
        c.expression = expression;
        s.constraints << c;
    }
};
struct Edge {
    SketchEntity source;
    bool reversed = false;
    int start() const
    {
        return reversed ? source.b : source.a;
    }
    int end() const
    {
        return reversed ? source.a : source.b;
    }
};
QVector<Edge> ordered(const Sketch &s, const QVector<int> &ids, bool reverse)
{
    QVector<Edge> edges{{*findEntity(s, ids.first()), reverse}};
    QSet<int> used{ids.first()};
    while (edges.size() < ids.size()) {
        const int end = edges.last().end();
        const SketchEntity *next = nullptr;
        for (int id : ids) {
            const auto *candidate = findEntity(s, id);
            if (!used.contains(id) && (candidate->a == end || candidate->b == end)) {
                if (next)
                    return {};
                next = candidate;
            }
        }
        if (!next)
            return {};
        edges.append({*next, next->b == end});
        used << next->id;
    }
    return edges;
}
struct Curve {
    QPointF a;
    QPointF b;
    QPointF centre;
    double radius = 0;
    bool line = false;
};
QVector<QPointF> intersections(const Curve &a, const Curve &b)
{
    if (a.line && b.line) {
        const QPointF da = a.b - a.a;
        const QPointF db = b.b - b.a;
        const double det = cross(da, db);
        if (std::fabs(det) <= eps * length(da) * length(db)) {
            if (length(a.b - b.a) <= eps * std::max({1.0, length(da), length(db)}))
                return {a.b};
            return {};
        }
        return {a.a + da * (cross(b.a - a.a, db) / det)};
    }
    if (a.line || b.line) {
        const Curve &line = a.line ? a : b;
        const Curve &circle = a.line ? b : a;
        const QPointF d = line.b - line.a;
        const double dd = QPointF::dotProduct(d, d);
        const double t = QPointF::dotProduct(circle.centre - line.a, d) / dd;
        const QPointF base = line.a + d * t;
        const double h2 = circle.radius * circle.radius - std::pow(length(base - circle.centre), 2);
        if (h2 < -eps * circle.radius * circle.radius)
            return {};
        const QPointF along = d * (std::sqrt(std::max(0.0, h2)) / std::sqrt(dd));
        return {base + along, base - along};
    }
    const QPointF d = b.centre - a.centre;
    const double n = length(d);
    if (n <= eps * std::max(a.radius, b.radius)) {
        if (length(a.b - b.a) <= eps * std::max(a.radius, b.radius))
            return {a.b};
        return {};
    }
    if (n > a.radius + b.radius || n < std::fabs(a.radius - b.radius))
        return {};
    const double t = (a.radius * a.radius - b.radius * b.radius + n * n) / (2 * n);
    const QPointF base = a.centre + d * (t / n);
    const double h = std::sqrt(std::max(0.0, a.radius * a.radius - t * t));
    const QPointF normal(-d.y() / n, d.x() / n);
    return {base + normal * h, base - normal * h};
}
}

std::optional<Sketch> filletCorner(const Sketch &s, int point, double radius, const QString &expression, QString *why)
{
    if (why)
        why->clear();
    if (!danglingReferences(s).isEmpty())
        return refuse(why, "Sketch has dangling references");
    if (!findPoint(s, point) || !finite(pointAt(s, point)))
        return refuse(why, "Corner point not found or not finite");
    if (!std::isfinite(radius) || radius <= 0 || expression.trimmed().isEmpty())
        return refuse(why, "Fillet needs a positive radius and expression");
    QVector<SketchEntity> lines;
    for (const auto &e : s.entities) {
        if (!entityPointIds(e).contains(point))
            continue;
        if (e.kind != EntityKind::Line)
            return refuse(why, "Corner must be shared by exactly two lines");
        lines << e;
    }
    if (lines.size() != 2)
        return refuse(why, "Corner must be shared by exactly two lines");
    const QPointF corner = pointAt(s, point);
    QVector<QPointF> directions;
    QVector<double> lengths;
    for (const auto &line : lines) {
        const QPointF delta = pointAt(s, line.a == point ? line.b : line.a) - corner;
        const double n = length(delta);
        if (!finite(delta) || n <= 0)
            return refuse(why, "Fillet needs nonzero finite lines");
        directions << delta / n;
        lengths << n;
    }
    const double dot = std::clamp(QPointF::dotProduct(directions[0], directions[1]), -1.0, 1.0);
    const double theta = std::acos(dot);
    if (theta <= eps || M_PI - theta <= eps)
        return refuse(why, "Fillet needs a noncollinear corner");
    const double d = radius / std::tan(theta / 2);
    if (!std::isfinite(d) || d >= lengths[0] || d >= lengths[1])
        return refuse(why, "Fillet tangent distance must be shorter than both lines");
    const QPointF bisector = directions[0] + directions[1];
    const QPointF centre = corner + bisector * (radius / (std::sin(theta / 2) * length(bisector)));
    const QPointF first = corner + directions[0] * d;
    const QPointF second = corner + directions[1] * d;
    if (!finite(centre) || !finite(first) || !finite(second))
        return refuse(why, "Fillet geometry is not finite");
    Sketch after = s;
    Ids ids(s);
    const int a = ids.addPoint(after, first);
    const int b = ids.addPoint(after, second);
    const int c = ids.addPoint(after, centre);
    for (int i = 0; i < 2; ++i) {
        auto *line = findEntity(after, lines[i].id);
        if (line->a == point)
            line->a = i == 0 ? a : b;
        else
            line->b = i == 0 ? a : b;
    }
    after.points.erase(std::remove_if(after.points.begin(), after.points.end(), [&](const SketchPoint &p) { return p.id == point; }), after.points.end());
    after.constraints.erase(std::remove_if(after.constraints.begin(), after.constraints.end(), [&](const SketchConstraint &constraint) {
        for (int j = 0; j < constraint.refs.size(); ++j)
            if (constraintRefIsPoint(constraint.kind, j) && constraint.refs[j] == point)
                return true;
        return false;
    }), after.constraints.end());
    SketchEntity arc;
    arc.id = ids.entity++;
    arc.kind = EntityKind::Arc;
    const bool ccw = cross(first - centre, second - centre) > 0;
    arc.a = ccw ? a : b;
    arc.b = ccw ? b : a;
    arc.centre = c;
    arc.radius = radius;
    after.entities << arc;
    for (const auto &source : lines) {
        const auto &line = *findEntity(after, source.id);
        const double side = cross(pointAt(after, line.b) - pointAt(after, line.a), centre - pointAt(after, line.a));
        ids.constrain(after, ConstraintKind::Tangent, {line.id, arc.id}, side < 0 ? "-" : "+");
    }
    ids.constrain(after, ConstraintKind::Radius, {arc.id}, expression);
    if (!danglingReferences(after).isEmpty())
        return refuse(why, "Fillet would leave dangling references");
    return after;
}

std::optional<Sketch> offsetChain(const Sketch &s, const QVector<int> &entities, double distance, QString *why)
{
    if (why)
        why->clear();
    if (!danglingReferences(s).isEmpty())
        return refuse(why, "Sketch has dangling references");
    if (entities.isEmpty() || !std::isfinite(distance))
        return refuse(why, "Offset needs a chain and finite distance");
    QSet<int> selected;
    for (int id : entities) {
        const auto *e = findEntity(s, id);
        if (!e || selected.contains(id))
            return refuse(why, "Offset selection has missing or duplicate entities");
        selected << id;
        if (e->kind == EntityKind::Spline)
            return refuse(why, "Splines cannot be offset");
        if (e->kind == EntityKind::Circle && entities.size() != 1)
            return refuse(why, "A circle must be offset alone");
        for (int point : entityPointIds(*e))
            if (!finite(pointAt(s, point)))
                return refuse(why, "Offset geometry is not finite");
        if (e->kind == EntityKind::Circle && (!std::isfinite(e->radius) || e->radius <= 0 || e->radius + distance <= 0 || !std::isfinite(e->radius + distance)))
            return refuse(why, "Offset radius must remain positive and finite");
    }
    QVector<Edge> edges = ordered(s, entities, false);
    if (edges.isEmpty())
        edges = ordered(s, entities, true);
    if (edges.isEmpty())
        return refuse(why, "Offset selection must be an unbranched connected chain");
    QSet<int> vertices;
    for (int i = 0; i < edges.size(); ++i) {
        if (edges[i].source.kind == EntityKind::Circle)
            break;
        if (vertices.contains(edges[i].start()))
            return refuse(why, "Offset selection must be an unbranched connected chain");
        vertices << edges[i].start();
        if (i == edges.size() - 1 && vertices.contains(edges[i].end()) && edges[i].end() != edges.first().start())
            return refuse(why, "Offset selection must be an unbranched connected chain");
    }
    QVector<Curve> curves;
    for (const auto &edge : edges) {
        const auto &e = edge.source;
        Curve curve;
        curve.line = e.kind == EntityKind::Line;
        if (curve.line) {
            const QPointF a = pointAt(s, edge.start());
            const QPointF b = pointAt(s, edge.end());
            const QPointF delta = b - a;
            const double n = length(delta);
            if (!std::isfinite(n) || n <= 0)
                return refuse(why, "Offset needs nonzero finite lines");
            const QPointF shift(-delta.y() * distance / n, delta.x() * distance / n);
            curve.a = a + shift;
            curve.b = b + shift;
        } else {
            curve.centre = pointAt(s, e.centre);
            // The signed distance moves every entity to the traversal's left:
            // a counter-clockwise arc shrinks by d, a clockwise one grows by d.
            // A lone circle has no traversal; positive d grows it.
            const double change = e.kind == EntityKind::Arc && !edge.reversed ? -distance : distance;
            curve.radius = e.radius + change;
            if (!std::isfinite(curve.radius) || curve.radius <= 0)
                return refuse(why, "Offset radius must remain positive and finite");
            if (e.kind == EntityKind::Arc) {
                const QPointF a = pointAt(s, edge.start()) - curve.centre;
                const QPointF b = pointAt(s, edge.end()) - curve.centre;
                if (length(a) <= 0 || length(b) <= 0)
                    return refuse(why, "Arc ends must differ from its centre");
                curve.a = curve.centre + a * (curve.radius / length(a));
                curve.b = curve.centre + b * (curve.radius / length(b));
            }
        }
        curves << curve;
    }
    const bool circle = edges.first().source.kind == EntityKind::Circle;
    const bool closed = !circle && edges.last().end() == edges.first().start();
    const int joins = closed ? edges.size() : edges.size() - 1;
    // Joined endpoints can temporarily coincide; intersect the original supports.
    const QVector<Curve> shiftedSupports = curves;
    for (int i = 0; i < joins; ++i) {
        const int j = (i + 1) % edges.size();
        const auto hits = intersections(shiftedSupports[i], shiftedSupports[j]);
        if (hits.isEmpty())
            return refuse(why, "Offset curves do not meet at a shared end");
        const QPointF corner = pointAt(s, edges[i].end());
        QPointF nearest = hits.first();
        for (QPointF hit : hits)
            if (length(hit - corner) < length(nearest - corner))
                nearest = hit;
        curves[i].b = nearest;
        curves[j].a = nearest;
    }
    for (int i = 0; i < edges.size(); ++i) {
        if (!curves[i].line)
            continue;
        const QPointF original = pointAt(s, edges[i].end()) - pointAt(s, edges[i].start());
        if (QPointF::dotProduct(curves[i].b - curves[i].a, original) <= 0)
            return refuse(why, "Offset would reverse an edge");
    }
    Sketch after = s;
    Ids ids(s);
    QVector<int> starts;
    for (const auto &curve : curves)
        if (!circle)
            starts << ids.addPoint(after, curve.a);
    int last = -1;
    if (!circle)
        last = closed ? starts.first() : ids.addPoint(after, curves.last().b);
    for (int i = 0; i < edges.size(); ++i) {
        SketchEntity copy = edges[i].source;
        copy.id = ids.entity++;
        copy.projected = false;
        if (!circle) {
            const int end = i + 1 < starts.size() ? starts[i + 1] : last;
            copy.a = edges[i].reversed ? end : starts[i];
            copy.b = edges[i].reversed ? starts[i] : end;
            if (!finite(curves[i].a) || !finite(curves[i].b) || length(curves[i].b - curves[i].a) <= 0)
                return refuse(why, "Offset would collapse an edge");
        }
        if (!curves[i].line) {
            copy.centre = ids.addPoint(after, curves[i].centre);
            copy.radius = curves[i].radius;
        }
        after.entities << copy;
        ids.constrain(after, curves[i].line ? ConstraintKind::Parallel : ConstraintKind::Concentric, {edges[i].source.id, copy.id});
    }
    if (!danglingReferences(after).isEmpty())
        return refuse(why, "Offset would leave dangling references");
    return after;
}
}
