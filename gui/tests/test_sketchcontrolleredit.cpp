// R4 controller edit budgets: synthetic canvas and value-box events.
#include "unit.h"
#include "fluid/sketchcontroller.h"
#include "fluid/sketchedit.h"
#include "fluid/sketchgeom.h"
#include <QJsonDocument>
using namespace Fluid;
namespace {
struct EditHarness {
    FluidDesign design = FluidDesign::empty();
    Sketch before;
    Sketch latest;
    QVector<Sketch> undo;
    QVector<int> mergeKeys;
    NewParameters addedParameters;
    int commits = 0;
    SketchController controller;
    EditHarness(const Sketch &s)
        : before(s), latest(s), controller(s,
            [this](const NewParameters &extra) {
                FluidDesign d = design;
                for (const auto &p : extra)
                    d.parameters.append({Authoring::newAuthorId(), p.first, p.second, false});
                return Evaluator(d);
            },
            [this](const Sketch &after, const QString &, int key, const NewParameters &extra) {
                undo.append(latest);
                latest = after;
                mergeKeys.append(key);
                addedParameters += extra;
                for (const auto &p : extra)
                    design.parameters.append({Authoring::newAuthorId(), p.first, p.second, false});
                ++commits;
            })
    {
        controller.setPixelsPerUnit(20);
    }
    void click(QPointF p)
    {
        controller.move(p, Qt::NoModifier);
        controller.press(p, Qt::NoModifier);
        controller.release(p, Qt::NoModifier);
    }
    bool enter()
    {
        return controller.key(Qt::Key_Return, Qt::NoModifier);
    }
};
Sketch corner()
{
    Sketch s;
    s.points = {{0, 0, 0}, {1, 20, 0}, {2, 0, 20}};
    s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 0, 2}};
    return s;
}
Sketch crossing()
{
    Sketch s;
    s.points = {{0, -10, 0}, {1, 10, 0}, {2, 0, -10}, {3, 0, 10}};
    s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 2, 3}};
    return s;
}
QByteArray bytes(const Sketch &s)
{
    return QJsonDocument(s.toJson()).toJson(QJsonDocument::Compact);
}
}
UNIT_SUITE(sketchControllerEdit)
{
    {
        EditHarness h(corner());
        h.controller.setTool(SketchTool::Fillet);
        h.click({0, 0});
        u.check(h.controller.view().inputs.size() == 1 && h.controller.view().inputs.first().kind == SketchInputKind::Radius, "one corner click opens Radius");
        const bool typed = h.controller.setInput(0, "4");
        u.check(typed && h.enter() && h.commits == 1, "Fillet one click, type 4, Enter commits once");
        double radius = -1;
        for (const auto &e : h.latest.entities)
            if (e.kind == EntityKind::Arc)
                radius = e.radius;
        u.near(radius, 4, 1e-12, "fillet radius 4");
        u.check(danglingReferences(h.latest).isEmpty(), "Fillet leaves no dangling references");
    }
    {
        EditHarness h(crossing());
        u.check(h.controller.key(Qt::Key_T, Qt::NoModifier) && h.controller.tool() == SketchTool::Trim, "T selects Trim");
        h.click({5, 0});
        u.check(h.commits == 1 && distanceToEntity(h.latest, 0, {5, 0}) > 1, "one click removes the crossing piece");
        u.check(danglingReferences(h.latest).isEmpty(), "Trim leaves no dangling references");
        if (!h.undo.isEmpty()) {
            FluidDesign before = h.design;
            before.sketches.append(h.before);
            const QByteArray documentBytes = before.serialize();
            h.controller.reset(h.undo.last());
            FluidDesign restored = h.design;
            restored.sketches.append(h.controller.sketch());
            u.check(restored.serialize() == documentBytes, "Undo restores document byte for byte");
        } else {
            u.check(false, "Undo restores document byte for byte");
        }
    }
    for (const auto tool : {SketchTool::Fillet, SketchTool::Offset, SketchTool::CircularPattern}) {
        EditHarness h(corner());
        if (tool == SketchTool::CircularPattern)
            h.click({10, 0});
        h.controller.setTool(tool);
        h.click({0, 0});
        u.check(!h.controller.view().inputs.isEmpty(), "edit gesture starts before cancellation " + QString::number(int(tool)));
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(h.commits == 0 && bytes(h.controller.sketch()) == bytes(h.before), "Esc cancels edit gesture " + QString::number(int(tool)));
        h.controller.setTool(tool);
        h.click({0, 0});
        h.controller.setTool(SketchTool::Line);
        u.check(h.commits == 0 && h.controller.view().inputs.isEmpty(), "tool switch cancels edit gesture " + QString::number(int(tool)));
    }
    {
        EditHarness h(crossing());
        h.controller.setTool(SketchTool::Break);
        h.click({5, 0});
        u.check(h.commits == 1 && h.latest.entities.size() == 3 && danglingReferences(h.latest).isEmpty(), "one click Break splits at the crossing and commits once");
    }
    {
        Sketch s = crossing();
        s.points[0] = {0, -10, 0};
        s.points[1] = {1, -2, 0};
        EditHarness h(s);
        h.controller.setTool(SketchTool::Extend);
        h.click({-2.1, 0});
        u.check(h.commits == 1 && danglingReferences(h.latest).isEmpty(), "one click Extend commits once without dangling references");
        u.near(pointAt(h.latest, 1).x(), 0, 1e-12, "Extend reaches crossing boundary");
    }
    for (const double side : {-3.0, 3.0}) {
        Sketch s;
        s.points = {{0, 0, 0}, {1, 20, 0}, {2, 20, 20}};
        s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}};
        EditHarness h(s);
        u.check(h.controller.key(Qt::Key_O, Qt::NoModifier), "O selects Offset");
        h.click({10, 0});
        h.controller.move({10, side}, Qt::NoModifier);
        u.check(h.controller.setInput(0, "2") && h.enter() && h.commits == 1, "Offset click, Distance, Enter commits once");
        u.check(h.latest.entities.size() == 4 && danglingReferences(h.latest).isEmpty(), "Offset includes the connected chain without dangling references");
        const auto &e = h.latest.entities[2];
        u.near(pointAt(h.latest, e.a).y(), side < 0 ? -2 : 2, 1e-12, "Offset follows cursor side");
    }
    for (const double side : {-3.0, 3.0}) {
        Sketch s;
        s.points = {{0, 0, 0}, {1, 10, 0}, {2, 20, 0}, {3, 30, 0}};
        s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 2, 3}};
        EditHarness h(s);
        h.controller.setTool(SketchTool::Offset);
        h.click({15, 0});
        h.controller.move({15, side}, Qt::NoModifier);
        u.check(h.controller.setInput(0, "2") && h.enter() && h.commits == 1, "Offset from the middle edge of an open chain commits once");
        bool onSide = h.latest.entities.size() == 6;
        for (int i = 3; i < h.latest.entities.size(); ++i) {
            const auto &e = h.latest.entities[i];
            const double y = side < 0 ? -2 : 2;
            onSide &= std::fabs(pointAt(h.latest, e.a).y() - y) <= 1e-12;
            onSide &= std::fabs(pointAt(h.latest, e.b).y() - y) <= 1e-12;
        }
        u.check(onSide, "middle-edge Offset copies the entire chain on the cursor side");
        u.check(danglingReferences(h.latest).isEmpty(), "middle-edge Offset leaves no dangling references");
    }
    for (const double side : {-3.0, 3.0}) {
        for (const bool typed : {false, true}) {
            Sketch s;
            s.points = {{0, 0, 0}, {1, 10, 0}, {2, 10, 10}};
            s.entities = {{0, EntityKind::Line, 1, 0}, {1, EntityKind::Line, 1, 2}};
            EditHarness h(s);
            h.controller.setTool(SketchTool::Offset);
            h.click({5, 0});
            h.controller.move({5, side}, Qt::NoModifier);
            const bool ready = !typed || h.controller.setInput(0, "2");
            u.check(ready && h.enter() && h.commits == 1 && h.latest.entities.size() == 4, "Offset of a reversed stored edge commits once");
            if (h.latest.entities.size() == 4) {
                const double distance = typed ? 2 : 3;
                const double y = side < 0 ? -distance : distance;
                const auto &e = h.latest.entities[2];
                u.near(pointAt(h.latest, e.a).y(), y, 1e-12, "reversed-edge Offset start follows cursor side");
                u.near(pointAt(h.latest, e.b).y(), y, 1e-12, "reversed-edge Offset end follows cursor side");
            }
            u.check(danglingReferences(h.latest).isEmpty(), "reversed-edge Offset leaves no dangling references");
        }
    }
    {
        Sketch plain;
        plain.points = {{0, 0, 0}, {1, 0, 20}, {2, 40, 20}, {3, 40, 0}};
        plain.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
        const auto rounded = filletCorner(plain, 2, 4, "4", nullptr);
        u.check(rounded.has_value(), "fillet for arc-side offset");
        if (rounded) {
            for (const QPointF cursor : {QPointF(41, 21), QPointF(37, 17)}) {
                const bool outward = cursor.x() > 38;
                EditHarness h(*rounded);
                h.controller.setTool(SketchTool::Offset);
                h.click({36 + std::sqrt(8.0), 16 + std::sqrt(8.0)});
                h.controller.move(cursor, Qt::NoModifier);
                u.check(h.controller.setInput(0, "2") && h.enter() && h.commits == 1, "Offset picked on a fillet arc commits once");
                double minX = 1e9;
                double maxX = -1e9;
                for (int i = 5; i < h.latest.entities.size(); ++i) {
                    const auto &e = h.latest.entities[i];
                    if (e.kind != EntityKind::Line)
                        continue;
                    minX = std::min(minX, pointAt(h.latest, e.a).x());
                    maxX = std::max(maxX, pointAt(h.latest, e.a).x());
                }
                u.near(maxX - minX, outward ? 44 : 36, 1e-9, "arc-picked Offset follows the cursor side");
                u.check(danglingReferences(h.latest).isEmpty(), "arc-picked Offset leaves no dangling references");
            }
        }
    }
    {
        Sketch s = corner();
        EditHarness h(s);
        h.click({10, 0});
        h.controller.setTool(SketchTool::Mirror);
        h.click({0, 10});
        u.check(h.commits == 1 && h.latest.entities.size() == 3 && danglingReferences(h.latest).isEmpty(), "selected geometry and one axis click Mirror commit once");
        const auto &copy = h.latest.entities.last();
        u.near(pointAt(h.latest, copy.b).x(), -20, 1e-12, "Mirror reflects source endpoint");
    }
    {
        EditHarness h(corner());
        h.click({10, 0});
        h.controller.setTool(SketchTool::Pattern);
        u.check(h.controller.view().inputs.size() == 4, "Pattern exposes both Count and Spacing directions without extra clicks");
        const bool typed = h.controller.setInput(0, "3") && h.controller.setInput(1, "30")
            && h.controller.setInput(2, "2") && h.controller.setInput(3, "40");
        u.check(typed && h.enter() && h.commits == 1 && h.latest.entities.size() == 7, "two-direction Pattern counts include source and commits once");
        u.check(danglingReferences(h.latest).isEmpty(), "Pattern leaves no dangling references");
    }
    {
        EditHarness h(corner());
        h.click({10, 0});
        h.controller.setTool(SketchTool::CircularPattern);
        h.click({0, 0});
        const bool typed = h.controller.setInput(0, "4") && h.controller.setInput(1, "360");
        u.check(typed && h.enter() && h.commits == 1 && h.latest.entities.size() == 5, "Circular pattern centre click, Count, Angle, Enter commits once");
        u.check(danglingReferences(h.latest).isEmpty(), "Circular pattern leaves no dangling references");
    }
    {
        EditHarness h(Sketch{});
        u.check(h.controller.key(Qt::Key_P, Qt::NoModifier) && h.controller.tool() == SketchTool::Project, "P selects Project for Shell face picking");
        h.click({5, 5});
        u.check(h.commits == 0, "Project canvas click waits for Shell loop data");
        u.check(h.controller.projectLoops({{{0, 0}, {10, 0}, {10, 10}, {0, 10}}}) && h.commits == 1, "Shell projectLoops commits once");
        u.check(danglingReferences(h.latest).isEmpty(), "Project leaves no dangling references");
    }
    {
        EditHarness h(corner());
        h.controller.setTool(SketchTool::Fillet);
        h.click({0, 0});
        u.check(!h.controller.setInput(0, "bad +") && !h.enter(), "invalid Radius cannot fall back to measured value");
        h.controller.setInput(0, "100");
        u.check(!h.enter() && !h.controller.view().message.isEmpty(), "oversized Fillet is refused with a message");
        u.check(h.commits == 0 && bytes(h.controller.sketch()) == bytes(h.before), "refused edits preserve document and Undo sink");
    }
    {
        EditHarness h(corner());
        h.click({10, 0});
        h.controller.setTool(SketchTool::Pattern);
        h.controller.setInput(0, "3");
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(h.commits == 0 && !h.controller.view().inputs.first().locked, "Esc cancels typed Pattern values without committing");
        h.controller.setInput(0, "3");
        h.controller.setTool(SketchTool::Line);
        u.check(h.commits == 0 && h.controller.view().inputs.isEmpty(), "tool switch cancels typed Pattern without committing");
    }
    {
        EditHarness h(corner());
        h.controller.setTool(SketchTool::Fillet);
        h.click({0, 0});
        const bool typed = h.controller.setInput(0, "round_r = 4");
        u.check(typed && h.enter() && h.addedParameters == NewParameters{{"round_r", "4"}}, "Fillet evaluates and commits the typed parameter with the edit");
        u.check(h.mergeKeys == QVector<int>{0}, "edit callback requests one independent Undo entry");
        Sketch probe = h.latest;
        const auto result = solve(probe, Evaluator(h.design));
        u.check(result.status != SketchStatus::Conflicting && danglingReferences(probe).isEmpty(), "committed parameterized Fillet re-solves through the existing evaluator");
    }
    for (const auto tool : {SketchTool::Trim, SketchTool::Extend, SketchTool::Break, SketchTool::Mirror}) {
        EditHarness h(corner());
        h.controller.setTool(tool);
        h.click({100, 100});
        u.check(h.commits == 0 && !h.controller.view().message.isEmpty() && bytes(h.controller.sketch()) == bytes(h.before), "missing edit target refuses without a commit " + QString::number(int(tool)));
    }
}
