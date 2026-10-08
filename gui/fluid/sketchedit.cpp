#include "sketchedit.h"
#include "sketchgeom.h"
#include <QSet>
#include <algorithm>
#include <cmath>

namespace Fluid {
namespace {
constexpr double eps = 1e-10;
constexpr double turn = 2 * M_PI;
struct Cut {
    double t;
    QVector<int> cutters;
};
struct Interval {
    double a;
    double b;
};
double cross(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}
double norm2(QPointF p)
{
    return QPointF::dotProduct(p, p);
}
double wrapped(double t)
{
    t = std::fmod(t, turn);
    if (t < 0)
        t += turn;
    if (turn - t <= eps)
        t = 0;
    return t;
}
bool round(const SketchEntity &e)
{
    return e.kind == EntityKind::Arc || e.kind == EntityKind::Circle;
}
double start(const Sketch &s, const SketchEntity &e)
{
    if (e.kind == EntityKind::Circle)
        return 0;
    const QPointF a = pointAt(s, e.a) - pointAt(s, e.centre);
    return std::atan2(a.y(), a.x());
}
double extent(const Sketch &s, const SketchEntity &e)
{
    return round(e) ? arcSweep(s, e) : 1;
}
double parameter(const Sketch &s, const SketchEntity &e, QPointF p)
{
    if (round(e)) {
        const QPointF delta = p - pointAt(s, e.centre);
        return wrapped(std::atan2(delta.y(), delta.x()) - start(s, e));
    }
    const QPointF d = pointAt(s, e.b) - pointAt(s, e.a);
    return QPointF::dotProduct(p - pointAt(s, e.a), d) / norm2(d);
}
QPointF position(const Sketch &s, const SketchEntity &e, double t)
{
    if (!round(e))
        return pointAt(s, e.a) + (pointAt(s, e.b) - pointAt(s, e.a)) * t;
    const double angle = start(s, e) + t;
    return pointAt(s, e.centre) + QPointF(std::cos(angle), std::sin(angle)) * e.radius;
}
// Analytic segment/ray intersections; parallel overlaps have no unique cut.
QVector<QPointF> lineLine(QPointF a, QPointF b, QPointF c, QPointF d, bool ray)
{
    const QPointF ab = b - a;
    const QPointF cd = d - c;
    const double det = cross(ab, cd);
    if (std::fabs(det) <= eps * std::sqrt(norm2(ab) * norm2(cd)))
        return {};
    const double t = cross(c - a, cd) / det;
    const double u = cross(c - a, ab) / det;
    if ((!ray && (t < -eps || t > 1 + eps)) || u < -eps || u > 1 + eps)
        return {};
    return {a + ab * t};
}
QVector<QPointF> lineCircle(QPointF a, QPointF b, QPointF centre, double radius, bool ray)
{
    QVector<QPointF> out;
    const QPointF d = b - a;
    const QPointF f = a - centre;
    const double aa = norm2(d);
    const double bb = QPointF::dotProduct(d, f);
    const double cc = norm2(f) - radius * radius;
    if (aa <= 0)
        return out;
    double discriminant = bb * bb - aa * cc;
    const double tolerance = eps * (bb * bb + std::fabs(aa * cc));
    if (discriminant < -tolerance)
        return out;
    discriminant = std::sqrt(std::max(0.0, discriminant));
    for (double t : {(-bb - discriminant) / aa, (-bb + discriminant) / aa})
        if (ray || (t >= -eps && t <= 1 + eps))
            out << a + d * t;
    return out;
}
QVector<QPointF> circleCircle(QPointF a, double ra, QPointF b, double rb)
{
    const QPointF d = b - a;
    const double length = std::sqrt(norm2(d));
    const double tolerance = eps * std::max(ra, rb);
    if (length <= tolerance || length > ra + rb + tolerance || length < std::fabs(ra - rb) - tolerance)
        return {};
    const double along = (ra * ra - rb * rb + length * length) / (2 * length);
    const double height = std::sqrt(std::max(0.0, ra * ra - along * along));
    const QPointF base = a + d * (along / length);
    const QPointF normal(-d.y() / length, d.x() / length);
    return {base + normal * height, base - normal * height};
}
QVector<Cut> intersections(const Sketch &s, const SketchEntity &target, bool extending = false)
{
    QVector<Cut> hits;
    const QVector<QPointF> ts = round(target) ? QVector<QPointF>{} : entitySamples(s, target);
    const int targetPieces = round(target) ? 1 : int(ts.size()) - 1;
    for (const auto &cutter : s.entities) {
        if (cutter.id == target.id)
            continue;
        const QVector<QPointF> cs = round(cutter) ? QVector<QPointF>{} : entitySamples(s, cutter);
        const int cutterPieces = round(cutter) ? 1 : int(cs.size()) - 1;
        for (int i = 0; i < targetPieces; ++i) {
            for (int j = 0; j < cutterPieces; ++j) {
                QVector<QPointF> points;
                if (round(target) && round(cutter))
                    points = circleCircle(pointAt(s, target.centre), target.radius, pointAt(s, cutter.centre), cutter.radius);
                else if (round(target))
                    points = lineCircle(cs[j], cs[j + 1], pointAt(s, target.centre), target.radius, false);
                else if (round(cutter))
                    points = lineCircle(ts[i], ts[i + 1], pointAt(s, cutter.centre), cutter.radius, extending);
                else
                    points = lineLine(ts[i], ts[i + 1], cs[j], cs[j + 1], extending);
                for (QPointF p : points) {
                    if (cutter.kind == EntityKind::Arc && parameter(s, cutter, p) > extent(s, cutter) + eps)
                        continue;
                    double t = round(target) ? parameter(s, target, p) : double(i);
                    if (!round(target)) {
                        const QPointF d = ts[i + 1] - ts[i];
                        if (norm2(d) <= 0)
                            continue;
                        t = (t + QPointF::dotProduct(p - ts[i], d) / norm2(d)) / targetPieces;
                    }
                    if (!extending && target.kind != EntityKind::Circle && (t <= eps || t >= extent(s, target) - eps))
                        continue;
                    hits.append(Cut{t, {cutter.id}});
                }
            }
        }
    }
    std::sort(hits.begin(), hits.end(), [](const Cut &a, const Cut &b) { return a.t < b.t; });
    QVector<Cut> out;
    for (const auto &hit : hits) {
        if (!out.isEmpty() && std::fabs(out.last().t - hit.t) <= eps) {
            for (int id : hit.cutters)
                if (!out.last().cutters.contains(id))
                    out.last().cutters << id;
        } else {
            out << hit;
        }
    }
    return out;
}
std::optional<Sketch> refuse(QString *why, const QString &message)
{
    if (why)
        *why = message;
    return {};
}
const SketchEntity *editable(const Sketch &s, int id, QString *why)
{
    if (why)
        why->clear();
    const auto *e = findEntity(s, id);
    if (!e) {
        refuse(why, "Entity not found");
        return nullptr;
    }
    if (e->kind == EntityKind::Spline) {
        refuse(why, "Break a spline at a fit point");
        return nullptr;
    }
    if (!danglingReferences(s).isEmpty()) {
        refuse(why, "Sketch has dangling references");
        return nullptr;
    }
    return e;
}
int nextPoint(const Sketch &s)
{
    int id = 0;
    for (const auto &p : s.points)
        id = std::max(id, p.id + 1);
    return id;
}
int nextEntity(const Sketch &s)
{
    int id = 0;
    for (const auto &e : s.entities)
        id = std::max(id, e.id + 1);
    return id;
}
int nextConstraint(const Sketch &s)
{
    int id = 0;
    for (const auto &c : s.constraints)
        id = std::max(id, c.id + 1);
    return id;
}
void constrain(Sketch &s, ConstraintKind kind, QVector<int> refs, int &id)
{
    SketchConstraint c;
    c.id = id++;
    c.kind = kind;
    c.refs = refs;
    s.constraints << c;
}
bool supportedCut(const Sketch &s, const Cut &cut)
{
    for (int id : cut.cutters)
        if (findEntity(s, id)->kind == EntityKind::Spline)
            return false;
    return true;
}
// Match the solver's implicit spline-end selection, preserving its point id.
std::optional<int> sharedSplineEnd(const Sketch &s, const SketchEntity &old, const SketchConstraint &c)
{
    if (c.kind != ConstraintKind::Tangent && c.kind != ConstraintKind::Curvature)
        return {};
    for (int i = 0; i < c.refs.size(); ++i) {
        if (c.refs[i] == old.id)
            continue;
        const auto *other = findEntity(s, c.refs[i]);
        if (!other || other->kind != EntityKind::Spline)
            continue;
        const QString selector = c.expression.split(',').value(i).trimmed();
        if (selector == "start" || selector == "end")
            continue;
        if (other->a == old.a || other->a == old.b)
            return other->a;
        if (other->b == old.a || other->b == old.b)
            return other->b;
    }
    return {};
}
void cleanup(Sketch &s, const SketchEntity &old, const QVector<SketchEntity> &pieces, int moved = -1)
{
    QSet<int> used;
    for (const auto &e : s.entities)
        for (int id : entityPointIds(e))
            used << id;
    s.points.erase(std::remove_if(s.points.begin(), s.points.end(), [&](const SketchPoint &p) { return !used.contains(p.id); }), s.points.end());
    QVector<SketchConstraint> keep;
    for (auto c : s.constraints) {
        bool drop = false;
        bool namesOld = false;
        for (int j = 0; j < c.refs.size(); ++j) {
            if (constraintRefIsPoint(c.kind, j))
                drop |= !used.contains(c.refs[j]);
            else
                namesOld |= c.refs[j] == old.id;
        }
        if (namesOld && (pieces.isEmpty() || (c.kind == ConstraintKind::Equal && old.kind == EntityKind::Line) || c.kind == ConstraintKind::Midpoint))
            drop = true;
        if (c.kind == ConstraintKind::Distance && (c.refs.contains(moved) || (c.refs.contains(old.a) && c.refs.contains(old.b))))
            drop = true;
        // A point-bearing relation follows the piece that retains that point.
        if (namesOld && !drop) {
            int home = old.id;
            for (int j = 0; j < c.refs.size(); ++j) {
                if (!constraintRefIsPoint(c.kind, j))
                    continue;
                for (const auto &piece : pieces)
                    if (entityPointIds(piece).contains(c.refs[j]))
                        home = piece.id;
            }
            const auto shared = sharedSplineEnd(s, old, c);
            if (shared) {
                bool found = false;
                for (const auto &piece : pieces)
                    if (piece.a == *shared || piece.b == *shared) {
                        home = piece.id;
                        found = true;
                        break;
                    }
                drop |= !found;
            }
            if (c.kind == ConstraintKind::PointOnEntity) {
                bool found = false;
                const QPointF p = pointAt(s, c.refs[0]);
                for (const auto &piece : pieces) {
                    const double t = parameter(s, piece, p);
                    if (t >= -eps && t <= extent(s, piece) + eps) {
                        home = piece.id;
                        found = true;
                        break;
                    }
                }
                drop |= !found;
            }
            for (int j = 0; j < c.refs.size(); ++j)
                if (!constraintRefIsPoint(c.kind, j) && c.refs[j] == old.id)
                    c.refs[j] = home;
        }
        if (!drop)
            keep << c;
    }
    s.constraints = keep;
}
std::optional<Sketch> replace(const Sketch &s, const SketchEntity &old, const QVector<Interval> &ranges, const QVector<Cut> &cuts, QString *why)
{
    Sketch after = s;
    after.entities.erase(std::remove_if(after.entities.begin(), after.entities.end(), [&](const SketchEntity &e) { return e.id == old.id; }), after.entities.end());
    int pointId = nextPoint(s);
    int entityId = nextEntity(s);
    int constraintId = nextConstraint(s);
    QVector<SketchEntity> pieces;
    QVector<QPair<double, int>> ends;
    QVector<QPair<int, Cut>> newCuts;
    auto end = [&](double t) -> int {
        if (old.kind != EntityKind::Circle && std::fabs(t) <= eps)
            return old.a;
        if (old.kind != EntityKind::Circle && std::fabs(t - extent(s, old)) <= eps)
            return old.b;
        for (const auto &entry : ends)
            if (std::fabs(entry.first - t) <= eps || (round(old) && std::fabs(wrapped(entry.first - t)) <= eps))
                return entry.second;
        const QPointF p = position(s, old, t);
        const int id = pointId++;
        after.points.append({id, p.x(), p.y()});
        ends.append({t, id});
        for (const auto &cut : cuts)
            if (std::fabs(cut.t - t) <= eps || (round(old) && std::fabs(wrapped(cut.t - t)) <= eps))
                newCuts.append({id, cut});
        return id;
    };
    for (const auto &range : ranges) {
        SketchEntity piece = old;
        piece.id = pieces.isEmpty() ? old.id : entityId++;
        if (round(old))
            piece.kind = EntityKind::Arc;
        piece.a = end(range.a);
        piece.b = end(range.b);
        pieces << piece;
        after.entities << piece;
    }
    for (const auto &entry : newCuts)
        if (!supportedCut(s, entry.second))
            return refuse(why, "Constrain a fit point instead");
    cleanup(after, old, pieces);
    for (int i = 1; i < pieces.size(); ++i) {
        constrain(after, round(old) ? ConstraintKind::Concentric : ConstraintKind::Collinear, {old.id, pieces[i].id}, constraintId);
        if (round(old))
            constrain(after, ConstraintKind::Equal, {old.id, pieces[i].id}, constraintId);
    }
    for (const auto &entry : newCuts)
        for (int cutter : entry.second.cutters)
            constrain(after, ConstraintKind::PointOnEntity, {entry.first, cutter}, constraintId);
    if (!danglingReferences(after).isEmpty())
        return refuse(why, "Edit would leave dangling references");
    return after;
}
std::optional<Sketch> split(const Sketch &s, int id, QPointF pick, QString *why, bool trimming)
{
    const auto *e = editable(s, id, why);
    if (!e)
        return {};
    const auto cuts = intersections(s, *e);
    if (cuts.isEmpty()) {
        if (trimming)
            return replace(s, *e, {}, {}, why);
        return refuse(why, "No intersections to break");
    }
    if (e->kind == EntityKind::Circle && cuts.size() < 2)
        return refuse(why, "A circle needs two intersections");
    double t = parameter(s, *e, pick);
    const double maximum = extent(s, *e);
    if (e->kind == EntityKind::Arc && t > maximum)
        t = norm2(pick - pointAt(s, e->a)) < norm2(pick - pointAt(s, e->b)) ? 0 : maximum;
    double low = 0;
    double high = maximum;
    for (const auto &cut : cuts) {
        if (cut.t <= t)
            low = cut.t;
        else {
            high = cut.t;
            break;
        }
    }
    QVector<Interval> ranges;
    if (e->kind == EntityKind::Circle) {
        if (t < cuts.first().t)
            low = cuts.last().t - turn;
        if (t >= cuts.last().t)
            high = cuts.first().t + turn;
        if (!trimming)
            ranges.append({low, high});
        ranges.append({high, low + turn});
    } else {
        if (low > eps)
            ranges.append({0, low});
        if (!trimming)
            ranges.append({low, high});
        if (high < maximum - eps)
            ranges.append({high, maximum});
    }
    return replace(s, *e, ranges, cuts, why);
}
}
QVector<double> curveIntersections(const Sketch &s, int id)
{
    QVector<double> out;
    const auto *e = findEntity(s, id);
    if (!e || !danglingReferences(s).isEmpty())
        return out;
    for (const auto &cut : intersections(s, *e))
        out << cut.t;
    return out;
}
std::optional<Sketch> trimEntity(const Sketch &s, int id, QPointF pick, QString *why)
{
    return split(s, id, pick, why, true);
}
std::optional<Sketch> breakEntity(const Sketch &s, int id, QPointF pick, QString *why)
{
    return split(s, id, pick, why, false);
}
std::optional<Sketch> extendEntity(const Sketch &s, int id, QPointF pick, QString *why)
{
    const auto *e = editable(s, id, why);
    if (!e)
        return {};
    if (e->kind == EntityKind::Circle)
        return refuse(why, "A circle has no end to extend");
    const bool first = norm2(pick - pointAt(s, e->a)) < norm2(pick - pointAt(s, e->b));
    const int endpoint = first ? e->a : e->b;
    QSet<int> linked = {endpoint};
    bool added = true;
    while (added) {
        added = false;
        for (const auto &constraint : s.constraints) {
            if (constraint.kind != ConstraintKind::Coincident)
                continue;
            if (!linked.contains(constraint.refs[0]) && !linked.contains(constraint.refs[1]))
                continue;
            for (int point : constraint.refs)
                if (!linked.contains(point)) {
                    linked << point;
                    added = true;
                }
        }
    }
    for (const auto &other : s.entities)
        if (other.id != id)
            for (int point : entityPointIds(other))
                if (linked.contains(point))
                    return refuse(why, "An end shared with another entity cannot be extended");
    const auto cuts = intersections(s, *e, true);
    const double maximum = extent(s, *e);
    std::optional<Cut> chosen;
    double best = INFINITY;
    for (auto cut : cuts) {
        if (e->kind == EntityKind::Arc && first)
            cut.t -= turn;
        if (e->kind == EntityKind::Arc && cut.t >= -eps && cut.t <= maximum + eps)
            continue;
        const double distance = first ? -cut.t : cut.t - maximum;
        if (distance <= eps || distance >= best)
            continue;
        if (e->kind == EntityKind::Arc && maximum + distance >= turn - eps)
            continue;
        best = distance;
        chosen = cut;
    }
    if (!chosen)
        return refuse(why, "No intersection beyond this end");
    if (!supportedCut(s, *chosen))
        return refuse(why, "Constrain a fit point instead");
    Sketch after = s;
    const QPointF p = position(s, *e, chosen->t);
    for (auto &point : after.points)
        if (point.id == endpoint) {
            point.x = p.x();
            point.y = p.y();
        }
    cleanup(after, *e, {*findEntity(after, id)}, endpoint);
    int constraintId = nextConstraint(s);
    for (int cutter : chosen->cutters)
        constrain(after, ConstraintKind::PointOnEntity, {endpoint, cutter}, constraintId);
    if (!danglingReferences(after).isEmpty())
        return refuse(why, "Edit would leave dangling references");
    return after;
}
}
