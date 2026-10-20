// gui/tests/test_sketchcontroller.cpp
#include "unit.h"
#include "fluid/sketchcontroller.h"
#include <cmath>
using namespace Fluid;

namespace {
struct Harness {
    FluidDesign design = FluidDesign::empty();
    Sketch latest;
    QVector<int> keys;
    QStringList what;
    NewParameters parameters;
    SketchController controller;
    static Sketch origin()
    {
        Sketch s;
        s.points = {{0, 0, 0}};
        s.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}};
        return s;
    }
    Harness()
        : controller(origin(),
                     [this](const NewParameters &extra) {
                         FluidDesign d = design;
                         for (const auto &p : extra)
                             d.parameters.append({Authoring::newAuthorId(), p.first, p.second, false});
                         return Evaluator(d);
                     },
                     [this](const Sketch &s, const QString &text, int key, const NewParameters &extra) {
                         latest = s;
                         keys << key;
                         what << text;
                         parameters += extra;
                     })
    {
        controller.setPixelsPerUnit(10);
    }
    void click(QPointF p, Qt::KeyboardModifiers m = Qt::NoModifier)
    {
        controller.move(p, m);
        controller.press(p, m);
        controller.release(p, m);
    }
    int count(EntityKind kind) const
    {
        int n = 0;
        for (const auto &e : latest.entities)
            n += e.kind == kind;
        return n;
    }
};
}

