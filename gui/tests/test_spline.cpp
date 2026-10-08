// gui/tests/test_spline.cpp
#include "unit.h"
#include "fluid/sketchgeom.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <cmath>
using namespace Fluid;

namespace {
double distance(QPointF a, QPointF b)
{
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

QPointF hermite(QPointF p0, QPointF p1, QPointF t0, QPointF t1, double t)
{
    const double h00 = 2 * t * t * t - 3 * t * t + 1;
    const double h10 = t * t * t - 2 * t * t + t;
    const double h01 = -2 * t * t * t + 3 * t * t;
    const double h11 = t * t * t - t * t;
    return p0 * h00 + t0 * h10 + p1 * h01 + t1 * h11;
}

Sketch splineSketch(bool closed, bool handle)
{
    Sketch s;
    s.id = "s";
    s.points = {{0, 0, 0}, {1, 4, 0}, {2, 4, 3}, {3, 0, 3}, {4, 1, 0}};
    SketchEntity e{0, EntityKind::Spline};
    e.fit = {0, 1, 2, 3};
    e.handles = {-1, handle ? 4 : -1, -1, -1};
    if (closed) {
        e.fit << 0;
        e.handles << -1;
    }
    e.a = e.fit.first();
    e.b = e.fit.last();
    s.entities = {e};
    return s;
}
}

UNIT_SUITE(spline)
{
    using Handles = QVector<std::optional<QPointF>>;
    for (int n : {2, 3, 5}) {
        QVector<QPointF> fit;
        for (int i = 0; i < n; ++i)
            fit << QPointF(2.0 * i, 0);
        const auto tangents = splineTangents(fit, Handles(n), false);
        bool chord = true;
        for (const QPointF &t : tangents)
            chord &= distance(t, QPointF(2, 0)) < 1e-15;
        u.check(chord, QString("collinear equally spaced tangents equal the chord step (%1 points)").arg(n));
    }
    {
        const QVector<QPointF> fit = {{0, 0}, {4, 1}, {8, 0}};
        Handles handles(3);
        handles[1] = QPointF(5, 1);
        const auto tangents = splineTangents(fit, handles, false);
        u.check(distance(tangents[1], QPointF(3, 0)) < 1e-15, "a handle sets T = 3 (H - P)");
        const auto segments = splineSegments(fit, handles, false);
        u.check(distance(segments[1].c0, QPointF(5, 1)) < 1e-15, "the handle is the outgoing Bezier control point");
        const QPointF expected = hermite(fit[1], fit[2], tangents[1], tangents[2], 0.37);
        u.check(distance(cubicPoint(segments[1], 0.37), expected) <= 1e-15, "Bezier form reproduces the Hermite curve");
        const double h = 1e-6;
        const QPointF numeric = (cubicPoint(segments[0], 0.5 + h) - cubicPoint(segments[0], 0.5 - h)) / (2 * h);
        u.check(distance(numeric, cubicDerivative(segments[0], 0.5)) < 1e-8, "cubic derivative matches a central difference");
        const QPointF second = (cubicDerivative(segments[0], 0.5 + h) - cubicDerivative(segments[0], 0.5 - h)) / (2 * h);
        u.check(distance(second, cubicSecond(segments[0], 0.5)) < 1e-6, "cubic second derivative matches a central difference");
    }
    {
        const QVector<QPointF> fit = {{0, 0}, {2, 0}, {2, 2}, {0, 2}, {0, 0}};
        const auto tangents = splineTangents(fit, Handles(5), true);
        u.check(distance(tangents[0], (fit[1] - fit[3]) / 2) < 1e-15, "closed tangents wrap at the start");
        u.check(distance(tangents[4], tangents[0]) < 1e-15, "closed tangents repeat at the closing point");
        Handles endpointHandles(5);
        endpointHandles[0] = QPointF(1, 0);
        auto withFirst = splineTangents(fit, endpointHandles, true);
        u.check(withFirst[0] == QPointF(3, 0) && withFirst[4] == tangents[4], "first handle overrides only the start tangent");
        endpointHandles[4] = QPointF(0, 2);
        const auto withBoth = splineTangents(fit, endpointHandles, true);
        u.check(withBoth[0] == QPointF(3, 0) && withBoth[4] == QPointF(0, 6), "distinct first and closing handles each set their tangent");
        endpointHandles[0] = std::nullopt;
        const auto withLast = splineTangents(fit, endpointHandles, true);
        u.check(withLast[0] == tangents[0] && withLast[4] == QPointF(0, 6), "closing handle overrides only the end tangent");
        const auto segments = splineSegments(fit, Handles(5), true);
        double area = 0;
        for (const auto &piece : segments)
            area += cubicAreaTerm(piece);
        double sampled = 0;
        const int steps = 20000;
        for (const auto &piece : segments)
            for (int i = 0; i < steps; ++i) {
                const QPointF a = cubicPoint(piece, double(i) / steps);
                const QPointF b = cubicPoint(piece, double(i + 1) / steps);
                sampled += (a.x() * b.y() - a.y() * b.x()) / 2;
            }
        u.check(std::fabs(area - sampled) <= 1e-7 * std::fabs(area), "exact Bezier area matches a fine polygon");
    }
    {
        const Sketch s = splineSketch(false, true);
        QString why;
        const auto back = Sketch::fromJson(s.toJson(), &why);
        u.check(back && why.isEmpty(), "open spline with a handle parses: " + why);
        u.check(back && QJsonDocument(back->toJson()).toJson() == QJsonDocument(s.toJson()).toJson(), "spline JSON round trip is byte identical");
        const Sketch closed = splineSketch(true, false);
        const auto closedBack = Sketch::fromJson(closed.toJson(), &why);
        u.check(closedBack && closedBack->entities[0].a == closedBack->entities[0].b, "closed spline round trip: " + why);
        const QByteArray plain = QJsonDocument(Sketch{}.toJson()).toJson();
        Sketch line;
        line.id = "l";
        line.points = {{0, 0, 0}, {1, 1, 0}};
        line.entities = {{0, EntityKind::Line, 0, 1}};
        const QByteArray lineJson = QJsonDocument(line.toJson()).toJson();
        u.check(!lineJson.contains("fit") && !lineJson.contains("handles") && !lineJson.contains("projected") && !plain.contains("fit"), "non-spline entities add no new JSON keys");
        auto bad = s;
        bad.entities[0].fit = {0};
        bad.entities[0].handles = {-1};
        u.check(!Sketch::fromJson(bad.toJson(), &why) && why.contains("two"), "fit size below two refused");
        bad = s;
        bad.entities[0].handles[0] = 99;
        u.check(!Sketch::fromJson(bad.toJson(), &why) && why.contains("handle"), "missing handle point refused");
        for (const QString &key : {QString("fit"), QString("handles")}) {
            auto json = s.toJson();
            auto entities = json["entities"].toArray();
            auto entity = entities[0].toObject();
            entity.remove(key);
            entities[0] = entity;
            json["entities"] = entities;
            u.check(!Sketch::fromJson(json, &why) && why.contains("arrays"), "missing spline array refused: " + key);
        }
        bad = s;
        bad.entities[0].handles.removeLast();
        u.check(!Sketch::fromJson(bad.toJson(), &why) && why.contains("handle"), "handle count refused");
        bad = s;
        bad.entities[0].fit[1] = 99;
        u.check(!Sketch::fromJson(bad.toJson(), &why) && why.contains("fit"), "missing fit point refused");
        bad = s;
        bad.entities[0].b = 1;
        u.check(!Sketch::fromJson(bad.toJson(), &why) && why.contains("ends"), "spline ends must match the fit points");
        bad = s;
        bad.entities[0].fit = {0, 1, 0};
        bad.entities[0].handles = {-1, -1, -1};
        bad.entities[0].a = 0;
        bad.entities[0].b = 0;
        u.check(!Sketch::fromJson(bad.toJson(), &why) && why.contains("three"), "a closed spline needs three distinct points");
        bad = s;
        bad.entities[0].fit = {0, 1, 1, 3};
        u.check(!Sketch::fromJson(bad.toJson(), &why) && why.contains("repeats"), "a repeated fit point is refused");
        auto projected = line;
        projected.entities[0].projected = true;
        const auto projectedBack = Sketch::fromJson(projected.toJson(), &why);
        u.check(projectedBack && projectedBack->entities[0].projected, "projected flag round trips");
    }
    {
        const Sketch s = splineSketch(false, true);
        const auto samples = entitySamples(s, s.entities[0], 16);
        u.check(samples.size() == 3 * 16 + 1, "spline samples: one shared point between pieces");
        u.check(distance(samples.first(), QPointF(0, 0)) < 1e-15 && distance(samples.last(), QPointF(0, 3)) < 1e-15, "spline samples start and end at the fit ends");
        u.check(entityPointIds(s.entities[0]) == QVector<int>({0, 3, 1, 2, 4}), "entity point ids include fit and handle points once");
        u.check(danglingReferences(s).isEmpty(), "a consistent spline sketch has no dangling references");
        auto broken = s;
        broken.points.removeIf([](const SketchPoint &p) {
            return p.id == 2;
        });
        u.check(danglingReferences(broken).size() == 1, "a missing fit point is a dangling reference");
        auto curvature = s;
        curvature.constraints = {{0, ConstraintKind::Curvature, {0}, "end,start,+"}};
        u.check(danglingReferences(curvature).join(';').contains("number of references"), "a curvature constraint with one ref is reported");
        Sketch lines;
        lines.points = {{0, 0, 0}, {1, 1, 0}, {2, 0, 1}};
        lines.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Circle, -1, -1, 2, 1}};
        lines.constraints = {{0, ConstraintKind::Horizontal, {1}, {}}, {1, ConstraintKind::Radius, {0}, "1"}};
        u.check(danglingReferences(lines).size() == 2, "constraints on the wrong entity kind are reported");
        lines.constraints = {{0, ConstraintKind::Equal, {0, 1}, {}}};
        u.check(danglingReferences(lines).size() == 1, "mixed line/circle Equal is incompatible");
        lines.entities.append({2, EntityKind::Line, 1, 2});
        lines.constraints = {{0, ConstraintKind::Tangent, {0, 2}, {}}};
        u.check(danglingReferences(lines).size() == 1, "line/line Tangent is incompatible");
        lines.constraints = {{0, ConstraintKind::Equal, {0, 2}, {}}, {1, ConstraintKind::Tangent, {0, 1}, {}}};
        u.check(danglingReferences(lines).isEmpty(), "line Equal and line/circle Tangent remain valid");
        u.check(entitySamples(lines, lines.entities[1], 8).size() == 17, "circle samples are closed");
    }
}
