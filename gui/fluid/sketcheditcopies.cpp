#include "sketchedit.h"
#include "sketchgeom.h"
#include <QHash>
#include <QSet>
#include <cmath>
#include <limits>

namespace Fluid {
namespace {
std::optional<Sketch> refused(QString *why, const QString &reason)
{
    if (why)
        *why = reason;
    return {};
}

struct CopyIds {
    qint64 point = 0;
    qint64 entity = 0;
    qint64 constraint = 0;
    explicit CopyIds(const Sketch &s)
    {
        for (const auto &p : s.points)
            point = std::max(point, qint64(p.id) + 1);
        for (const auto &e : s.entities)
            entity = std::max(entity, qint64(e.id) + 1);
        for (const auto &c : s.constraints)
            constraint = std::max(constraint, qint64(c.id) + 1);
    }
    bool room(qint64 points, qint64 entities, qint64 constraints) const
    {
        const qint64 end = qint64(std::numeric_limits<int>::max()) + 1;
        return point + points <= end && entity + entities <= end && constraint + constraints <= end;
    }
};

bool selection(const Sketch &s, const QVector<int> &entities, QVector<int> *points, QString *why)
{
    if (why)
        why->clear();
    if (!danglingReferences(s).isEmpty()) {
        if (why)
            *why = "Sketch has dangling references";
        return false;
    }
    if (entities.isEmpty()) {
        if (why)
            *why = "Select at least one entity";
        return false;
    }
    QSet<int> seen;
    for (int id : entities) {
        const auto *e = findEntity(s, id);
        if (!e || seen.contains(id)) {
            if (why)
                *why = "Selection contains a missing or duplicate entity";
            return false;
        }
        seen.insert(id);
        for (int point : entityPointIds(*e))
            if (!points->contains(point))
                points->append(point);
    }
    for (int id : *points) {
        const QPointF p = pointAt(s, id);
        if (!std::isfinite(p.x()) || !std::isfinite(p.y())) {
            if (why)
                *why = "Selection has a nonfinite point";
            return false;
        }
    }
    return true;
}

void addConstraint(Sketch &s, CopyIds &ids, ConstraintKind kind, const QVector<int> &refs, const QString &expression = {})
{
    SketchConstraint c;
    c.id = int(ids.constraint++);
    c.kind = kind;
    c.refs = refs;
    c.expression = expression;
    s.constraints.append(c);
}

SketchEntity remapped(SketchEntity e, const QHash<int, int> &points, int id)
{
    e.id = id;
    for (int *point : {&e.a, &e.b, &e.centre})
        if (*point >= 0)
            *point = points.value(*point);
    for (int &point : e.fit)
        point = points.value(point);
    for (int &point : e.handles)
        if (point >= 0)
            point = points.value(point);
    return e;
}

template<class Transform, class FixedTransform>
void internalConstraints(const Sketch &source, Sketch &out, CopyIds &ids, const QHash<int, int> &points, const QHash<int, int> &entities, Transform transform, FixedTransform fixedTransform)
{
    for (const auto &original : source.constraints) {
        SketchConstraint c = original;
        bool internal = true;
        for (int j = 0; j < c.refs.size(); ++j) {
            const auto &map = constraintRefIsPoint(c.kind, j) ? points : entities;
            if (!map.contains(c.refs[j])) {
                internal = false;
                break;
            }
            c.refs[j] = map.value(c.refs[j]);
        }
        if (!internal)
            continue;
        c.id = int(ids.constraint++);
        if (c.kind == ConstraintKind::Fixed)
            c.expression = fixedTransform(c.expression);
        if (c.label)
            c.label = transform(*c.label);
        out.constraints.append(c);
    }
}

std::optional<Sketch> finished(Sketch out, QString *why)
{
    if (!danglingReferences(out).isEmpty())
        return refused(why, "Copy would leave dangling references");
    for (const auto &p : out.points)
        if (!std::isfinite(p.x) || !std::isfinite(p.y))
            return refused(why, "Copy has nonfinite coordinates");
    return out;
}

double length(QPointF p)
{
    return std::hypot(p.x(), p.y());
}

double cross(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}

QString fixedCoordinates(QPointF p)
{
    return QString::number(p.x(), 'g', 17) + "," + QString::number(p.y(), 'g', 17);
}

// Use relative coordinates and check every sample. Translation does not
// change the scale-relative 1e-9 circle recognition tolerance.
bool circularLoop(const QVector<QPointF> &loop, QPointF *centre, double *radius)
{
    if (loop.size() < 8)
        return false;
    QPointF b;
    for (QPointF p : loop)
        if (length(p - loop.first()) > length(b))
            b = p - loop.first();
    QPointF c;
    for (QPointF p : loop)
        if (std::abs(cross(b, p - loop.first())) > std::abs(cross(b, c)))
            c = p - loop.first();
    const double determinant = 2 * cross(b, c);
    const double scale = length(b);
    if (!(scale > 0) || std::abs(determinant) <= scale * scale * 1e-12)
        return false;
    const double bb = QPointF::dotProduct(b, b);
    const double cc = QPointF::dotProduct(c, c);
    const QPointF local((bb * c.y() - cc * b.y()) / determinant,
                        (b.x() * cc - c.x() * bb) / determinant);
    *centre = loop.first() + local;
    *radius = length(local);
    if (!std::isfinite(*radius) || !(*radius > 0))
        return false;
    for (QPointF p : loop)
        if (std::abs(length(p - *centre) - *radius) > scale * 1e-9)
            return false;
    return true;
}
}

std::optional<Sketch> mirrorEntities(const Sketch &source, const QVector<int> &entities, int axis, QString *why)
{
    QVector<int> selectedPoints;
    if (!selection(source, entities, &selectedPoints, why))
        return {};
    const auto *axisEntity = findEntity(source, axis);
    if (!axisEntity || axisEntity->kind != EntityKind::Line)
        return refused(why, "Mirror axis must be an existing line");
    const QPointF origin = pointAt(source, axisEntity->a);
    const QPointF direction = pointAt(source, axisEntity->b) - origin;
    const double axisLength = length(direction);
    if (!(axisLength > 0) || !std::isfinite(axisLength))
        return refused(why, "Mirror axis is degenerate");
    const QPointF unit = direction / axisLength;
    double scale = axisLength;
    for (int id : selectedPoints)
        scale = std::max(scale, length(pointAt(source, id) - origin));
    QVector<int> copiedEntities;
    selectedPoints.clear();
    for (int id : entities) {
        const auto &entity = *findEntity(source, id);
        bool onAxis = entity.kind == EntityKind::Line || entity.kind == EntityKind::Spline;
        const auto pointIds = entityPointIds(entity);
        for (int point : pointIds)
            onAxis &= std::abs(cross(unit, pointAt(source, point) - origin)) <= scale * 1e-9;
        if (id == axis || onAxis)
            continue;
        copiedEntities.append(id);
        for (int point : pointIds)
            if (!selectedPoints.contains(point))
                selectedPoints.append(point);
    }
    Sketch out = source;
    CopyIds ids(out);
    if (!ids.room(selectedPoints.size(), copiedEntities.size(), selectedPoints.size() + copiedEntities.size()))
        return refused(why, "Sketch identity range exhausted");
    QHash<int, int> points;
    for (int id : selectedPoints) {
        const QPointF p = pointAt(source, id);
        const QPointF relative = p - origin;
        if (std::abs(cross(unit, relative)) <= scale * 1e-9) {
            points.insert(id, id);
            continue;
        }
        const QPointF reflected = origin + unit * (2 * QPointF::dotProduct(relative, unit)) - relative;
        const int copy = int(ids.point++);
        out.points.append({copy, reflected.x(), reflected.y()});
        points.insert(id, copy);
        addConstraint(out, ids, ConstraintKind::Symmetric, {id, copy, axis});
    }
    for (int id : copiedEntities) {
        const auto &original = *findEntity(source, id);
        SketchEntity copy = remapped(original, points, int(ids.entity++));
        if (copy.kind == EntityKind::Arc)
            std::swap(copy.a, copy.b);
        out.entities.append(copy);
        if (copy.kind == EntityKind::Circle)
            addConstraint(out, ids, ConstraintKind::Equal, {id, copy.id});
    }
    return finished(out, why);
}

std::optional<Sketch> rectangularPattern(const Sketch &source, const QVector<int> &entities, int n1, int n2, QPointF steps, const QString &dxExpression, const QString &dyExpression, QString *why)
{
    QVector<int> selectedPoints;
    if (!selection(source, entities, &selectedPoints, why))
        return {};
    if (n1 < 1 || n2 < 1 || !std::isfinite(steps.x()) || !std::isfinite(steps.y()) || dxExpression.trimmed().isEmpty() || dyExpression.trimmed().isEmpty())
        return refused(why, "Pattern needs positive counts, finite steps and step expressions");
    const qint64 copies = qint64(n1) * n2 - 1;
    Sketch out = source;
    CopyIds ids(out);
    if (copies > std::numeric_limits<int>::max() || !ids.room(copies * selectedPoints.size(), copies * entities.size(), copies * (2 * qint64(selectedPoints.size()) + entities.size() + source.constraints.size())))
        return refused(why, "Sketch identity range exhausted");
    for (int j = 0; j < n2; ++j)
        for (int i = 0; i < n1; ++i) {
            if (i == 0 && j == 0)
                continue;
            const QPointF delta(i * steps.x(), j * steps.y());
            const auto transform = [delta](QPointF p) { return p + delta; };
            const QString dx = QString::number(i) + "*(" + dxExpression + ")";
            const QString dy = QString::number(j) + "*(" + dyExpression + ")";
            // Index 0 in a direction is an alignment: the literal "0" is the
            // convention of sketchinfer.cpp, so no "0*(d)" label is drawn.
            const QString tieX = i == 0 ? QString("0") : dx;
            const QString tieY = j == 0 ? QString("0") : dy;
            const auto fixedTransform = [dx, dy](const QString &expression) {
                const auto xy = expression.split(',');
                if (xy.size() != 2)
                    return expression;
                return "(" + xy[0] + ")+(" + dx + "),(" + xy[1] + ")+(" + dy + ")";
            };
            QHash<int, int> points;
            QHash<int, int> copiedEntities;
            for (int id : selectedPoints) {
                const QPointF p = transform(pointAt(source, id));
                const int copy = int(ids.point++);
                points.insert(id, copy);
                out.points.append({copy, p.x(), p.y()});
                addConstraint(out, ids, ConstraintKind::HorizontalDistance, {id, copy}, tieX);
                addConstraint(out, ids, ConstraintKind::VerticalDistance, {id, copy}, tieY);
            }
            for (int id : entities) {
                const SketchEntity copy = remapped(*findEntity(source, id), points, int(ids.entity++));
                out.entities.append(copy);
                copiedEntities.insert(id, copy.id);
                if (copy.kind == EntityKind::Circle || copy.kind == EntityKind::Arc)
                    addConstraint(out, ids, ConstraintKind::Equal, {id, copy.id});
            }
            internalConstraints(source, out, ids, points, copiedEntities, transform, fixedTransform);
        }
    return finished(out, why);
}

std::optional<Sketch> circularPattern(const Sketch &source, const QVector<int> &entities, int centre, int count, double totalAngleDegrees, QString *why)
{
    QVector<int> selectedPoints;
    if (!selection(source, entities, &selectedPoints, why))
        return {};
    if (!findPoint(source, centre) || count < 1 || !std::isfinite(totalAngleDegrees))
        return refused(why, "Circular pattern needs an existing centre, positive count and finite angle");
    for (int id : entities)
        if (findEntity(source, id)->kind == EntityKind::Spline)
            return refused(why, "Circular pattern cannot apply Equal to a spline");
    const QPointF origin = pointAt(source, centre);
    const bool fullTurn = std::abs(totalAngleDegrees) == 360;
    const double interval = count == 1 ? 0 : totalAngleDegrees / (fullTurn ? count : count - 1);
    Sketch out = source;
    CopyIds ids(out);
    const qint64 copies = count - 1;
    if (!ids.room(copies * selectedPoints.size(), copies * entities.size(), copies * (entities.size() + source.constraints.size())))
        return refused(why, "Sketch identity range exhausted");
    for (int i = 1; i < count; ++i) {
        const double angle = std::remainder(interval * i, 360.0) * M_PI / 180;
        const auto transform = [origin, angle](QPointF p) {
            const QPointF relative = p - origin;
            return origin + QPointF(std::cos(angle) * relative.x() - std::sin(angle) * relative.y(),
                                    std::sin(angle) * relative.x() + std::cos(angle) * relative.y());
        };
        const auto fixedTransform = [origin, angle](const QString &expression) {
            const auto xy = expression.split(',');
            if (xy.size() != 2)
                return expression;
            const QString x = QString::number(origin.x(), 'g', 17);
            const QString y = QString::number(origin.y(), 'g', 17);
            const QString cosine = QString::number(std::cos(angle), 'g', 17);
            const QString sine = QString::number(std::sin(angle), 'g', 17);
            const QString rx = "((" + xy[0] + ")-(" + x + "))";
            const QString ry = "((" + xy[1] + ")-(" + y + "))";
            return "(" + x + ")+(" + cosine + ")*" + rx + "-(" + sine + ")*" + ry + ",(" + y + ")+(" + sine + ")*" + rx + "+(" + cosine + ")*" + ry;
        };
        QHash<int, int> points;
        QHash<int, int> copiedEntities;
        for (int id : selectedPoints) {
            const QPointF p = transform(pointAt(source, id));
            const int copy = int(ids.point++);
            points.insert(id, copy);
            out.points.append({copy, p.x(), p.y()});
        }
        for (int id : entities) {
            const SketchEntity copy = remapped(*findEntity(source, id), points, int(ids.entity++));
            out.entities.append(copy);
            copiedEntities.insert(id, copy.id);
            // R4 limitation: Equal preserves size; angular placement is free.
            addConstraint(out, ids, ConstraintKind::Equal, {id, copy.id});
        }
        internalConstraints(source, out, ids, points, copiedEntities, transform, fixedTransform);
    }
    return finished(out, why);
}

std::optional<Sketch> projectLoops(const Sketch &source, const QVector<QVector<QPointF>> &loops, QString *why)
{
    if (why)
        why->clear();
    if (!danglingReferences(source).isEmpty())
        return refused(why, "Sketch has dangling references");
    if (loops.isEmpty())
        return refused(why, "Project needs at least one loop");
    Sketch out = source;
    CopyIds ids(out);
    for (auto loop : loops) {
        if (loop.size() > 1 && loop.first() == loop.last())
            loop.removeLast();
        if (loop.size() < 3)
            return refused(why, "Projected loop needs at least three samples");
        for (int i = 0; i < loop.size(); ++i) {
            const QPointF p = loop[i];
            if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || p == loop[(i + 1) % loop.size()])
                return refused(why, "Projected loop has nonfinite or identical consecutive samples");
        }
        if (!ids.room(loop.size(), loop.size(), loop.size() + 1))
            return refused(why, "Sketch identity range exhausted");
        QPointF centre;
        double radius = 0;
        if (circularLoop(loop, &centre, &radius)) {
            const int point = int(ids.point++);
            out.points.append({point, centre.x(), centre.y()});
            SketchEntity circle;
            circle.id = int(ids.entity++);
            circle.kind = EntityKind::Circle;
            circle.centre = point;
            circle.radius = radius;
            circle.projected = true;
            out.entities.append(circle);
            addConstraint(out, ids, ConstraintKind::Fixed, {point}, fixedCoordinates(centre));
            addConstraint(out, ids, ConstraintKind::Radius, {circle.id}, QString::number(radius, 'g', 17));
            continue;
        }
        QVector<int> points;
        for (QPointF p : loop) {
            const int point = int(ids.point++);
            points.append(point);
            out.points.append({point, p.x(), p.y()});
            addConstraint(out, ids, ConstraintKind::Fixed, {point}, fixedCoordinates(p));
        }
        for (int i = 0; i < points.size(); ++i) {
            SketchEntity line;
            line.id = int(ids.entity++);
            line.kind = EntityKind::Line;
            line.a = points[i];
            line.b = points[(i + 1) % points.size()];
            line.projected = true;
            out.entities.append(line);
        }
    }
    return finished(out, why);
}
}

