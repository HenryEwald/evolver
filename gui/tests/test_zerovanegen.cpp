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
#include "fluid/zerovanegen.h"
#include "fluid/vecmath.h"
#include "authoring/programsource.h"
#include <QFile>
namespace {
Sketch polygon(const QVector<QPointF> &points,SketchPlane plane)
{
    Sketch s;s.id=Authoring::newAuthorId();s.plane=plane;
    for(int i=0;i<points.size();++i) {
        s.points.append({i,points[i].x(),points[i].y()});
        s.entities.append({i,EntityKind::Line,i,(i+1)%points.size()});
    }
    return s;
}
FluidDesign design()
{
    auto d=FluidDesign::empty();d.units.system="dimensionless";d.gravity.enabled=false;
    d.fluids[0].density="1";d.fluids[1].density="0";d.fluids[1].tension="1";
    auto gas=polygon({{0.9,0},{0,0.9},{-0.9,0},{0,-0.9}},SketchPlane::XY);
    for(int i=0;i<4;++i) {
        const auto p=gas.points[i];gas.points.append({i+4,p.x/3,p.y/3});
        gas.entities.append({i+4,EntityKind::Line,i+4,(i+1)%4+4});
    }
    const auto vane=polygon({{0,-1.3},{1.3,-1.3},{1.3,-0.6},{0.15,-0.6},{0.15,0.95},{1.3,0.95},{1.3,1.3},{0,1.3}},SketchPlane::XZ);
    d.sketches={gas,vane};
    Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.kind=FeatureKind::DomedTank;tank.role=Role::Wall;
    tank.dims={{"radius","1"},{"length","1.2"},{"low_aspect","0.5"},{"high_aspect","0.5"},{"wall","0.05"}};
    Feature body;body.id=Authoring::newAuthorId();body.name="Gas";body.kind=FeatureKind::Extrude;body.role=Role::Gas;
    body.fluid=d.fluids[1].id;body.sketch=gas.id;body.distance="0.4";body.symmetric=true;
    Feature obstacle;obstacle.id=Authoring::newAuthorId();obstacle.name="Vanes";obstacle.kind=FeatureKind::Plate;obstacle.role=Role::Obstacle;
    obstacle.sketch=vane.id;obstacle.dims={{"thickness","zero"},{"copies","4"}};
    d.features={tank,body,obstacle};d.angles={{body.fluid,tank.id,"0"}};
    return d;
}
}
UNIT_SUITE(fluidZeroVaneGenerator)
{
    const auto d=design();const auto l=zeroVaneLayout(d);
    const auto originalBytes=d.serialize();
    u.check(l.errors.isEmpty(),"complete layout: "+l.errors.join("; "));
    if(!l.errors.isEmpty())return;
    u.near(l.seed.volume,0.576,1e-12,"annulus volume");
    const auto s=generate(d);
    u.check(s.errors.isEmpty(),"typed generator: "+s.errors.join("; "));
    if(!s.errors.isEmpty())return;
    const auto text=emitDatafile(s);
    u.check(!text.isEmpty()&&s.seam.enabled&&text.startsWith(s.provenance.toUtf8()),"provenance and emit");
    const auto imported=Authoring::importProgramText(s.program.emitReadSection(1).source);
    u.check(imported.valid&&imported.opaque.isEmpty(),"emitted Program reimports without opaque blocks");
    // Optional acceptance artifact, generated through the production entry point.
    const auto exportPath=qEnvironmentVariable("ZV_TASK7_EXPORT");
    if(!exportPath.isEmpty()) {
        QFile file(exportPath);
        u.check(file.open(QIODevice::WriteOnly)&&file.write(text)==text.size(),"export production datafile");
    }
    u.check(!text.contains("fluid_obstacle_"),"no finite-obstacle hooks");
    u.check(s.bodyMomentQuantities.value("1").size()==3&&text.contains("fluid_report"),"report and moments");
    u.check(s.model.edges.size()==l.seed.edges&&s.model.facets.size()==l.seed.mesh.triangles.size(),"complete topology records");
    const auto again=generate(d);
    u.check(d.serialize()==originalBytes,"generation preserves default JSON bytes");
    u.check(s.model.vertices[0].authorId==again.model.vertices[0].authorId,"stable generated geometry identities");
    u.check(s.model.quantities.last().authorId==again.model.quantities.last().authorId&&
        s.model.methodInstances.last().authorId==again.model.methodInstances.last().authorId,"stable generated moment identities");
    u.check(s.model.constraints.first().global&&s.model.constraints.first().nonnegative&&s.model.constraints.first().sourceLabel=="1","tank containment label and flags");
    for(const auto &variant:standardSeeds(4)) {
        auto seeded=d;seeded.features[1].dims["seed_state"]=seedStateText(variant.state);
        const auto open=generate(seeded);
        QString seedFill,ringFill;
        for(const auto &p:open.model.parameters)if(p.name=="fluid_fill")seedFill=p.value;
        for(const auto &p:s.model.parameters)if(p.name=="fluid_fill")ringFill=p.value;
        u.check(open.errors.isEmpty()&&open.seam.expectedEuler==summarizeSeed(variant.state,4).euler&&open.seam.meshTarget==s.seam.meshTarget,
            variant.name+" closed oriented seed: "+open.errors.join("; "));
        u.check(seedFill==ringFill,variant.name+" retains the requested full-annulus fill");
    }
    auto placed=d;
    for(auto &feature:placed.features) {
        feature.origin={"2","3","4"};feature.rotationDegrees="90";
    }
    placed.features[2].dims["copy_axis_point"]="2,3,4";
    const auto moved=zeroVaneLayout(placed);
    u.check(moved.errors.isEmpty(),"translated and rotated layout: "+moved.errors.join("; "));
    u.near(moved.seed.volume,l.seed.volume,1e-12,"placed volume unchanged");
    auto scaled=d;scaled.units.lengthScale="2";
    const auto rescaled=zeroVaneLayout(scaled);
    u.check(rescaled.errors.isEmpty(),"explicit model scale accepted: "+rescaled.errors.join("; "));
    u.near(rescaled.seed.volume,l.seed.volume/8,1e-12,"model scale applied once");
    bool tags=true;
    for(const auto &edge:s.model.edges)tags=tags&&edge.properties.constraints.contains(s.model.constraints.first().authorId)&&edge.properties.constraints.size()>1;
    for(const auto &facet:s.model.facets)tags=tags&&facet.properties.constraints.contains(s.model.constraints.first().authorId)&&facet.properties.constraints.size()>1;
    u.check(tags,"edges and facets carry inheritance tags independently");
    auto tension=d;tension.fluids[1].tension="2";
    const auto doubled=generate(tension);
    u.check(doubled.errors.isEmpty()&&doubled.model.facets.first().properties.density=="2","non-unit dimensionless surface tension preserved");
    auto saved=d;saved.features[1].dims["seed_variants"]=seedVariantsText(standardSeeds(4));
    const auto variants=generate(saved);
    u.check(variants.errors.isEmpty()&&variants.seam.variants.size()==4,"all valid saved variants retained");
    auto fillDesign=d;fillDesign.features[1].dims["extent"]="fill";fillDesign.features[1].dims["extent_value"]="0.8";
    fillDesign.features[1].dims["seed_state"]=seedStateText(standardSeeds(4)[2].state);
    const auto fillStudy=generate(fillDesign);
    double requestedFill=0;
    for(const auto &p:fillStudy.model.parameters)if(p.name=="fluid_fill")requestedFill=p.value.toDouble();
    u.check(fillStudy.errors.isEmpty(),"fill extent with W2: "+fillStudy.errors.join("; "));
    u.near(requestedFill,.8,1e-12,"partial seed preserves exact requested fill");
    auto rejected=[&](FluidDesign bad,const QString &label) {
        const auto refused=generate(bad);
        u.check(!refused.errors.isEmpty()&&emitDatafile(refused).isEmpty(),label+": "+refused.errors.join("; "));
    };
    auto bad=d;bad.units.system="si";rejected(bad,"SI refused");
    bad=d;bad.features[1].gasModel="ideal_gas";rejected(bad,"ideal gas refused");
    bad=d;bad.features[1].role=Role::Liquid;rejected(bad,"liquid refused");
    bad=d;bad.features[1].dims["seed_state"]=" ";rejected(bad,"nonempty malformed seed refused");
    bad=d;bad.features[1].dims["seed_variants"]="broken";rejected(bad,"malformed variant retained as error");
    bad=d;bad.features[2].dims["applies_to"]="missing";rejected(bad,"mismatched scope refused");
    bad=d;bad.features[2].dims["copies"]="6";rejected(bad,"display patch overflow refused");
    bad=d;bad.parameters.append({Authoring::newAuthorId(),"fluid_fill","0.4",true});rejected(bad,"header control collision refused");
    bad=d;bad.features[1].rotationDegrees="15";bad.features[1].rotationAxis={"1","0","0"};rejected(bad,"noncoaxial extrusion refused");
    bad=d;bad.features.append(bad.features[2]);bad.features.last().id=Authoring::newAuthorId();bad.features.last().dims.remove("thickness");rejected(bad,"mixed finite obstacle refused");
    bad=d;bad.features[1].dims["seed_state"]="keep=1010;open=0000";rejected(bad,"disconnected seed refused");
    bad=d;bad.features[1].dims["seed_variants"]="good|keep=1111;open=1111|1\nbroken";rejected(bad,"partial variant parse refused");
    bad=d;bad.features[1].distance="3";rejected(bad,"start outside tank refused");
    bad=d;bad.sketches[0].entities.removeLast();rejected(bad,"open annulus refused");
    bad=d;bad.angles[0].degrees="90";rejected(bad,"non-film-separated tank refused");
    bad=d;bad.mesh.order="quadratic";rejected(bad,"unsupported audit element order refused");
    bad=d;bad.features[1].kind=FeatureKind::Sphere;rejected(bad,"non-extruded Gas refused");
    bad=d;bad.features[0].kind=FeatureKind::CylinderTank;rejected(bad,"unsupported container refused");
    bad=d;bad.features[2].role=Role::Film;bad.features.append(d.features[2]);rejected(bad,"extra physical film refused");
    bad=d;bad.sweep.step="1e-100";rejected(bad,"unbounded sweep refused");
    bad=d;bad.sweep.body="missing";rejected(bad,"mismatched sweep body refused");
    bad=d;bad.parameters.append({Authoring::newAuthorId(),"fluid_relax_iterations","1",true});rejected(bad,"generated Program symbol collision refused");
}
