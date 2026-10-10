#include "unit.h"
#include "fluid/sketchcontroller.h"
#include "fluid/sketchedit.h"
#include "fluid/sketchgeom.h"
#include "fluid/sketchsolver.h"
#include <QJsonDocument>
using namespace Fluid;

UNIT_SUITE(sketchcopies)
{
    QString why;
    const Evaluator evaluator(FluidDesign::empty());
    auto valid = [&](std::optional<Sketch> result, const QString &name) {
        u.check(result.has_value(), name + " succeeds: " + why);
        if (result)
            u.check(danglingReferences(*result).isEmpty(), name + " has no dangling refs");
        return result;
    };
    Sketch line;
    line.points = {{0, 0, -5}, {1, 0, 5}, {2, 2, 1}, {3, 4, 3}};
    line.entities = {{0, EntityKind::Line, 0, 1, -1, 0, false, {}, {}, false}, {1, EntityKind::Line, 2, 3, -1, 0, false, {}, {}, false}};
    {
        auto mixed = line;
        mixed.points.append({4, 0, -2});
        mixed.points.append({5, 0, 2});
        mixed.entities.append({2, EntityKind::Line, 4, 5});
        mixed.constraints.append({0, ConstraintKind::Vertical, {2}, ""});
        const auto bytes = QJsonDocument(mixed.toJson()).toJson();
        auto onlyAxis = valid(mirrorEntities(mixed, {0, 2}, 0, &why), "mirror only axis geometry");
        u.check(onlyAxis && QJsonDocument(onlyAxis->toJson()).toJson() == bytes, "axis and on-axis line are unchanged byte for byte");
        auto copied = valid(mirrorEntities(mixed, {0, 1, 2}, 0, &why), "axis-selected mixed mirror");
        u.check(copied && copied->entities.size() == 4 && copied->points.size() == 8, "mixed mirror copies only off-axis line and its points");
        u.check(copied && copied->constraints.size() == 3 && copied->constraints.first().refs == QVector<int>{2}, "mixed mirror preserves original constraint and adds only two symmetry constraints");
        auto centred = mixed;
        centred.entities.append({3, EntityKind::Circle, -1, -1, 4, 1});
        auto circleCopy = valid(mirrorEntities(centred, {3}, 0, &why), "circle centred on mirror axis");
        u.check(circleCopy && circleCopy->entities.size() == centred.entities.size() + 1, "a circle centre on the axis does not mean its full geometry lies on the axis");
    }
    auto mirrored = valid(mirrorEntities(line, {1}, 0, &why), "mirror line");
    if (mirrored) {
        const auto &copy = mirrored->entities.last();
        u.check(pointAt(*mirrored, copy.a) == QPointF(-2, 1), "mirror first end exact");
        u.check(pointAt(*mirrored, copy.b) == QPointF(-4, 3), "mirror second end exact");
        u.check(mirrored->constraints.size() == 2, "two mirror constraints");
        for (const auto &c : mirrored->constraints)
            u.check(c.kind == ConstraintKind::Symmetric && c.refs[2] == 0, "mirror paired with axis");
        u.check(solve(*mirrored, evaluator).status != SketchStatus::Conflicting, "mirror solves");
    }
    Sketch arc = line;
    arc.points.append({4, 2, 3});
    arc.entities.append({2, EntityKind::Arc, 2, 3, 4, 2, false, {}, {}, false});
    auto reflectedArc = valid(mirrorEntities(arc, {2}, 0, &why), "mirror arc");
    if (reflectedArc) {
        const auto &copy = reflectedArc->entities.last();
        u.check(pointAt(*reflectedArc, copy.a) == QPointF(-4, 3), "mirror arc swaps start");
        u.check(pointAt(*reflectedArc, copy.b) == QPointF(-2, 1), "mirror arc swaps end");
        u.near(arcSweep(*reflectedArc, copy), arcSweep(arc, arc.entities.last()), 1e-12, "mirror preserves arc sweep");
    }
    Sketch shared = line;
    shared.entities[1].a = 0;
    auto onAxis = valid(mirrorEntities(shared, {1}, 0, &why), "mirror shares axis point");
    if (onAxis)
        u.check(onAxis->entities.last().a == 0 && onAxis->points.size() == 5, "axis point identity shared");
    auto nearAxis = shared;
    nearAxis.points.append({4, 5e-9, 1});
    nearAxis.entities[1].a = 4;
    auto sharedNear = valid(mirrorEntities(nearAxis, {1}, 0, &why), "mirror tolerance shares near-axis point");
    if (sharedNear)
        u.check(sharedNear->entities.last().a == 4, "near-axis identity shared within scale tolerance");
    Sketch circle;
    circle.points = {{0, 2, 3}};
    circle.entities = {{0, EntityKind::Circle, -1, -1, 0, 4, false, {}, {}, false}};
    auto mirrorCircleSource = line;
    mirrorCircleSource.entities.append({2, EntityKind::Circle, -1, -1, 2, 4, false, {}, {}, false});
    auto mirrorCircle = valid(mirrorEntities(mirrorCircleSource, {2}, 0, &why), "mirror circle");
    if (mirrorCircle) {
        const auto &copy = mirrorCircle->entities.last();
        u.check(copy.radius == 4 && pointAt(*mirrorCircle, copy.centre) == QPointF(-2, 1), "mirror circle exact geometry");
        u.check(mirrorCircle->constraints.last().kind == ConstraintKind::Equal && mirrorCircle->constraints.last().refs == QVector<int>{2, copy.id}, "mirror circle Equal source");
    }
    const auto circleBytes = QJsonDocument(circle.toJson()).toJson();
    Sketch source = circle;
    const int freedoms = solve(source, evaluator).freedoms;
    auto grid = valid(rectangularPattern(circle, {0}, 3, 2, {10, 20}, "10", "20", &why), "rectangular circles");
    if (grid) {
        u.check(grid->entities.size() == 6, "counts include source");
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 3; ++i) {
                const auto &e = grid->entities[j * 3 + i];
                u.check(pointAt(*grid, e.centre) == QPointF(2 + i * 10, 3 + j * 20), "rectangular exact step");
            }
        const auto solved = solve(*grid, evaluator);
        u.check(solved.status != SketchStatus::Conflicting && solved.freedoms == freedoms, "rectangular circle freedoms unchanged");
        int equal = 0;
        for (const auto &c : grid->constraints)
            equal += c.kind == ConstraintKind::Equal;
        u.check(equal == 5, "each rectangular radius tied to source");
        u.check(grid->constraints[0].expression == "1*(10)" && grid->constraints[1].expression == "0", "step expressions retained");
        int zeroTies = 0;
        for (const auto &c : grid->constraints) {
            const bool axis = c.kind == ConstraintKind::HorizontalDistance || c.kind == ConstraintKind::VerticalDistance;
            if (!axis)
                continue;
            u.check(!c.expression.startsWith("0*"), "no 0* tie expression");
            zeroTies += c.expression == "0";
            u.check(drawnAsDimension(c, evaluator) == (c.expression != "0"), "zero tie is a glyph, nonzero a label");
        }
        u.check(zeroTies == 3, "zero ties for 3x2 grid");
    }
    u.check(QJsonDocument(circle.toJson()).toJson() == circleBytes, "successful pattern preserves source bytes");
    auto oneRow = valid(rectangularPattern(circle, {0}, 3, 1, {10, 20}, "10", "20", &why), "one direction pattern");
    if (oneRow)
        for (const auto &c : oneRow->constraints)
            if (c.kind == ConstraintKind::VerticalDistance)
                u.check(c.expression == "0", "one-direction pattern has no nonzero vertical dimension");
    SketchConstraint evaluatedZero{900, ConstraintKind::HorizontalDistance, {0, 1}, "0*(10)"};
    u.check(!drawnAsDimension(evaluatedZero, evaluator), "evaluated-zero distance is a glyph");
    evaluatedZero.driven = true;
    u.check(drawnAsDimension(evaluatedZero, evaluator), "driven zero distance stays a reference dimension");
    SketchConstraint nonzero{901, ConstraintKind::VerticalDistance, {0, 1}, "5"};
    u.check(drawnAsDimension(nonzero, evaluator), "nonzero distance is a label");
    auto singleton = valid(rectangularPattern(circle, {0}, 1, 1, {0, 0}, "0", "0", &why), "singleton rectangular pattern");
    if (singleton)
        u.check(QJsonDocument(singleton->toJson()).toJson() == circleBytes, "singleton keeps bytes");
    Sketch orbit = circle;
    orbit.points = {{0, 2, 0}, {1, 0, 0}};
    auto ring = valid(circularPattern(orbit, {0}, 1, 4, 360, &why), "circular full turn");
    if (ring) {
        const QVector<QPointF> expected = {{2, 0}, {0, 2}, {-2, 0}, {0, -2}};
        u.check(ring->entities.size() == 4, "full turn has no duplicate endpoint");
        for (int i = 0; i < 4; ++i) {
            const QPointF actual = pointAt(*ring, ring->entities[i].centre);
            u.near(actual.x(), expected[i].x(), 1e-12, "circular x");
            u.near(actual.y(), expected[i].y(), 1e-12, "circular y");
        }
        u.check(ring->constraints.size() == 3, "circular equal per copy");
        const auto solvedGeometry = QJsonDocument(ring->toJson()).toJson();
        u.check(solve(*ring, evaluator).status != SketchStatus::Conflicting, "circular solves");
        u.check(QJsonDocument(ring->toJson()).toJson() == solvedGeometry, "circular solve leaves initially satisfied geometry");
    }
    auto partial = valid(circularPattern(orbit, {0}, 1, 3, 180, &why), "circular partial turn");
    if (partial)
        u.near(pointAt(*partial, partial->entities.last().centre).x(), -2, 1e-12, "partial turn includes endpoint");
    QVector<QPointF> samples;
    for (int i = 0; i < 16; ++i) {
        const double angle = 2 * M_PI * i / 16;
        samples.append(QPointF(10 + 3 * std::cos(angle), 20 + 3 * std::sin(angle)));
    }
    const QVector<QPointF> square = {{0, 0}, {4, 0}, {4, 4}, {0, 4}, {0, 0}};
    auto projected = valid(projectLoops(Sketch{}, {square, samples}, &why), "project square and circle");
    if (projected) {
        u.check(projected->entities.size() == 5 && projected->points.size() == 5, "project square and detected circle");
        for (const auto &e : projected->entities)
            u.check(e.projected, "projected entity marked");
        const auto &e = projected->entities.last();
        u.check(e.kind == EntityKind::Circle, "circular samples detected");
        u.near(e.radius, 3, 1e-12, "project circle radius");
        u.check(pointAt(*projected, e.centre) == QPointF(10, 20), "project circle exact centre");
        for (int i = 0; i < 4; ++i)
            u.check(pointAt(*projected, projected->entities[i].a) == square[i], "project square exact point");
        int fixed = 0;
        int radii = 0;
        for (const auto &c : projected->constraints) {
            fixed += c.kind == ConstraintKind::Fixed;
            radii += c.kind == ConstraintKind::Radius;
        }
        u.check(fixed == 5 && radii == 1, "project fixes every point and drives circle radius");
        const auto solved = solve(*projected, evaluator);
        u.check(solved.status == SketchStatus::FullyConstrained, QString("projected part fully constrained: %1, freedoms %2, residual %3").arg(sketchStatusName(solved.status)).arg(solved.freedoms).arg(solved.residual, 0, 'g', 17));
    }
    samples[3] += QPointF(0.01, 0);
    auto noncircle = valid(projectLoops(Sketch{}, {samples}, &why), "project noncircular loop");
    if (noncircle)
        u.check(noncircle->entities.size() == 16, "noncircular samples remain lines");
    QVector<QPointF> tinyCircle;
    for (int i = 0; i < 8; ++i) {
        const double angle = 2 * M_PI * i / 8;
        tinyCircle.append(QPointF(std::cos(angle), std::sin(angle)) * 1e-6);
    }
    auto tinyProjection = valid(projectLoops(Sketch{}, {tinyCircle}, &why), "project tiny circle");
    if (tinyProjection)
        u.check(tinyProjection->entities.size() == 1 && tinyProjection->entities[0].kind == EntityKind::Circle, "eight samples detect scaled circle");
    tinyCircle[1] += QPointF(1e-12, 0);
    auto tinyNoncircle = valid(projectLoops(Sketch{}, {tinyCircle}, &why), "project tiny noncircular loop");
    if (tinyNoncircle)
        u.check(tinyNoncircle->entities.size() == 8, "circle tolerance proportional to scale");
    Sketch spline = line;
    SketchEntity curve{2, EntityKind::Spline, 2, 3, -1, 0, false, {}, {}, false};
    curve.fit = {2, 3};
    curve.handles = {0, -1};
    spline.entities.append(curve);
    auto mirroredSpline = valid(mirrorEntities(spline, {2}, 0, &why), "mirror spline");
    if (mirroredSpline) {
        const auto &e = mirroredSpline->entities.last();
        u.check(e.fit.first() == e.a && e.fit.last() == e.b && e.handles[0] == 0 && e.handles[1] == -1, "mirror spline remaps fit and shares axis handle");
    }
    auto copiedSpline = valid(rectangularPattern(spline, {1, 2}, 2, 1, {5, 0}, "5", "0", &why), "rectangular spline");
    if (copiedSpline) {
        const auto &copyLine = copiedSpline->entities[copiedSpline->entities.size() - 2];
        const auto &copy = copiedSpline->entities.last();
        u.check(copy.fit == QVector<int>{copyLine.a, copyLine.b} && copy.a == copyLine.a && copy.b == copyLine.b, "pattern line and spline share copied fit points");
        u.check(copy.handles[0] != 0 && pointAt(*copiedSpline, copy.handles[0]) == QPointF(5, -5) && copy.handles[1] == -1, "pattern handle transformed and automatic handle retained");
        u.check(copiedSpline->points.size() == 7, "shared spline points copied only once");
    }
    const auto bytes = QJsonDocument(spline.toJson()).toJson();
    u.check(!circularPattern(spline, {2}, 0, 4, 360, &why) && why.contains("spline"), "circular spline refused");
    u.check(!mirrorEntities(spline, {2, 2}, 0, &why), "duplicate selection refused");
    u.check(!mirrorEntities(spline, {99}, 0, &why), "missing entity refused");
    u.check(!mirrorEntities(spline, {1}, 2, &why), "nonline axis refused");
    u.check(!rectangularPattern(spline, {1}, 0, 2, {1, 1}, "1", "1", &why), "invalid count refused");
    u.check(!circularPattern(spline, {1}, 99, 4, 360, &why), "missing centre refused");
    u.check(!projectLoops(spline, {{{0, 0}, {1, 1}}}, &why), "short loop refused");
    u.check(QJsonDocument(spline.toJson()).toJson() == bytes, "refusals preserve input bytes");
    Sketch constrained = line;
    constrained.constraints = {{0, ConstraintKind::Distance, {2, 3}, "sqrt(8)", false, std::nullopt}, {1, ConstraintKind::Horizontal, {0}, "", false, std::nullopt}};
    auto copiedConstraints = valid(rectangularPattern(constrained, {1}, 2, 1, {5, 0}, "5", "0", &why), "copy internal constraints");
    if (copiedConstraints) {
        const auto &copy = copiedConstraints->entities.last();
        const auto &c = copiedConstraints->constraints.last();
        u.check(c.kind == ConstraintKind::Distance && c.refs == QVector<int>{copy.a, copy.b} && c.expression == "sqrt(8)", "only internal constraint remapped");
    }
    constrained.constraints[0].driven = true;
    constrained.constraints[0].label = QPointF(3, 4);
    constrained.constraints.append({2, ConstraintKind::PointOnEntity, {2, 1}, "", false, std::nullopt});
    constrained.points.append({4, 2, 4});
    auto mixedRefs = valid(rectangularPattern(constrained, {1}, 2, 1, {5, 0}, "5", "0", &why), "copy typed constraint refs");
    if (mixedRefs) {
        const auto &copy = mixedRefs->entities.last();
        const auto &c = mixedRefs->constraints.last();
        u.check(c.kind == ConstraintKind::PointOnEntity && c.refs == QVector<int>{copy.a, copy.id}, "point and entity refs mapped by type");
        const auto &dimension = mixedRefs->constraints[mixedRefs->constraints.size() - 2];
        u.check(dimension.driven && dimension.label == QPointF(8, 4), "driven flag retained and label translated");
    }
    auto circularRefs = valid(circularPattern(constrained, {1}, 0, 2, 90, &why), "circular internal constraints");
    if (circularRefs) {
        const auto &copy = circularRefs->entities.last();
        u.check(circularRefs->constraints.last().refs == QVector<int>{copy.a, copy.id}, "circular typed refs remapped");
        const auto &dimension = circularRefs->constraints[circularRefs->constraints.size() - 2];
        u.near(dimension.label->x(), -9, 1e-12, "circular dimension label rotates x");
        u.near(dimension.label->y(), -2, 1e-12, "circular dimension label rotates y");
    }
    Sketch malformed = line;
    malformed.entities[1].a = 99;
    u.check(!mirrorEntities(malformed, {1}, 0, &why), "mirror dangling input refused");
    u.check(!rectangularPattern(malformed, {1}, 2, 1, {5, 0}, "5", "0", &why), "rectangular dangling input refused");
    u.check(!circularPattern(malformed, {1}, 0, 2, 90, &why), "circular dangling input refused");
    u.check(!projectLoops(malformed, {square}, &why), "project dangling input refused");
    Sketch fixedCircle = circle;
    fixedCircle.constraints = {{0, ConstraintKind::Fixed, {0}, "2,3", false, std::nullopt}, {1, ConstraintKind::Radius, {0}, "4", false, std::nullopt}};
    FluidDesign parameterDesign = FluidDesign::empty();
    decltype(parameterDesign.parameters)::value_type pitch;
    pitch.id = "pitch-id";
    pitch.name = "pitch";
    pitch.expression = "10";
    parameterDesign.parameters.append(pitch);
    auto fixedGrid = valid(rectangularPattern(fixedCircle, {0}, 2, 1, {10, 0}, "pitch", "0", &why), "rectangular fixed circle");
    if (fixedGrid) {
        const auto &copy = fixedGrid->entities.last();
        const int centre = copy.centre;
        u.check(pointAt(*fixedGrid, centre) == QPointF(12, 3), "fixed circle translated before solve");
        const auto &fixed = fixedGrid->constraints[fixedGrid->constraints.size() - 2];
        u.check(fixed.kind == ConstraintKind::Fixed && fixed.expression.contains("pitch"), "copied Fixed retains live pitch expression");
        u.check(solve(*fixedGrid, Evaluator(parameterDesign)).status != SketchStatus::Conflicting, "copied Fixed solves at initial pitch");
        parameterDesign.parameters[0].expression = "20";
        u.check(solve(*fixedGrid, Evaluator(parameterDesign)).status != SketchStatus::Conflicting, "copied Fixed solves after pitch change");
        u.near(pointAt(*fixedGrid, centre).x(), 22, 1e-10, "copied Fixed moves with pitch");
        u.near(pointAt(*fixedGrid, centre).y(), 3, 1e-10, "copied Fixed retains y after pitch change");
    }
    fixedCircle.points.append({1, 0, 0});
    auto fixedRing = valid(circularPattern(fixedCircle, {0}, 1, 2, 90, &why), "circular fixed circle");
    if (fixedRing) {
        const int centre = fixedRing->entities.last().centre;
        u.near(pointAt(*fixedRing, centre).x(), -3, 1e-12, "fixed circle rotated before solve x");
        u.near(pointAt(*fixedRing, centre).y(), 2, 1e-12, "fixed circle rotated before solve y");
        u.check(solve(*fixedRing, evaluator).status != SketchStatus::Conflicting, "rotated Fixed expressions solve");
        u.near(pointAt(*fixedRing, centre).x(), -3, 1e-12, "rotated Fixed retains x");
        u.near(pointAt(*fixedRing, centre).y(), 2, 1e-12, "rotated Fixed retains y");
    }
}
