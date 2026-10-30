// gui/fluid/sketchgeom.cpp
#include "sketchgeom.h"
#include <QSet>
#include <cmath>

namespace Fluid {

const SketchEntity *findEntity(const Sketch &s, int id)
{
    for (const auto &e : s.entities)
        if (e.id == id)
            return &e;
    return nullptr;
}

SketchEntity *findEntity(Sketch &s, int id)
{
    for (auto &e : s.entities)
        if (e.id == id)
            return &e;
    return nullptr;
}

const SketchPoint *findPoint(const Sketch &s, int id)
{
    for (const auto &p : s.points)
        if (p.id == id)
            return &p;
    return nullptr;
}

QPointF pointAt(const Sketch &s, int id)
{
    const SketchPoint *p = findPoint(s, id);
    if (!p)
        return QPointF(NAN, NAN);
    return QPointF(p->x, p->y);
}

QVector<int> entityPointIds(const SketchEntity &e)
{
    QVector<int> ids;
    auto add = [&ids](int id) {
        if (id >= 0 && !ids.contains(id))
            ids << id;
    };
    add(e.a);
    add(e.b);
    add(e.centre);
    for (int id : e.fit)
        add(id);
    for (int id : e.handles)
        add(id);
    return ids;
}

double arcSweep(const Sketch &s, const SketchEntity &e)
{
    if (e.kind == EntityKind::Circle || e.kind == EntityKind::Ellipse)
        return 2 * M_PI;
    const QPointF c = pointAt(s, e.centre);
    const QPointF a = pointAt(s, e.a) - c;
    const QPointF b = pointAt(s, e.b) - c;
    double sweep = std::atan2(b.y(), b.x()) - std::atan2(a.y(), a.x());
    if (sweep <= 0)
        sweep += 2 * M_PI;
    return sweep;
}

QVector<QPointF> entitySamples(const Sketch &s, const SketchEntity &e, int perPiece)
{
    QVector<QPointF> out;
    const int pieces = std::max(1, perPiece);
    if (e.kind == EntityKind::Line) {
        out << pointAt(s, e.a) << pointAt(s, e.b);
        return out;
    }
    if (e.kind == EntityKind::Spline) {
        const QVector<CubicSegment> segments = splineSegments(s, e);
        for (int k = 0; k < segments.size(); ++k)
            for (int i = k == 0 ? 0 : 1; i <= pieces; ++i)
                out << cubicPoint(segments[k], double(i) / pieces);
        return out;
    }
    const QPointF c = pointAt(s, e.centre);
    double start = 0;
    if (e.kind == EntityKind::Ellipse) {
        const QPointF axis = pointAt(s, e.a) - c;
        const double major = std::hypot(axis.x(), axis.y());
        if (!(major > 0)) return out;
        const QPointF u = axis / major, v(-u.y(), u.x());
        for (int i = 0; i <= 2*pieces; ++i) {
            const double angle = M_PI*i/pieces;
            out << c+u*(major*std::cos(angle))+v*(e.radius*std::sin(angle));
        }
        return out;
    }
    if (e.kind == EntityKind::Arc) {
        const QPointF a = pointAt(s, e.a) - c;
        start = std::atan2(a.y(), a.x());
    }
    const double sweep = arcSweep(s, e);
    const int count = 2 * pieces;
    for (int i = 0; i <= count; ++i) {
        const double t = start + sweep * i / count;
        out << c + QPointF(std::cos(t), std::sin(t)) * e.radius;
    }
    return out;
}

static int referenceCount(ConstraintKind k)
{
    if (k == ConstraintKind::Symmetric)
        return 3;
    if (k == ConstraintKind::Fixed || k == ConstraintKind::Horizontal || k == ConstraintKind::Vertical)
        return 1;
    if (k == ConstraintKind::Radius || k == ConstraintKind::Diameter)
        return 1;
    return 2;
}

// Entity kinds a reference of this constraint accepts; empty means any.
static QVector<EntityKind> acceptedKinds(ConstraintKind k, int index)
{
    const QVector<EntityKind> line = {EntityKind::Line};
    const QVector<EntityKind> round = {EntityKind::Arc, EntityKind::Circle, EntityKind::Ellipse};
    switch (k) {
    case ConstraintKind::Horizontal:
    case ConstraintKind::Vertical:
    case ConstraintKind::Parallel:
    case ConstraintKind::Perpendicular:
    case ConstraintKind::Collinear:
    case ConstraintKind::Angle:
        return line;
    case ConstraintKind::Radius:
    case ConstraintKind::Diameter:
    case ConstraintKind::Concentric:
        return round;
    case ConstraintKind::Midpoint:
    case ConstraintKind::Symmetric:
        return line;
    case ConstraintKind::PointOnEntity:
        if (index == 1)
            return {EntityKind::Line, EntityKind::Arc, EntityKind::Circle, EntityKind::Ellipse};
        return {};
    default:
        return {};
    }
}

QStringList danglingReferences(const Sketch &s)
{
    QStringList problems;
    QSet<int> points;
    for (const auto &p : s.points)
        points << p.id;
    auto missingPoint = [&](int id) {
        return !points.contains(id);
    };
    for (const auto &e : s.entities) {
        const QString name = "entity " + QString::number(e.id);
        if (e.kind == EntityKind::Line || e.kind == EntityKind::Arc) {
            if (missingPoint(e.a) || missingPoint(e.b))
                problems << name + " has a missing end point";
            else if (e.a == e.b)
                problems << name + " has identical end points";
        }
        if ((e.kind == EntityKind::Arc || e.kind == EntityKind::Circle || e.kind == EntityKind::Ellipse) && missingPoint(e.centre))
            problems << name + " has a missing centre";
        if (e.kind == EntityKind::Ellipse && missingPoint(e.a))
            problems << name + " has a missing axis point";
        if (e.kind == EntityKind::Spline) {
            bool ok = e.fit.size() >= 2 && e.handles.size() == e.fit.size();
            for (int id : e.fit)
                ok &= !missingPoint(id);
            for (int id : e.handles)
                ok &= id == -1 || !missingPoint(id);
            ok &= !e.fit.isEmpty() && e.a == e.fit.first() && e.b == e.fit.last();
            QSet<int> seen;
            const bool closed = e.a == e.b;
            for (int i = 0; i < e.fit.size(); ++i) {
                if (closed && i == e.fit.size() - 1)
                    continue;
                ok &= !seen.contains(e.fit[i]);
                seen.insert(e.fit[i]);
            }
            ok &= !closed || seen.size() >= 3;
            if (!ok)
                problems << name + " has missing or inconsistent fit or handle points";
        }
    }
    for (const auto &c : s.constraints) {
        const QString name = "constraint " + QString::number(c.id) + " (" + constraintName(c.kind) + ")";
        if (c.refs.size() != referenceCount(c.kind)) {
            problems << name + " has the wrong number of references";
            continue;
        }
        if(c.kind==ConstraintKind::Tangent||c.kind==ConstraintKind::Equal||c.kind==ConstraintKind::Concentric){
            bool ellipse=false;for(int id:c.refs){const auto *entity=findEntity(s,id);ellipse|=entity&&entity->kind==EntityKind::Ellipse;}
            if(ellipse){problems<<name+": not supported for ellipses yet";continue;}
        }
        for (int j = 0; j < c.refs.size(); ++j) {
            if (constraintRefIsPoint(c.kind, j)) {
                if (missingPoint(c.refs[j]))
                    problems << name + " refers to a missing point";
                continue;
            }
            const SketchEntity *e = findEntity(s, c.refs[j]);
            if (!e) {
                problems << name + " refers to a missing entity";
                continue;
            }
            const QVector<EntityKind> kinds = acceptedKinds(c.kind, j);
            if (!kinds.isEmpty() && !kinds.contains(e->kind))
                problems << name + " refers to an entity of the wrong kind";
        }
        if (c.kind == ConstraintKind::Equal || c.kind == ConstraintKind::Tangent) {
            const SketchEntity *a = findEntity(s, c.refs[0]);
            const SketchEntity *b = findEntity(s, c.refs[1]);
            if (a && b) {
                const bool firstRound = a->kind == EntityKind::Arc || a->kind == EntityKind::Circle;
                const bool secondRound = b->kind == EntityKind::Arc || b->kind == EntityKind::Circle;
                const bool bothLines = a->kind == EntityKind::Line && b->kind == EntityKind::Line;
                const bool spline = a->kind == EntityKind::Spline || b->kind == EntityKind::Spline;
                const bool valid = c.kind == ConstraintKind::Equal ? bothLines || (firstRound && secondRound) : spline || (!bothLines && (firstRound || secondRound));
                if (!valid)
                    problems << name + " refers to entities of incompatible kinds";
            }
        }
        if (c.kind == ConstraintKind::Curvature) {
            const SketchEntity *a = findEntity(s, c.refs[0]);
            const SketchEntity *b = findEntity(s, c.refs[1]);
            const bool spline = (a && a->kind == EntityKind::Spline) || (b && b->kind == EntityKind::Spline);
            if (!spline)
                problems << name + " needs a spline";
        }
    }
    return problems;
}
}