UNIT_SUITE(sketchController)
{
    {
        Harness h;
        Sketch s = Harness::origin();
        s.points += {{1,10,10},{2,30,20},{3,40,10},{4,50,30}};
        s.entities = {{0,EntityKind::Line,1,2},{1,EntityKind::Line,3,4}};
        h.controller.reset(s);
        h.controller.chooseConstraint(ConstraintKind::Perpendicular);
        h.click({20,15});
        u.check(h.keys.isEmpty(), "constraint-first waits for all references");
        h.click({45,20});
        u.check(h.keys.size() == 1 && h.latest.constraints.last().kind == ConstraintKind::Perpendicular,
                "constraint-first picks accumulate and commit once without Shift");
        h.controller.reset(s);
        h.controller.chooseConstraint(ConstraintKind::Perpendicular);
        h.controller.key(Qt::Key_Escape,Qt::NoModifier);
        h.click({20,15});
        h.click({45,20});
        u.check(h.keys.size() == 1, "Escape cancels pending constraint without editing");
    }
    {
        Harness h;
        Sketch s = Harness::origin();
        s.points += {{1,10,10},{2,30,20}};
        h.controller.reset(s);
        h.controller.setTool(SketchTool::Dimension);
        h.click({10,10});
        u.check(h.controller.view().dimensionPoints == QVector<int>{1} && !h.controller.view().dimensionPreview,
                "dimension remembers the first point for its selection marker");
        h.controller.press({30,20},Qt::NoModifier);
        h.controller.move({20,35},Qt::NoModifier);
        const auto preview = h.controller.view().dimensionPreview;
        u.check(preview && preview->kind == ConstraintKind::HorizontalDistance && preview->label == QPointF(20,35),
                "drag from the second point previews horizontal dimension at cursor");
        u.check(h.keys.isEmpty(), "dimension preview never commits geometry");
        h.controller.release({20,35},Qt::NoModifier);
        u.check(h.controller.view().inputs.size() == 1 && h.controller.view().inputs[0].anchor == QPointF(20,35),
                "drag release places the dimension input");
        h.controller.key(Qt::Key_Escape,Qt::NoModifier);
        u.check(h.keys.isEmpty() && h.controller.view().dimensionPoints.isEmpty() && !h.controller.view().dimensionPreview,
                "Escape clears dimension preview and point markers without editing");
    }
    {
        Harness h;
        auto conflicting = Harness::origin();
        conflicting.constraints.append({1, ConstraintKind::Fixed, {0}, "1,0"});
        h.controller.reset(conflicting);
        const auto before = h.controller.sketch().toJson();
        h.controller.setTool(SketchTool::Spline);
        h.click({20, 0});
        h.click({40, 10});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(h.keys.isEmpty() && h.controller.sketch().toJson() == before, "failed spline Escape preserves sketch and creates no edit");
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(h.controller.tool() == SketchTool::Select, "a second Escape can leave the spline tool");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Circle);
        h.click({20, 0});
        h.click({25, 0});
        h.controller.setTool(SketchTool::Dimension);
        h.click({25, 0});
        h.click({30, 8});
        const int before = int(h.keys.size());
        u.check(!h.controller.setInput(0, "-4"), "negative diameter input is refused");
        u.check(!h.controller.key(Qt::Key_Return, Qt::NoModifier), "invalid diameter cannot fall back to measured value");
        u.check(h.keys.size() == before, "invalid diameter commits nothing");
        u.check(h.controller.setInput(0, "16") && h.controller.key(Qt::Key_Return, Qt::NoModifier), "corrected diameter commits");
        const auto dimension = h.controller.view().dimensions.first();
        const int constraints = int(h.controller.sketch().constraints.size());
        h.click(dimension.label);
        u.check(h.controller.view().inputs.size() == 1, "Dimension picks an existing canvas value for editing");
        u.check(h.controller.setInput(0, "20") && h.controller.key(Qt::Key_Return, Qt::NoModifier), "canvas diameter edit commits");
        u.check(h.controller.sketch().constraints.size() == constraints && h.controller.sketch().constraints.last().id == dimension.constraintId, "editing replaces the existing dimension identity");
        u.near(h.controller.sketch().entities.first().radius, 10, 1e-12, "edited diameter drives circle radius within absolute 1e-12");
    }
    {
        Harness h;
        h.controller.setPixelsPerUnit(7);
        h.controller.setTool(SketchTool::Circle);
        h.click({30, 10});
        h.click({35, 10});
        h.controller.setTool(SketchTool::Dimension);
        h.click({35, 10});
        h.click({42, 20});
        u.check(h.controller.setInput(0, "2*8") && h.controller.key(Qt::Key_Return, Qt::NoModifier), "usability diameter expression commits");
        u.near(h.controller.sketch().entities.first().radius, 8, 1e-12, "usability diameter drives circle radius within absolute 1e-12");
    }
    for (const bool editing : {false, true}) {
        for (const auto &invalid : QStringList{"unknown+", "0", "-4"}) {
            const QString context = (editing ? "edited dimension: " : "new dimension: ") + invalid;
            Harness h;
            Sketch s = Harness::origin();
            s.points.append({1, 20, 0});
            s.entities.append({0, EntityKind::Circle, -1, -1, 1, 10});
            s.constraints.append({1, ConstraintKind::Diameter, {0}, "20", false, {}});
            s.constraints.last().label = QPointF(35, 15);
            if (editing)
                s.constraints.append({2, ConstraintKind::Radius, {0}, "10", false, {}});
            h.controller.reset(s);
            h.controller.setTool(SketchTool::Dimension);
            if (!editing)
                h.click({20, 10});
            h.click({35, 15});
            u.check(h.controller.setInput(0, "pending_diameter = 30"), "refused diameter accepts pending parameter before " + context);
            u.check(!h.controller.key(Qt::Key_Return, Qt::NoModifier) && h.controller.view().offerDriven, "conflicting diameter offers driven before " + context);
            u.check(h.keys.isEmpty() && h.parameters.isEmpty(), "infeasible driving dimension leaves commit and parameters untouched");
            FluidDesign before = h.design;
            before.sketches.append(h.controller.sketch());
            const auto bytes = before.serialize();
            const int commits = int(h.keys.size());
            u.check(!h.controller.setInput(0, invalid), "invalid diameter is rejected after refused value: " + context);
            u.check(!h.controller.view().offerDriven, "invalid replacement withdraws stale driven offer: " + context);
            u.check(!h.controller.key(Qt::Key_Return, Qt::NoModifier), "invalid diameter cannot commit on Enter: " + context);
            u.check(!h.controller.makeDriven(), "invalid diameter cannot commit stale Make driven: " + context);
            FluidDesign after = h.design;
            after.sketches.append(h.controller.sketch());
            u.check(after.serialize() == bytes && h.keys.size() == commits && h.parameters.isEmpty(), "invalid alternate completion preserves document, Undo sink and parameters: " + context);
            h.controller.setInput(0, "pending_diameter = 30");
            u.check(!h.controller.key(Qt::Key_Return, Qt::NoModifier) && h.controller.view().offerDriven, "valid value restores refused offer for unsubmitted input: " + context);
            u.check(!h.controller.makeDriven(invalid), "current invalid canvas text cannot commit before Enter: " + context);
            after.sketches.last() = h.controller.sketch();
            u.check(after.serialize() == bytes && h.keys.size() == commits && h.parameters.isEmpty(), "unsubmitted invalid input preserves document, Undo sink and parameters: " + context);
        }
        Harness h;
        Sketch s = Harness::origin();
        s.points.append({1, 20, 0});
        s.entities.append({0, EntityKind::Circle, -1, -1, 1, 10});
        s.constraints.append({1, ConstraintKind::Diameter, {0}, "20", false, {}});
        s.constraints.last().label = QPointF(35, 15);
        if (editing)
            s.constraints.append({2, ConstraintKind::Radius, {0}, "10", false, {}});
        h.controller.reset(s);
        h.controller.setTool(SketchTool::Dimension);
        if (!editing)
            h.click({20, 10});
        h.click({35, 15});
        h.controller.setInput(0, "pending_diameter = 30");
        u.check(!h.controller.key(Qt::Key_Return, Qt::NoModifier), "driven conversion starts from a refused driving attempt");
        u.check(h.controller.makeDriven("current_diameter = 40"), "changed valid canvas text converts directly to driven");
        const auto converted = h.controller.sketch().constraints.last();
        u.check(converted.driven && converted.expression == "current_diameter" && h.parameters == NewParameters{{"current_diameter", "40"}}, "reference conversion uses current expression and parameters without stale additions");
        u.check(h.keys.size() == 1 && h.what.last() == "Driven dimension", "explicit reference conversion commits exactly once");
        u.check(converted.id == (editing ? 1 : 2) && h.controller.sketch().constraints.size() == (editing ? s.constraints.size() : s.constraints.size() + 1), "reference conversion preserves edited identity or adds one new dimension");
        u.near(h.controller.sketch().entities.first().radius, 10, 1e-12, "reference conversion preserves solved geometry");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0.1, 0.1});
        h.click({10, 0.1});
        h.click({10, 10});
        h.click({0.1, 10.2});
        h.click({0.2, 0.2});
        u.check(h.count(EntityKind::Line) == 4 && h.latest.points.size() == 4, "closed chain shares its four corners");
        u.check(h.controller.view().pendingLines.isEmpty(), "closing on the start ends the chain");
        bool same = true;
        for (int key : h.keys)
            same &= key == h.keys.first() && key != 0;
        u.check(same, "one chain merges into one Undo entry");
        h.click({20, 20});
        h.click({30, 25});
        u.check(h.keys.last() != h.keys.first(), "a new chain gets a new merge key");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.click({5, 5});
        h.controller.move({8, 1}, Qt::NoModifier);
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(h.count(EntityKind::Line) == 1 && h.controller.view().pendingLines.isEmpty(), "Esc drops the pending segment only");
        u.check(h.controller.tool() == SketchTool::Line, "first Esc keeps the tool");
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(h.controller.tool() == SketchTool::Select, "second Esc returns to Select");
        h.controller.setTool(SketchTool::Line);
        h.click({20, 0});
        h.controller.setTool(SketchTool::Circle);
        u.check(h.controller.view().pendingLines.isEmpty() && h.count(EntityKind::Line) == 1, "switching tools mid-draw leaves nothing behind");
    }
    {
        Harness h;
        h.design.parameters.append({Authoring::newAuthorId(), "r_len", "12", false});
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.controller.move({7, 0.3}, Qt::NoModifier);
        u.check(!h.controller.setInput(1, "not a number +"), "an invalid value does not lock");
        u.check(!h.controller.view().inputs[1].locked && !h.controller.view().message.isEmpty(), "the box stays unlocked and says why");
        u.check(h.controller.setInput(0, "r_len"), "length accepts a parameter");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        bool dimension = false;
        for (const auto &c : h.latest.constraints)
            dimension |= c.kind == ConstraintKind::Distance && c.expression == "r_len";
        u.check(dimension, "typed length becomes a driving dimension");
        bool atTwelve = false;
        for (const auto &p : h.latest.points)
            atTwelve |= std::fabs(p.x - 12) < 1e-9 && std::fabs(p.y) < 1e-9;
        u.check(atTwelve, "the line is 12 long and horizontal");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.controller.move({0.6, 0.3}, Qt::NoModifier);
        u.check(h.controller.view().snap.kind == SnapKind::Endpoint, "at 10 px per unit, 0.67 units from the origin snaps");
        h.controller.setPixelsPerUnit(20);
        h.controller.move({0.6, 0.3}, Qt::NoModifier);
        u.check(h.controller.view().snap.kind != SnapKind::Endpoint, "at 20 px per unit the 10 px radius is 0.5 units, so it does not");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Rectangle);
        h.click({0.2, 0.1});
        h.controller.move({37, 18}, Qt::NoModifier);
        const auto inputs = h.controller.view().inputs;
        u.check(inputs.size() == 2 && inputs[0].kind == SketchInputKind::Width && inputs[1].kind == SketchInputKind::Height, "rectangle offers width and height boxes");
        u.check(h.controller.setInput(0, "40") && h.controller.setInput(1, "20"), "typed values lock");
        u.check(h.controller.key(Qt::Key_Return, Qt::NoModifier), "Enter commits");
        auto s = h.latest;
        const auto result = solve(s, Evaluator(h.design));
        u.check(h.count(EntityKind::Line) == 4 && result.status == SketchStatus::FullyConstrained, "rectangle at the origin is fully constrained");
        bool corner = false;
        for (const auto &p : s.points)
            corner |= std::fabs(p.x - 40) < 1e-9 && std::fabs(p.y - 20) < 1e-9;
        u.check(corner, "far corner at (40, 20)");
        u.check(h.keys.size() == 1 && h.keys.first() == 0, "one Undo entry");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Circle);
        h.click({20, 0});
        h.controller.move({25, 0}, Qt::NoModifier);
        u.check(h.controller.view().inputs.size() == 1 && h.controller.view().inputs[0].kind == SketchInputKind::Diameter, "circle offers a diameter box");
        h.click({25, 0});
        u.check(h.count(EntityKind::Circle) == 1 && std::fabs(h.latest.entities.last().radius - 5) < 1e-9, "circle radius 5 from two clicks");
        h.controller.setTool(SketchTool::Arc);
        h.click({0, 0});
        h.click({5, 0});
        h.click({0.3, 4.6});
        u.check(h.count(EntityKind::Arc) == 1, "arc from three clicks");
        const auto arc = h.latest.entities.last();
        u.near(arc.radius, 5, 1e-9, "arc radius from centre to start");
        u.near(pointPosition(h.latest, arc.b).y(), 5, 1e-9, "arc end projected onto the circle");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Circle);
        h.click({20, 0});
        h.click({25, 0});
        h.controller.setTool(SketchTool::Dimension);
        h.click({20, 5});
        h.click({28, 8});
        u.check(h.controller.view().inputs.size() == 1 && h.controller.view().inputs[0].kind == SketchInputKind::Value, "dimension opens one value box");
        h.controller.setInput(0, "r_tank = 40");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        bool diameter = false;
        for (const auto &c : h.latest.constraints)
            diameter |= c.kind == ConstraintKind::Diameter && c.expression == "r_tank";
        u.check(diameter && h.parameters.size() == 1 && h.parameters[0].first == "r_tank", "name = value creates the parameter and the dimension");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Rectangle);
        h.click({0, 0});
        h.controller.move({40, 20}, Qt::NoModifier);
        h.controller.setInput(0, "40");
        h.controller.setInput(1, "20");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        const int before = int(h.latest.constraints.size());
        h.controller.setTool(SketchTool::Dimension);
        h.click({0, 0});
        h.click({40, 20});
        h.click({25, 15});
        h.controller.setInput(0, "50");
        u.check(!h.controller.key(Qt::Key_Return, Qt::NoModifier) && h.controller.view().offerDriven, "an over-constraining dimension is refused and offers driven");
        u.check(h.latest.constraints.size() == before, "nothing was added");
        u.check(h.controller.makeDriven(), "make it driven");
        u.check(h.latest.constraints.last().driven, "the driven dimension is stored");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.click({10, 6});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.controller.setTool(SketchTool::Dimension);
        h.click({0, 0});
        h.click({10, 6});
        h.click({5, 12});
        h.controller.setInput(0, "8");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        u.check(h.latest.constraints.last().kind == ConstraintKind::HorizontalDistance, "label above two points gives a horizontal dimension");
        bool atEight = false;
        for (const auto &p : h.latest.points)
            atEight |= std::fabs(p.x - 8) < 1e-9;
        u.check(atEight, "the free end moved to x = 8");
        h.click({0, 0});
        h.click({8, 6});
        h.click({14, 3});
        u.check(h.controller.view().inputs.size() == 1, "label right of two points opens the box");
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.click({10, 6});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.click({20, 0});
        h.click({24, 9});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.controller.setTool(SketchTool::Select);
        h.click({5, 3});
        h.click({22, 4.5}, Qt::ShiftModifier);
        u.check(h.controller.view().selection.entities.size() == 2, "Shift-click adds to the selection");
        u.check(h.controller.applyConstraint(ConstraintKind::Perpendicular), "constraint from the selection");
        QVector<QPointF> d;
        for (const auto &e : h.latest.entities)
            d << pointPosition(h.latest, e.b) - pointPosition(h.latest, e.a);
        u.near(d[0].x() * d[1].x() + d[0].y() * d[1].y(), 0, 1e-9, "lines are perpendicular after solving");
        h.controller.key(Qt::Key_Delete, Qt::NoModifier);
        u.check(h.latest.entities.isEmpty(), "Delete removes the selected lines");
        bool dangling = false;
        for (const auto &c : h.latest.constraints)
            dangling |= c.kind == ConstraintKind::Perpendicular;
        u.check(!dangling && h.latest.points.size() == 1, "their constraints and points go too; the origin stays");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.click({10, 6});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.click({20, 0});
        h.click({24, 9});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.controller.setTool(SketchTool::Select);
        h.controller.move({-1, -1}, Qt::NoModifier);
        h.controller.press({-1, -1}, Qt::NoModifier);
        h.controller.move({12, 7}, Qt::NoModifier);
        h.controller.release({12, 7}, Qt::NoModifier);
        u.check(h.controller.view().selection.entities == QVector<int>({0}), "a left-to-right window selects what is fully inside");
        h.controller.press({23, 1}, Qt::NoModifier);
        h.controller.move({5, 5}, Qt::NoModifier);
        h.controller.release({5, 5}, Qt::NoModifier);
        u.check(h.controller.view().selection.entities.size() == 2, "a right-to-left window selects what it crosses");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Rectangle);
        h.click({0, 0});
        h.controller.move({4, 3}, Qt::NoModifier);
        h.controller.setInput(0, "4");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        const int commits = int(h.keys.size());
        h.controller.setTool(SketchTool::Select);
        h.controller.press({4, 3}, Qt::NoModifier);
        h.controller.move({4, 4}, Qt::NoModifier);
        h.controller.move({4, 5}, Qt::NoModifier);
        h.controller.release({4, 5}, Qt::NoModifier);
        bool moved = false;
        for (const auto &p : h.latest.points)
            moved |= std::fabs(p.x - 4) < 1e-9 && std::fabs(p.y - 5) < 1e-9;
        u.check(moved, "dragging a free corner changes the free height");
        bool merged = h.keys.size() > commits;
        for (int i = commits; i < h.keys.size(); ++i)
            merged &= h.keys[i] == h.keys[commits] && h.keys[i] != 0;
        u.check(merged, "one drag is one Undo entry");
        const int afterDrag = int(h.keys.size());
        h.controller.press({0, 0}, Qt::NoModifier);
        h.controller.move({2, 2}, Qt::NoModifier);
        h.controller.release({2, 2}, Qt::NoModifier);
        u.check(h.keys.size() == afterDrag, "dragging the fixed origin commits nothing");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({20, 0});
        h.click({24, 9});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.controller.setTool(SketchTool::Select);
        h.controller.move({19, -1}, Qt::NoModifier);
        h.controller.press({19, -1}, Qt::NoModifier);
        h.controller.move({21, 1}, Qt::NoModifier);
        h.controller.release({21, 1}, Qt::NoModifier);
        u.check(h.controller.view().selection.isEmpty(), "a left-to-right window around one end of a line selects nothing on it");
        h.controller.key(Qt::Key_Delete, Qt::NoModifier);
        u.check(h.count(EntityKind::Line) == 1, "Delete then leaves the line in place");
    }
    {
        Harness h;
        h.design.parameters.append({Authoring::newAuthorId(), "r_width", "40", false});
        QString why;
        const auto width = Evaluator(h.design).value("r_width", &why);
        u.check(width.has_value(), qPrintable("rectangle width parameter evaluates: " + why));
        h.controller.setTool(SketchTool::Rectangle);
        h.click({0, 0});
        h.controller.move({40, 20}, Qt::NoModifier);
        const bool widthLocked = h.controller.setInput(0, "r_width");
        u.check(widthLocked, qPrintable("rectangle width locks: " + h.controller.view().message));
        const bool heightLocked = h.controller.setInput(1, "20");
        u.check(heightLocked, qPrintable("rectangle height locks: " + h.controller.view().message));
        const bool rectangleCommitted = h.controller.key(Qt::Key_Return, Qt::NoModifier);
        u.check(rectangleCommitted, qPrintable("rectangle commits: " + h.controller.view().message));
        const auto &view = h.controller.view();
        u.check(view.glyphs.size() == 5, "four H/V glyphs and the origin's Fixed glyph");
        u.check(view.dimensions.size() == 2, "two dimension views");
        QStringList texts;
        for (const auto &d : view.dimensions)
            texts << d.text;
        u.check(texts.contains("r_width = 40") && texts.contains("20"), "dimension text shows parameter values");
        bool bottom = false;
        for (const auto &g : view.glyphs)
            bottom |= g.kind == ConstraintKind::Horizontal && std::fabs(g.anchor.x() - 20) < 1e-9 && std::fabs(g.anchor.y() - 1.4) < 1e-9;
        u.check(bottom, "the bottom line's glyph sits 14 px above its midpoint");
        h.controller.setTool(SketchTool::Select);
        QPointF anchor;
        int id = -1;
        for (const auto &g : view.glyphs)
            if (g.kind == ConstraintKind::Vertical) {
                anchor = g.anchor;
                id = g.constraintId;
            }
        h.click(anchor);
        u.check(h.controller.view().selection.constraints == QVector<int>({id}), "clicking a glyph selects its constraint");
        h.controller.key(Qt::Key_Delete, Qt::NoModifier);
        bool gone = true;
        for (const auto &c : h.latest.constraints)
            gone &= c.id != id;
        u.check(gone, "Delete removes the selected constraint");
        h.controller.setTool(SketchTool::Line);
        u.check(h.controller.view().hint.contains("Esc"), "Line hint names Esc");
    }
    {
        Harness h;
        Sketch s = Harness::origin();
        s.points.append({1, 20, 0});
        s.entities.append({0, EntityKind::Circle, -1, -1, 1, 10});
        s.constraints.append({1, ConstraintKind::Diameter, {0}, "20", false, {}});
        h.controller.reset(s);
        h.controller.setTool(SketchTool::Dimension);
        h.click({20, 10});
        h.click({35, 15});
        u.check(h.controller.setInput(0, "30"), "reference diameter accepts the attempted value");
        u.check(!h.controller.key(Qt::Key_Return, Qt::NoModifier), "conflicting diameter is refused");
        u.check(h.controller.makeDriven(), "refused diameter converts to a reference dimension");
        u.check(h.controller.view().dimensions.last().text == "(20)", "reference diameter shows geometry rather than rejected expression");
        s = h.controller.sketch();
        s.entities[0].radius = 12;
        s.constraints[1].expression = "24";
        h.controller.reset(s);
        u.check(h.controller.view().dimensions.last().text == "(24)", "reference diameter refreshes when geometry changes");
    }
    {
        Harness h;
        Sketch s;
        s.points = {{0, 0, 0}, {1, 3, 4}, {2, 0, 10}, {3, 10, 10}, {4, 10, 20}};
        s.entities = {{0, EntityKind::Line, 2, 3}, {1, EntityKind::Line, 3, 4},
                      {2, EntityKind::Circle, -1, -1, 2, 7}};
        s.constraints = {{0, ConstraintKind::Distance, {0, 1}, "99", true, {}},
                         {1, ConstraintKind::HorizontalDistance, {0, 1}, "99", true, {}},
                         {2, ConstraintKind::VerticalDistance, {0, 1}, "99", true, {}},
                         {3, ConstraintKind::Radius, {2}, "99", true, {}},
                         {4, ConstraintKind::Angle, {0, 1}, "99", true, {}}};
        h.controller.reset(s);
        const auto dimensions = h.controller.view().dimensions;
        u.check(dimensions[0].text == "(5)" && dimensions[1].text == "(3)" && dimensions[2].text == "(4)", "reference point dimensions measure current coordinates");
        u.check(dimensions[3].text == "(7)" && dimensions[4].text == "(90)", "reference radius and signed angle measure current entities");
        const QPointF expected = QPointF(7.5, 12.5) + QPointF(-1, 1) * (2.4 / std::sqrt(2.0));
        u.near(QLineF(dimensions[4].label, expected).length(), 0, 1e-9, "default Angle label sits 24 pixels along the segment normal");
        s.constraints[4].label = QPointF(31, 47);
        s.points[1].x = -6;
        s.points[1].y = 8;
        s.points[4].y = 0;
        s.entities[2].radius = 9;
        h.controller.reset(s);
        const auto changed = h.controller.view().dimensions;
        u.check(changed[0].text == "(10)" && changed[1].text == "(-6)" && changed[2].text == "(8)", "reference point dimensions refresh with signed coordinate differences");
        u.check(changed[3].text == "(9)" && changed[4].text == "(-90)", "reference entity dimensions refresh with signed angle convention");
        u.check(changed[4].label == QPointF(31, 47), "saved Angle label position is preserved");
    }
}