namespace Fluid {
std::optional<Sketch> projectPolylines(const Sketch &source, const QVector<QVector<QPointF>> &polylines, QString *why)
{
    QVector<QVector<QPointF>> loops, open;
    for (const auto &line : polylines)
        (line.size() > 2 && line.first() == line.last() ? loops : open).append(line);
    if (polylines.isEmpty())
        return refused(why, "Project found no edges");
    std::optional<Sketch> out = loops.isEmpty() ? std::optional<Sketch>(source) : projectLoops(source, loops, why);
    if (!out)
        return out;
    if (!danglingReferences(*out).isEmpty())
        return refused(why, "Sketch has dangling references");
    CopyIds ids(*out);
    for (const auto &line : open) {
        if (line.size() < 2)
            return refused(why, "Projected curve needs at least two samples");
        for (int i = 0; i < line.size(); ++i)
            if (!std::isfinite(line[i].x()) || !std::isfinite(line[i].y()) || (i > 0 && line[i] == line[i - 1]))
                return refused(why, "Projected curve has nonfinite or identical consecutive samples");
        if (!ids.room(line.size(), line.size(), line.size()))
            return refused(why, "Sketch identity range exhausted");
        QVector<int> points;
        for (QPointF p : line) {
            const int point = int(ids.point++);
            points.append(point);
            out->points.append({point, p.x(), p.y()});
            addConstraint(*out, ids, ConstraintKind::Fixed, {point}, fixedCoordinates(p));
        }
        for (int i = 0; i + 1 < points.size(); ++i) {
            SketchEntity segment;
            segment.id = int(ids.entity++);
            segment.kind = EntityKind::Line;
            segment.a = points[i];
            segment.b = points[i + 1];
            segment.projected = true;
            out->entities.append(segment);
        }
    }
    return finished(*out, why);
}
}
