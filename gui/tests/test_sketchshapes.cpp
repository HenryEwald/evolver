// gui/tests/test_sketchshapes.cpp
#include "unit.h"
#include "fluid/sketchcontroller.h"
#include "fluid/sketchgeom.h"
#include "fluid/profiles.h"
#include <cmath>
using namespace Fluid;

namespace {
struct Harness {
    FluidDesign design = FluidDesign::empty();
    Sketch latest;
    int commits = 0;
    QStringList what;
    SketchController controller;
    static Sketch origin()
    {
        Sketch s;
        s.points = {{0, 0, 0}};
        s.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}};
        return s;
    }
    Harness(Sketch initial = origin())
        : controller(initial,
                     [this](const NewParameters &extra) {
                         FluidDesign d = design;
                         for (const auto &p : extra)
                             d.parameters.append({Authoring::newAuthorId(), p.first, p.second, false});
                         return Evaluator(d);
                     },
                     [this](const Sketch &s, const QString &text, int, const NewParameters &) {
                         latest = s;
                         ++commits;
                         what << text;
                     })
    {
        controller.setPixelsPerUnit(10);
    }
    void click(QPointF p)
    {
        controller.move(p, Qt::NoModifier);
        controller.press(p, Qt::NoModifier);
        controller.release(p, Qt::NoModifier);
    }
    int count(EntityKind kind, bool constructionOnly = false) const
    {
        int n = 0;
        for (const auto &e : latest.entities)
            n += e.kind == kind && (!constructionOnly || e.construction);
        return n;
    }
    bool has(ConstraintKind kind) const
    {
        for (const auto &c : latest.constraints)
            if (c.kind == kind)
                return true;
        return false;
    }
    bool consistent() const
    {
        Sketch probe = latest;
        const auto result = solve(probe, Evaluator(design));
        return danglingReferences(latest).isEmpty() && result.status != SketchStatus::Conflicting;
    }
};

double distance(QPointF a, QPointF b)
{
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}
}

