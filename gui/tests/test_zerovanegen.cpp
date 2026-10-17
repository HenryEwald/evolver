#include "unit.h"
#include "fluid/evaluator.h"
#include "fluid/freebody.h"
#include "fluid/vaneset.h"
#include <limits>
using namespace Fluid;
namespace {
FluidDesign zeroVaneFixture()
{
    auto design = FluidDesign::empty();
    design.units.system = "dimensionless";
    design.gravity.enabled = false;
    Sketch sketch;
    sketch.id = Authoring::newAuthorId();
    sketch.name = "Vane outline";
    sketch.plane = SketchPlane::XZ;
    const QVector<QPointF> outline{{0, -1.3}, {1.3, -1.3}, {1.3, -0.6}, {0.15, -0.6},
                                   {0.15, 0.95}, {1.3, 0.95}, {1.3, 1.3}, {0, 1.3}};
    for (int i = 0; i < outline.size(); ++i) {
        sketch.points.append({i, outline[i].x(), outline[i].y()});
        SketchEntity edge;
        edge.id = i;
        edge.kind = EntityKind::Line;
        edge.a = i;
        edge.b = (i + 1) % outline.size();
        sketch.entities.append(edge);
    }
    design.sketches.append(sketch);
    Feature vane;
    vane.id = Authoring::newAuthorId();
    vane.name = "Radial vanes";
    vane.kind = FeatureKind::Plate;
    vane.role = Role::Obstacle;
    vane.sketch = sketch.id;
    vane.dims = {{"thickness", "zero"}, {"half_thickness", "unused_invalid"}, {"copies", "4"}};
    design.features.append(vane);
    return design;
}
FreeBodyConstraints collectZero(const FluidDesign &design, bool *unusedEvaluated = nullptr)
{
    Evaluator evaluator(design);
    return freeBodyConstraints(design, {}, 1, [&](const QString &expression) {
        if (unusedEvaluated && expression == "unused_invalid")
            *unusedEvaluated = true;
        QString why;
        return evaluator.value(expression, &why).value_or(std::numeric_limits<double>::quiet_NaN());
    });
}
QStringList fields(const FreeBodyConstraints &result)
{
    QStringList list;
    for (const auto &constraint : result.constraints)
        list.append(constraint.formula);
    return list;
}
}
UNIT_SUITE(fluidZeroFreeBody)
{
    auto design = zeroVaneFixture();
    const auto before = design.serialize();
    bool unusedEvaluated = false;
    const auto result = collectZero(design, &unusedEvaluated);
    u.check(result.errors.isEmpty(), "homework zero obstacle accepted: " + result.errors.join("; "));
    u.check(result.zeroPlates.size() == 1 && result.zeroCounts == QVector<int>{4}
        && result.zeroFeatures == QVector<Id>{design.features[0].id}
        && result.zeroAxisPoints.size() == 1 && result.zeroAxisDirections.size() == 1,
        "one base descriptor and aligned four-copy provenance");
    u.check(result.obstacles.isEmpty() && result.obstacleFeatures.isEmpty() && result.constraints.isEmpty(),
        "zero mode emits no finite obstacles or distance fields");
    u.check(!unusedEvaluated && before == design.serialize(), "unused invalid thickness is not evaluated; collection preserves document");
    if (result.zeroPlates.isEmpty())
        return;
    QString error;
    auto set = radialVanes(result.zeroPlates[0], result.zeroAxisPoints[0], result.zeroAxisDirections[0], 4, &error);
    const auto tank = domedTank({}, {0, 0, 1}, 1, 1.2, 0.5, 0.5);
    const auto opening = set ? vaneWindow(*set, tank, &error) : std::optional<VaneWindow>{};
    u.check(opening && opening->s0 == 0.15 && opening->t0 == -0.6 && opening->t1 == 0.95,
        "collected homework sketch derives the reference opening: " + error);

    // A global rotation turns the XZ sketch into YZ; translation also moves its copy axis.
    auto placed = design;
    placed.features[0].rotationDegrees = "90";
    placed.features[0].origin = {"2", "3", "4"};
    placed.features[0].dims["copy_axis_point"] = "2,3,4";
    const auto moved = collectZero(placed);
    u.check(moved.errors.isEmpty() && moved.zeroPlates.size() == 1, "placed radial obstacle accepted");
    if (!moved.zeroPlates.isEmpty()) {
        const auto &plate = moved.zeroPlates[0];
        u.near(norm(plate.origin - Vec3{2, 3, 4}), 0, 1e-12, "origin translated once");
        u.near(norm(plate.eu - Vec3{0, 1, 0}), 0, 1e-12, "base rotated once");
        u.near(norm(plate.ev - Vec3{0, 0, 1}), 0, 1e-12, "axial frame preserved");
        u.near(norm(moved.zeroAxisPoints[0] - Vec3{2, 3, 4}), 0, 1e-12, "copy axis uses same model coordinates");
    }
    auto csv = design;
    csv.features[0].dims["copy_axis_dir"] = "0,0,maximum(1,2)";
    const auto nested = collectZero(csv);
    u.check(nested.errors.isEmpty() && nested.zeroAxisDirections[0].z == 2, "nested comma expression in axis preserved");
    for (const auto &count : QStringList{"1", "2.5", "1001", "bad_count"}) {
        auto invalid = design;
        invalid.features[0].dims["copies"] = count;
        const auto rejected = collectZero(invalid);
        u.check(!rejected.errors.isEmpty() && rejected.errors.join(" ").contains("Radial vanes:")
            && rejected.zeroPlates.isEmpty(), "invalid copy count refused with feature name: " + count);
    }
    for (const auto &axis : QStringList{"0,0,0", "0,1,0", "0,0", "0,0,unknown"}) {
        auto invalid = design;
        invalid.features[0].dims["copy_axis_dir"] = axis;
        const auto rejected = collectZero(invalid);
        u.check(!rejected.errors.isEmpty() && rejected.errors.join(" ").contains("Radial vanes:")
            && rejected.zeroPlates.isEmpty(), "invalid copy axis refused with feature name: " + axis);
    }
    auto badPoint = design;
    badPoint.features[0].dims["copy_axis_point"] = "0,unknown,0";
    const auto badPointResult = collectZero(badPoint);
    u.check(badPointResult.zeroPlates.isEmpty() && badPointResult.errors.join(" ").contains("Radial vanes:"),
        "nonfinite copy point refused with feature name");
    auto across = design;
    for (auto &p : across.sketches[0].points)
        p.x -= 0.5;
    const auto rejected = collectZero(across);
    u.check(rejected.zeroPlates.isEmpty() && rejected.errors.join(" ").contains("one side"), "outline across axis refused");
    auto unknown = design;
    unknown.features[0].dims["thickness"] = "paper";
    u.check(collectZero(unknown).errors.join(" ").contains("unknown obstacle thickness mode"), "unknown thickness refused");

    auto finite = design;
    finite.features[0].dims.remove("thickness");
    finite.features[0].dims["half_thickness"] = "0.02";
    const auto legacy = collectZero(finite);
    finite.features[0].dims["thickness"] = "finite";
    const auto explicitFinite = collectZero(finite);
    u.check(legacy.errors.isEmpty() && explicitFinite.errors.isEmpty() && fields(legacy) == fields(explicitFinite)
        && legacy.obstacles.size() == 4 && legacy.constraints.size() == 2 && legacy.zeroPlates.isEmpty(),
        "missing mode retains finite field text and opposing copies union into two fields");
    finite.features[0].dims.remove("half_thickness");
    finite.parameters.append({Authoring::newAuthorId(), "L", "2", false});
    u.check(collectZero(finite).errors.contains("L is reserved for the dimensionless obstacle length scale"),
        "finite mode retains reserved L validation");
    finite.features[0].dims["thickness"] = "zero";
    u.check(collectZero(finite).errors.isEmpty(), "zero mode does not use finite thickness L context");
}