UNIT_SUITE(sketchShapes)
{
    u.check(sketchToolNames().size() == int(SketchTool::Ellipse) + 1, "every tool has a ribbon name");
    {
        Harness h;
        h.controller.setTool(SketchTool::CentreRectangle);
        h.click({0, 0});
        h.controller.move({20, 10}, Qt::NoModifier);
        u.check(h.controller.view().pendingLines.size() == 4 && h.controller.view().inputs.size() == 2, "centre rectangle previews with width and height boxes");
        u.check(h.controller.setInput(0, "40") && h.controller.setInput(1, "20"), "typed width and height accepted");
        u.check(h.controller.key(Qt::Key_Return, Qt::NoModifier), "Enter commits the typed centre rectangle");
        u.check(h.commits == 1 && h.count(EntityKind::Line) == 6 && h.count(EntityKind::Line, true) == 2, "four sides and two construction diagonals");
        Sketch solved = h.latest;
        const auto result = solve(solved, Evaluator(h.design));
        u.check(result.status == SketchStatus::FullyConstrained, "centre rectangle on the origin with typed sizes is fully constrained");
        double xmin = 1e9, xmax = -1e9, ymin = 1e9, ymax = -1e9;
        for (const auto &p : solved.points) {
            xmin = std::min(xmin, p.x);
            xmax = std::max(xmax, p.x);
            ymin = std::min(ymin, p.y);
            ymax = std::max(ymax, p.y);
        }
        u.near(xmax - xmin, 40, 1e-12, "centre rectangle width");
        u.near(ymax - ymin, 20, 1e-12, "centre rectangle height");
        u.near(xmin + xmax, 0, 1e-12, "centre rectangle centred in x");
        u.check(h.consistent(), "centre rectangle leaves no dangling refs");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Circle2);
        h.click({2, 0});
        h.click({10, 0});
        u.check(h.commits == 1 && h.count(EntityKind::Circle) == 1, "two-point circle drawn");
        const auto &c = h.latest.entities[0];
        u.near(c.radius, 4, 1e-12, "two-point circle radius is half the chord");
        u.check(distance(pointAt(h.latest, c.centre), {6, 0}) < 1e-12, "two-point circle centre at the midpoint");
        u.check(h.consistent(), "two-point circle is consistent");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Circle3);
        h.click({5, 0});
        h.click({0, 5});
        h.click({-5, 0});
        u.check(h.commits == 1 && h.count(EntityKind::Circle) == 1, "three-point circle drawn");
        u.near(h.latest.entities[0].radius, 5, 1e-12, "three-point circle radius");
        u.check(distance(pointAt(h.latest, h.latest.entities[0].centre), {0, 0}) < 1e-12, "three-point circle centre");
        u.check(h.consistent(), "three-point circle is consistent");
        Harness collinear;
        collinear.controller.setTool(SketchTool::Circle3);
        collinear.click({1, 1});
        collinear.click({2, 2});
        collinear.click({3, 3});
        u.check(collinear.commits == 0 && !collinear.controller.view().message.isEmpty(), "collinear points refused with a message");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Arc3);
        h.click({5, 0});
        h.click({-5, 0});
        h.click({0, -5});
        u.check(h.commits == 1 && h.count(EntityKind::Arc) == 1, "three-point arc drawn");
        const auto &arc = h.latest.entities[0];
        u.check(distance(pointAt(h.latest, arc.a), {-5, 0}) < 1e-12 && distance(pointAt(h.latest, arc.b), {5, 0}) < 1e-12, "arc through the lower point runs counterclockwise from the left end");
        u.near(arcSweep(h.latest, arc), M_PI, 1e-12, "three-point arc sweep");
        u.check(h.consistent(), "three-point arc is consistent");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.click({10, 0});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.controller.setTool(SketchTool::TangentArc);
        h.click({10, 0});
        h.click({10, 10});
        u.check(h.commits == 2 && h.count(EntityKind::Arc) == 1, "tangent arc drawn from the end of a line");
        const SketchEntity *arc = nullptr;
        for (const auto &e : h.latest.entities)
            if (e.kind == EntityKind::Arc)
                arc = &e;
        u.check(arc && distance(pointAt(h.latest, arc->centre), {10, 5}) < 1e-12 && std::fabs(arc->radius - 5) < 1e-12, "tangent arc centre and radius");
        u.check(h.has(ConstraintKind::Tangent) && h.consistent(), "tangent arc carries a tangent constraint");
        Sketch probe = h.latest;
        u.check(solve(probe, Evaluator(h.design)).status != SketchStatus::Redundant, "a tangent arc is not Redundant");
        Harness off;
        off.controller.setTool(SketchTool::TangentArc);
        off.click({3, 3});
        u.check(off.commits == 0 && off.controller.view().message.contains("tangent arc"), "a tangent arc must start on a curve end");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.click({10, 0});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.controller.setTool(SketchTool::Point);
        h.click({5, 0.05});
        u.check(h.commits == 2 && h.latest.points.size() == 3, "point tool adds one point");
        u.check(h.has(ConstraintKind::Midpoint) && h.consistent(), "a point on a midpoint snap infers Midpoint and is consistent");
        h.click({5, 0});
        u.check(h.commits == 2 && h.controller.view().message.contains("already"), "no point on top of an existing point");
    }
    {
        Harness h(Sketch{});
        h.controller.setTool(SketchTool::Polygon);
        h.click({0, 0});
        h.controller.move({6, 0}, Qt::NoModifier);
        u.check(h.controller.view().pendingLines.size() == 6, "polygon previews six sides by default");
        h.click({6, 0});
        u.check(h.commits == 1 && h.count(EntityKind::Line) == 6 && h.count(EntityKind::Circle, true) == 1, "hexagon with a construction circumcircle");
        Sketch solved = h.latest;
        const auto result = solve(solved, Evaluator(h.design));
        bool onCircle = true;
        for (const auto &e : solved.entities)
            if (e.kind == EntityKind::Line)
                onCircle &= std::fabs(std::hypot(pointAt(solved, e.a).x(), pointAt(solved, e.a).y()) - 6) < 1e-12;
        u.check(onCircle, "hexagon vertices on the circle");
        u.check(result.status == SketchStatus::UnderConstrained && result.freedoms == 4, QString("hexagon keeps centre, radius and rotation free (%1)").arg(result.freedoms));
        Harness typed;
        typed.controller.setTool(SketchTool::Polygon);
        typed.click({0, 0});
        typed.controller.move({4, 0}, Qt::NoModifier);
        u.check(typed.controller.setInput(0, "5") && typed.controller.key(Qt::Key_Return, Qt::NoModifier), "typed side count commits");
        u.check(typed.count(EntityKind::Line) == 5, "pentagon from the typed count");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Slot);
        h.click({0, 0});
        h.click({20, 0});
        h.click({10, 3});
        u.check(h.commits == 1 && h.count(EntityKind::Arc) == 2 && h.count(EntityKind::Line) == 3, "slot: two lines, two arcs, a construction centre line");
        Sketch solved = h.latest;
        const auto result = solve(solved, Evaluator(h.design));
        u.check(result.status != SketchStatus::Conflicting && result.residual < 1e-12, "slot solves");
        for (const auto &e : solved.entities)
            if (e.kind == EntityKind::Arc)
                u.near(e.radius, 3, 1e-12, "slot arc radius is half the width");
        for (const auto &entity : solved.entities)
            if (entity.kind == EntityKind::Line && entity.construction)
                u.near(distance(pointAt(solved, entity.a), pointAt(solved, entity.b)), 20, 1e-12, "slot centre-to-centre length is exact");
        int tangents = 0;
        int equals = 0;
        for (const auto &c : h.latest.constraints) {
            tangents += c.kind == ConstraintKind::Tangent;
            equals += c.kind == ConstraintKind::Equal;
        }
        u.check(tangents == 4 && equals == 1, "slot keeps four Tangent constraints and Equal arcs");
        double xmin = INFINITY;
        double xmax = -INFINITY;
        double ymin = INFINITY;
        double ymax = -INFINITY;
        for (const auto &entity : solved.entities) {
            if (entity.construction)
                continue;
            for (const auto &point : entitySamples(solved, entity)) {
                xmin = std::min(xmin, point.x());
                xmax = std::max(xmax, point.x());
                ymin = std::min(ymin, point.y());
                ymax = std::max(ymax, point.y());
            }
        }
        u.near(xmax - xmin, 26, 1e-12, "slot overall length is exact");
        u.near(ymax - ymin, 6, 1e-12, "slot width is exact");
        QStringList errors;
        u.check(profiles(solved, &errors).size() == 1 && errors.isEmpty(), "a slot is one closed profile");

        u.check(result.status == SketchStatus::UnderConstrained && result.freedoms == 3, QString("slot from a fixed origin keeps far centre and radius free (%1)").arg(result.freedoms));
    }
    {
        // Free centres: independent count is 2 centres x 2 + 1 radius = 5.
        Harness h(Sketch{});
        h.controller.setTool(SketchTool::Slot);
        h.click({0, 0});
        h.click({20, 0});
        h.click({10, 3});
        Sketch solved = h.latest;
        const auto result = solve(solved, Evaluator(h.design));
        u.check(result.status == SketchStatus::UnderConstrained, QString("a fresh slot is neither Redundant nor Conflicting (%1)").arg(sketchStatusName(result.status)));
        u.check(result.freedoms == 5, QString("slot freedoms are centres plus radius (%1)").arg(result.freedoms));
        u.check(result.residual < 1e-12 && danglingReferences(h.latest).isEmpty(), "slot residual and references are clean");
        // Drag one end of the far arc and keep tangent and equal relations.
        int arcId = -1;
        int farCentre = -1;
        for (const auto &e : solved.entities)
            if (e.kind == EntityKind::Arc && distance(pointAt(solved, e.centre), {20, 0}) < 1e-9) {
                arcId = e.id;
                farCentre = e.centre;
            }
        u.check(arcId >= 0, "far arc found");
        const auto dragged = solveDrag(solved, Evaluator(h.design), farCentre, QPointF(25, 8));
        u.check(dragged.status != SketchStatus::Conflicting && dragged.status != SketchStatus::Redundant && dragged.residual < 1e-12, "slot drag solves cleanly");
        double radius = -1;
        for (const auto &e : solved.entities) {
            if (e.kind != EntityKind::Arc)
                continue;
            if (radius < 0)
                radius = e.radius;
            u.near(e.radius, radius, 1e-12, "equal radii hold after a drag");
        }
        for (const auto &line : solved.entities) {
            if (line.kind != EntityKind::Line || line.construction)
                continue;
            for (const auto &arc : solved.entities) {
                if (arc.kind != EntityKind::Arc)
                    continue;
                const QPointF a = pointAt(solved, line.a);
                const QPointF b = pointAt(solved, line.b);
                const QPointF c = pointAt(solved, arc.centre);
                const double len = distance(a, b);
                const double dist = std::fabs((b.x() - a.x()) * (a.y() - c.y()) - (a.x() - c.x()) * (b.y() - a.y())) / len;
                u.near(dist, arc.radius, 1e-12, "line stays tangent after a drag");
            }
        }
    }
    {
        // The Width box sits beside the gesture, off the segment from the second click to the cursor.
        for (QPointF cursor : {QPointF(10, 3), QPointF(10, -3), QPointF(21, 2), QPointF(19, -0.5), QPointF(35, 1)}) {
            Harness h(Sketch{});
            h.controller.setTool(SketchTool::Slot);
            h.click({0, 0});
            h.click({20, 0});
            h.controller.move(cursor, Qt::NoModifier);
            const SketchInput *width = nullptr;
            for (const auto &input : h.controller.view().inputs)
                if (input.kind == SketchInputKind::Width)
                    width = &input;
            u.check(width != nullptr, "slot offers a Width box");
            if (!width)
                continue;
            const QPointF a(20, 0);
            const QPointF ab = cursor - a;
            const double l2 = ab.x() * ab.x() + ab.y() * ab.y();
            double t = l2 > 0 ? ((width->anchor.x() - a.x()) * ab.x() + (width->anchor.y() - a.y()) * ab.y()) / l2 : 0;
            t = std::max(0.0, std::min(1.0, t));
            const QPointF nearest = a + ab * t;
            u.check(distance(nearest, width->anchor) > 12 / 10.0, QString("Width box anchor clear of the cursor path (%1)").arg(distance(nearest, width->anchor)));
        }
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Spline);
        h.click({0, 0});
        h.click({5, 4});
        h.click({10, 0});
        u.check(h.commits == 0 && h.controller.view().pendingLines.size() > 2, "spline previews while picking fit points");
        u.check(h.controller.key(Qt::Key_Return, Qt::NoModifier), "Enter finishes an open spline");
        u.check(h.commits == 1 && h.count(EntityKind::Spline) == 1, "open spline committed");
        const auto &spline = h.latest.entities[0];
        u.check(spline.fit.size() == 3 && spline.a != spline.b && spline.fit.first() == 0, "open spline starts on the origin point");
        Harness closed;
        closed.controller.setTool(SketchTool::Spline);
        closed.click({0, 0});
        closed.click({10, 0});
        closed.click({10, 10});
        closed.click({0.02, 0.02});
        u.check(closed.commits == 1 && closed.latest.entities[0].a == closed.latest.entities[0].b, "a click on the first fit point closes the spline");
        QStringList errors;
        u.check(profiles(closed.latest, &errors).size() == 1, "a closed spline is a profile");
        Harness cancelled;
        cancelled.controller.setTool(SketchTool::Spline);
        cancelled.click({1, 1});
        cancelled.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(cancelled.commits == 0 && cancelled.latest.entities.isEmpty(), "Esc with one fit point commits nothing");
        Harness escaped;
        escaped.controller.setTool(SketchTool::Spline);
        escaped.click({1, 1});
        escaped.click({4, 2});
        escaped.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(escaped.commits == 1 && escaped.count(EntityKind::Spline) == 1, "Esc with two fit points finishes the spline");
    }
    {
        for (SketchTool tool : {SketchTool::Circle2, SketchTool::Circle3}) {
            Sketch initial;
            initial.points = {{0, 5, 0}, {1, -5, 0}, {2, 0, 5}};
            Harness h(initial);
            h.controller.setTool(tool);
            h.click({5, 0});
            h.click({-5, 0});
            if (tool == SketchTool::Circle3)
                h.click({0, 5});
            int incidence = 0;
            for (const auto &constraint : h.latest.constraints)
                incidence += constraint.kind == ConstraintKind::PointOnEntity;
            u.check(h.commits == 1 && incidence == (tool == SketchTool::Circle2 ? 2 : 3) && h.consistent(), "circle snapped existing points have incidence constraints and solve consistently");
        }
        Sketch line;
        line.points = {{0, 0, 0}, {1, 20, 0}};
        line.entities = {{0, EntityKind::Line, 0, 1}};
        Harness h(line);
        h.controller.setTool(SketchTool::Point);
        h.click({4, 0.05});
        u.check(h.commits == 1 && h.has(ConstraintKind::PointOnEntity) && h.consistent(), "Point on-curve snap infers incidence and solves consistently");
        u.check(distance(pointAt(h.latest, 2), {4, 0}) < 1e-12, "on-curve Point exact geometry");
    }
    {
        for (SketchTool tool : {SketchTool::CentreRectangle, SketchTool::Circle2, SketchTool::Circle3, SketchTool::Arc3, SketchTool::TangentArc, SketchTool::Point, SketchTool::Polygon, SketchTool::Slot}) {
            Sketch initial;
            if (tool == SketchTool::TangentArc) {
                initial.points = {{0, 0, 0}, {1, 10, 0}};
                initial.entities = {{0, EntityKind::Line, 0, 1}};
            }
            Harness h(initial);
            h.controller.setTool(tool);
            if (tool != SketchTool::Point)
                h.click(tool == SketchTool::TangentArc ? QPointF(10, 0) : QPointF(5, 5));
            h.controller.key(Qt::Key_Escape, Qt::NoModifier);
            u.check(h.commits == 0 && h.controller.sketch().toJson() == initial.toJson() && h.controller.view().pendingLines.isEmpty() && h.controller.view().pendingCurves.isEmpty(), "Esc cancels create gesture without an edit: " + QString::number(int(tool)));
        }
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Spline);
        h.click({0, 0});
        h.click({5, 4});
        h.click({5, 4});
        u.check(h.commits == 1 && h.latest.entities[0].fit.size() == 2 && h.consistent(), "clicking the last fit point finishes an open spline");
        Sketch existing;
        existing.id = "existing";
        existing.points = {{0, 0, 0}, {1, 5, 4}, {2, 10, 0}, {3, 15, 4}};
        Harness repeated(existing);
        repeated.controller.setTool(SketchTool::Spline);
        for (QPointF point : {QPointF(0, 0), QPointF(5, 4), QPointF(10, 0), QPointF(5, 4), QPointF(15, 4)})
            repeated.click(point);
        repeated.controller.key(Qt::Key_Return, Qt::NoModifier);
        QString why;
        const auto back = Sketch::fromJson(repeated.latest.toJson(), &why);
        u.check(repeated.commits == 1 && back && back->entities[0].fit == QVector<int>({0, 1, 2, 3}) && repeated.consistent(), "revisited interior fit id is discarded and the document reloads: " + why);
        existing.entities = {{0, EntityKind::Spline}};
        existing.entities[0].fit = {0, 1, 2, 1, 3};
        existing.entities[0].handles = QVector<int>(5, -1);
        existing.entities[0].a = 0;
        existing.entities[0].b = 3;
        u.check(!danglingReferences(existing).isEmpty(), "repeated non-closing fit id is diagnosed before committing");
    }
    {
        Sketch crossing;
        crossing.points = {{0, 0, 5}, {1, 12, 5}, {2, 5, 0}, {3, 5, 14}};
        crossing.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 2, 3}};
        Harness h(crossing);
        h.controller.setTool(SketchTool::Spline);
        h.click({5, 5});
        h.click({15, 15});
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        int incidence = 0;
        for (const auto &constraint : h.latest.constraints)
            incidence += constraint.kind == ConstraintKind::PointOnEntity && constraint.refs[0] == 4;
        u.check(h.commits == 1 && incidence == 2 && h.consistent(), "intersection spline fit point attaches to both intersecting curves");
    }
    {
        // A tool switch mid-gesture leaves nothing behind.
        Harness h;
        h.controller.setTool(SketchTool::Arc3);
        h.click({5, 0});
        h.controller.setTool(SketchTool::Circle2);
        h.click({1, 1});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(h.commits == 0 && h.controller.view().pendingCurves.isEmpty() && h.controller.view().pendingLines.isEmpty(), "tool switch and Esc mid-gesture commit nothing");
    }
    {   // CC-19 (Task 35): centre, major-axis end, minor radius.
        Harness h;
        h.controller.setTool(SketchTool::Ellipse);
        h.click({0, 0});
        h.click({20, 0});
        h.controller.move({5, 8}, Qt::NoModifier);
        u.check(h.controller.view().pendingLines.size() > 90 && h.controller.view().inputs.size() == 1 && h.controller.view().inputs[0].kind == SketchInputKind::Radius,
                "ellipse previews its outline with a minor-radius box");
        h.click({5, 8});
        u.check(h.commits == 1 && h.what.value(0) == "Draw ellipse" && h.count(EntityKind::Ellipse) == 1, "three clicks commit one ellipse in one undo step");
        const SketchEntity *e = nullptr;
        for (const auto &x : h.latest.entities) if (x.kind == EntityKind::Ellipse) e = &x;
        if (e) {
            QPointF c, a; for (const auto &p : h.latest.points) { if (p.id == e->centre) c = {p.x, p.y}; if (p.id == e->a) a = {p.x, p.y}; }
            u.check(distance(c, {0, 0}) < 1e-9 && distance(a, {20, 0}) < 1e-6 && std::fabs(e->radius - 8) < 1e-6, "centre, axis point and minor radius from the clicks");
        }
        Harness esc;
        esc.controller.setTool(SketchTool::Ellipse);
        esc.click({0, 0});
        esc.click({20, 0});
        esc.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(esc.commits == 0 && esc.controller.view().pendingLines.isEmpty() && esc.controller.tool() == SketchTool::Ellipse, "Esc after two clicks creates nothing and keeps the tool");
        esc.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(esc.controller.tool() != SketchTool::Ellipse, "second Esc leaves the tool");
        Harness shift;
        shift.controller.setTool(SketchTool::Ellipse);
        shift.click({0, 0});
        const QPointF near13(20 * std::cos(13 * M_PI / 180), 20 * std::sin(13 * M_PI / 180));
        shift.controller.move(near13, Qt::ShiftModifier);
        shift.controller.press(near13, Qt::ShiftModifier);
        shift.controller.release(near13, Qt::ShiftModifier);
        shift.click({-3, 6});
        bool snapped = false;
        for (const auto &x : shift.latest.entities) if (x.kind == EntityKind::Ellipse)
            for (const auto &p : shift.latest.points) if (p.id == x.a) snapped = std::fabs(std::atan2(p.y, p.x) - 15 * M_PI / 180) < 1e-6 && std::fabs(std::hypot(p.x, p.y) - 20) < 1e-6;
        u.check(shift.commits == 1 && snapped, "Shift snaps the major axis to 15 degrees");
        Harness thin;
        thin.controller.setTool(SketchTool::Ellipse);
        thin.click({0, 0});
        thin.click({5, 0});
        thin.click({0, 9});
        u.check(thin.commits == 0 && !thin.controller.view().message.isEmpty(), "a minor radius above the major radius is refused");
    }
}
