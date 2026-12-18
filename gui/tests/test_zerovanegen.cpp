#include "unit.h"
#include "fluid/evaluator.h"
#include "fluid/freebody.h"
#include "fluid/vaneset.h"
#include "fluid/templates.h"
#include "fluid/seedvariants.h"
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
    bad=d;bad.features[2].dims["copies"]="17";
    const auto planes=generate(bad);
    u.check(planes.errors.join(" ").contains("more than 16 constraints")&&emitDatafile(planes).isEmpty(),
        "display selection overflow refused: "+planes.errors.join("; "));
    auto twelve=d;twelve.features[2].dims["copies"]="12";
    const auto many=generate(twelve);
    u.check(many.errors.isEmpty()&&emitDatafile(many).contains("define gui_constraint_patches real[37][7]"),
        "37 patch rows are sized to the display: "+many.errors.join("; "));
    u.check(emitDatafile(generate(d)).contains("define gui_constraint_patches real[16][7]"),
        "a display within 16 rows keeps the original array");
    // A frame vane: the opening is a hole in the outline and stops short of the wall.
    auto frame=d;
    auto &outline=frame.sketches[1];
    outline=polygon({{0,-1.3},{1.3,-1.3},{1.3,1.3},{0,1.3}},SketchPlane::XZ);
    outline.id=frame.features[2].sketch;
    const QVector<QPointF> hole{{0.15,-0.6},{0.95,-0.6},{0.95,0.95},{0.15,0.95}};
    for(int i=0;i<4;++i) {
        outline.points.append({i+4,hole[i].x(),hole[i].y()});
        outline.entities.append({i+4,EntityKind::Line,i+4,(i+1)%4+4});
    }
    const auto framed=zeroVaneLayout(frame);
    u.check(framed.errors.isEmpty(),"frame vane layout: "+framed.errors.join("; "));
    u.check(framed.set.window.s0==0.15&&framed.set.window.s1==0.95&&framed.set.window.wall==1
        &&framed.set.window.t0==-0.6&&framed.set.window.t1==0.95,"frame opening is the hole");
    u.check(framed.constraints.list.size()>4&&framed.constraints.list[4+2].expression=="(x-0.15)*(0.95-x)","frame window constraint stops at s1");
    const auto frameText=emitDatafile(generate(frame));
    u.check(!frameText.isEmpty()&&frameText.contains(" <= 0.95"),"frame audit bounds the opening at s1");
    auto rows=[](const QByteArray &text) {
        return QString::fromUtf8(text).split(QChar(10)).filter(QRegularExpression("^gui_constraint_patches.[0-9]+..1. := ")).size();
    };
    u.check(rows(frameText)==17&&frameText.contains("real[17][7]"),"frame display: the tank plus 4 copies x 4 pieces");
    auto eight=frame;eight.features[2].dims["copies"]="8";
    const auto eightText=emitDatafile(generate(eight));
    u.check(rows(eightText)==33,"frame with eight copies: "+QString::number(rows(eightText))+" rows");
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
#include "zerovanefixture.h"
#include "authoring/sourceimport.h"
#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <array>
namespace zvequiv {
// Task 2's explicit hand-to-generated constraint name map; the tank stays label 1.
const QMap<QString,QString> handNames{{"1","1"},{"ypos","zv_lock_1"},{"xpos","zv_lock_2"},{"xneg","zv_lock_3"},{"yneg","zv_lock_4"},
    {"yzero","zv_plane_1"},{"xzero","zv_plane_2"},{"xpv","zv_win_1"},{"ypv","zv_win_2"},{"xnv","zv_win_3"},
    {"ynv","zv_win_4"},{"vz","zv_height"}};
// The fan Evolver applies at load to a facet with more than three edges: a
// centre vertex at the mean of its corners carrying the facet's constraints,
// spokes from each corner carrying them too, triangles (tail, head, centre).
struct Mesh {
    QVector<Vec3> v;QVector<QStringList> vtags;
    QMap<QPair<int,int>,QStringList> edges;
    QVector<std::array<int,3>> tri;QVector<QStringList> ttags;
    double volume=NAN;
    int explicitTankEdges=0,explicitTankFacets=0,sourceEdges=0,sourceFacets=0;
    QStringList errors;
};
// Constraint 1 is global in both models, so explicit membership in it is not
// compared per element (Evolver's own dump omits it); it is counted separately.
QStringList tagsOf(const Authoring::ModelDocument &m,const QVector<Authoring::AuthorId> &ids,bool hand,int *tank=nullptr)
{
    QStringList out;
    for(const auto &id:ids)
        for(const auto &c:m.constraints)
            if(c.authorId==id) {
                if(c.sourceLabel=="1"){if(tank)++*tank;continue;}
                out.append(hand?handNames.value(c.sourceLabel,"unmapped:"+c.sourceLabel):c.sourceLabel);
            }
    out.sort();
    return out;
}
Mesh meshOf(const Authoring::ModelDocument &m,bool hand)
{
    Mesh out;QMap<QString,int> index;
    for(const auto &v:m.vertices) {
        if(v.properties.fixed)continue;   // the hand's bare tank outline
        Vec3 p;double *c[]={&p.x,&p.y,&p.z};bool ok=v.coordinates.size()==3;
        for(int j=0;ok&&j<3;++j) {
            const auto value=m.advisoryValue(v.coordinates[j]);
            ok=value&&std::isfinite(*value);if(ok)*c[j]=*value;
        }
        if(!ok){out.errors.append("vertex "+v.sourceLabel+" coordinates");continue;}
        index[v.authorId]=out.v.size();out.v.append(p);out.vtags.append(tagsOf(m,v.properties.constraints,hand));
    }
    QMap<QString,QPair<int,int>> ends;
    for(const auto &e:m.edges) {
        if(!index.contains(e.tail)||!index.contains(e.head))continue;
        const int a=index[e.tail],b=index[e.head];ends[e.authorId]={a,b};++out.sourceEdges;
        int tank=0;out.edges[qMakePair(std::min(a,b),std::max(a,b))]=tagsOf(m,e.properties.constraints,hand,&tank);
        if(tank)++out.explicitTankEdges;
    }
    for(const auto &f:m.facets) {
        QVector<int> from,to;
        for(const auto &r:f.boundary) {
            if(!ends.contains(r.target)){out.errors.append("facet "+f.sourceLabel+" edge");break;}
            const auto e=ends[r.target];from.append(r.reversed?e.second:e.first);to.append(r.reversed?e.first:e.second);
        }
        for(int i=0;i<from.size();++i)
            if(to[i]!=from[(i+1)%from.size()])out.errors.append("facet "+f.sourceLabel+" open loop");
        int tank=0;const auto tags=tagsOf(m,f.properties.constraints,hand,&tank);
        ++out.sourceFacets;if(tank)++out.explicitTankFacets;
        if(from.size()==3){out.tri.append({from[0],from[1],from[2]});out.ttags.append(tags);continue;}
        Vec3 centre;
        for(int i:from)centre=centre+out.v[i];
        const int c=out.v.size();out.v.append(centre*(1.0/from.size()));out.vtags.append(tags);
        for(int i=0;i<from.size();++i) {
            out.edges[qMakePair(std::min(from[i],c),std::max(from[i],c))]=tags;
            out.tri.append({from[i],to[i],c});out.ttags.append(tags);
        }
    }
    if(m.bodies.size()==1&&m.bodies[0].targetVolume) {
        const auto value=m.advisoryValue(*m.bodies[0].targetVolume);
        if(value)out.volume=*value;
    }
    return out;
}
std::array<int,3> canonical(std::array<int,3> t)
{
    while(t[0]>t[1]||t[0]>t[2])t={t[1],t[2],t[0]};
    return t;
}
struct Compared { int vertices=0,edges=0,facets=0,vertexTags=0,edgeTags=0,facetTags=0;QStringList problems; };
// Every hand element must match exactly one generated element at `tolerance`.
Compared compare(const Mesh &hand,const Mesh &gen,const std::function<Vec3(Vec3)> &place,double tolerance)
{
    Compared c;
    if(hand.v.size()!=gen.v.size()||hand.edges.size()!=gen.edges.size()||hand.tri.size()!=gen.tri.size())
        c.problems.append(QString("counts hand %1/%2/%3 generated %4/%5/%6").arg(hand.v.size()).arg(hand.edges.size()).arg(hand.tri.size())
            .arg(gen.v.size()).arg(gen.edges.size()).arg(gen.tri.size()));
    QVector<int> map(hand.v.size(),-1);QSet<int> used;
    for(int i=0;i<hand.v.size();++i) {
        // A seam loop duplicated for two caps has coincident copies; only
        // their sector locks tell them apart, so they match by tags too.
        const auto p=place(hand.v[i]);
        QVector<int> near;
        for(int j=0;j<gen.v.size();++j) {
            const auto d=gen.v[j]-p;
            if(std::max({std::fabs(d.x),std::fabs(d.y),std::fabs(d.z)})<=tolerance)near.append(j);
        }
        if(near.size()>1) {
            QVector<int> tagged;
            for(int j:near)if(gen.vtags[j]==hand.vtags[i])tagged.append(j);
            if(tagged.size()!=1){c.problems.append(QString("hand vertex %1 ambiguous").arg(i));continue;}
            near=tagged;
        }
        if(near.isEmpty()){c.problems.append(QString("hand vertex %1 unmatched").arg(i));continue;}
        if(used.contains(near[0])){c.problems.append(QString("hand vertex %1 reuses a generated vertex").arg(i));continue;}
        map[i]=near[0];used.insert(near[0]);
        ++c.vertices;
        if(hand.vtags[i]==gen.vtags[map[i]])++c.vertexTags;
        else c.problems.append("vertex tags "+hand.vtags[i].join(" ")+" vs "+gen.vtags[map[i]].join(" "));
    }
    if(c.vertices!=hand.v.size())return c;
    for(auto it=hand.edges.cbegin();it!=hand.edges.cend();++it) {
        const int a=map[it.key().first],b=map[it.key().second];
        const auto key=qMakePair(std::min(a,b),std::max(a,b));
        if(!gen.edges.contains(key)){c.problems.append("edge unmatched");continue;}
        ++c.edges;
        if(gen.edges[key]==it.value())++c.edgeTags;else c.problems.append("edge tags "+it.value().join(" ")+" vs "+gen.edges[key].join(" "));
    }
    QMap<std::array<int,3>,QStringList> generated;
    for(int i=0;i<gen.tri.size();++i)generated[canonical(gen.tri[i])]=gen.ttags[i];
    for(int i=0;i<hand.tri.size();++i) {
        const auto t=canonical({map[hand.tri[i][0]],map[hand.tri[i][1]],map[hand.tri[i][2]]});
        if(!generated.contains(t)){c.problems.append("oriented triangle unmatched");continue;}
        ++c.facets;
        if(generated[t]==hand.ttags[i])++c.facetTags;else c.problems.append("facet tags "+hand.ttags[i].join(" ")+" vs "+generated[t].join(" "));
    }
    return c;
}
// Outward closed manifold: every edge on exactly two triangles in opposite directions.
struct Topology { bool manifold=false;int euler=0;double volume=0; };
Topology topology(const Mesh &m)
{
    Topology t;QMap<QPair<int,int>,QPair<int,int>> uses;
    for(const auto &f:m.tri) {
        t.volume+=dot(m.v[f[0]],cross(m.v[f[1]],m.v[f[2]]))/6;
        for(int j=0;j<3;++j) {
            const int a=f[j],b=f[(j+1)%3];auto &u=uses[qMakePair(std::min(a,b),std::max(a,b))];
            ++u.first;u.second+=a<b?1:-1;
        }
    }
    t.manifold=uses.size()==m.edges.size();
    for(auto it=uses.cbegin();it!=uses.cend();++it)t.manifold=t.manifold&&m.edges.contains(it.key())&&it->first==2&&it->second==0;
    t.euler=m.v.size()-m.edges.size()+m.tri.size();
    return t;
}
// The advisory evaluator has no conditional operator; both tank formulas are
// `(a > b) ? (u) : (v)` chains, so split those at depth 0 and evaluate the parts.
std::optional<double> conditionalValue(const Authoring::ModelDocument &m,QString text)
{
    text=text.trimmed();
    auto topLevel=[](const QString &t,const QString &marks) {
        QVector<int> at;int depth=0;
        for(int i=0;i<t.size();++i) {
            if(t[i]=='(')++depth;else if(t[i]==')')--depth;
            else if(depth==0&&marks.contains(t[i]))at.append(i);
        }
        return at;
    };
    auto unwrap=[](QString t) {
        t=t.trimmed();
        while(t.startsWith('(')) {
            int depth=0,close=-1;
            for(int i=0;i<t.size()&&close<0;++i){if(t[i]=='(')++depth;else if(t[i]==')'&&--depth==0)close=i;}
            if(close!=t.size()-1)break;
            t=t.mid(1,t.size()-2).trimmed();
        }
        return t;
    };
    text=unwrap(text);
    const auto marks=topLevel(text,"?:");
    if(marks.isEmpty()||text[marks[0]]!='?')return m.advisoryValue(text);
    int nested=0,colon=-1;
    for(int i=1;i<marks.size()&&colon<0;++i){if(text[marks[i]]=='?')++nested;else if(nested--==0)colon=marks[i];}
    if(colon<0)return std::nullopt;
    const QString condition=unwrap(text.left(marks[0]));
    const auto compare=topLevel(condition,"<>");
    if(compare.size()!=1)return std::nullopt;
    const auto a=conditionalValue(m,condition.left(compare[0])),b=conditionalValue(m,condition.mid(compare[0]+1));
    if(!a||!b)return std::nullopt;
    const bool holds=condition[compare[0]]=='>'?*a>*b:*a<*b;
    return conditionalValue(m,holds?text.mid(marks[0]+1,colon-marks[0]-1):text.mid(colon+1));
}
std::optional<double> formulaAt(const Authoring::ModelDocument &m,QString formula,Vec3 p)
{
    formula=formula.left(formula.lastIndexOf('=')).trimmed();
    const double c[]={p.x,p.y,p.z};const QStringList axes{"x","y","z"};
    for(int j=0;j<3;++j)formula.replace(QRegularExpression("\\b"+axes[j]+"\\b"),"("+QString::number(c[j],'g',17)+")");
    return conditionalValue(m,formula);
}
const Authoring::Constraint *constraintNamed(const Authoring::ModelDocument &m,const QString &label)
{
    for(const auto &c:m.constraints)if(c.sourceLabel==label)return &c;
    return nullptr;
}
// Empty when the hand and generated formulas agree at every sample (generated
// evaluated at the placed point) to 1e-12 with the same inequality flag.
QString formulaDifference(const Authoring::ModelDocument &hand,const QString &handLabel,const Authoring::ModelDocument &gen,
                          const QString &genLabel,const QVector<Vec3> &samples,const std::function<Vec3(Vec3)> &place)
{
    const auto *h=constraintNamed(hand,handLabel),*g=constraintNamed(gen,genLabel);
    if(!h||!g)return " missing";
    if(h->nonnegative!=g->nonnegative)return " inequality flag differs";
    for(const auto &p:samples) {
        const auto a=formulaAt(hand,h->formula,p),b=formulaAt(gen,g->formula,place(p));
        if(!a||!b||!(std::fabs(*a-*b)<=1e-12))
            return QString(" at %1,%2,%3: %4 vs %5").arg(p.x).arg(p.y).arg(p.z)
                .arg(a?QString::number(*a,'g',17):"unevaluated").arg(b?QString::number(*b,'g',17):"unevaluated");
    }
    return {};
}
QString root()
{
    QDir directory=QDir::current();
    while(!directory.exists("fe/vanetank-zero-thickness.fe"))
        if(!directory.cdUp())return {};
    return directory.absolutePath();
}
Authoring::ModelDocument importHand(const QString &path,QString *why)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)){*why="cannot read "+path;return {};}
    const auto source=Authoring::SourceDocument::importRoot(file.readAll(),path);
    if(!source.hasValidDocument())*why="hand import failed: "+path;
    return source.document();
}
QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
}
Vec3 rotate(Vec3 axis,double degrees,Vec3 p)
{
    const auto k=unit(axis);const double a=degrees*std::acos(-1.0)/180;
    return p*std::cos(a)+cross(k,p)*std::sin(a)+k*(dot(k,p)*(1-std::cos(a)));
}
QString sha(const QByteArray &bytes){return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();}
// Compare the historical baseline across generated identity schemes (D-223).
// Preserve every identity from the immutable fixture, including its parameters.
QByteArray withoutAuthorIds(const QByteArray &bytes,const Fluid::FluidDesign &input)
{
    static const QRegularExpression id("[0-9a-f]{8}-[0-9a-f]{4}-[45][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}");
    QString text=QString::fromUtf8(bytes);const auto source=input.serialize();
    QVector<QRegularExpressionMatch> matches;auto found=id.globalMatch(text);
    while(found.hasNext())matches.append(found.next());
    for(auto it=matches.crbegin();it!=matches.crend();++it)
        if(!source.contains(it->captured().toUtf8()))text.replace(it->capturedStart(),it->capturedLength(),"*");
    return text.toUtf8();
}
// SHA-256 of the finite fixture's emitted datafile, AuthorIds removed, at the
// implementation baseline 082632cf (before any zero-vane code), same pinned kit,
// updated for FIX-008: the rim frame of a quarter-turn rotation is exact, so the
// 6.1e-17 cross terms in rimu and rimnormal are gone (no other byte changes).
const QString finiteBaselineSha="dc2399e607cffd845147b78a2a3545b59f58c662d281b08a6f2b284962631a20";
QString fillOf(const GeneratedStudy &s)
{
    for(const auto &p:s.model.parameters)if(p.name=="fluid_fill")return p.value;
    return {};
}
}
UNIT_SUITE(fluidZeroVaneEquivalence)
{
    using namespace zvequiv;
    FluidDesign base;
    const auto refused=ZeroVaneFixture::build(&base);
    u.check(refused.isEmpty(),"fixture built through Design commands: "+refused);
    if(!refused.isEmpty())return;
    const auto originalBytes=base.serialize();
    const QString repository=root();
    u.check(!repository.isEmpty(),"repository root with the hand reference");
    QString why;
    const auto ring=importHand(repository+"/fe/vanetank-zero-thickness.fe",&why);
    u.check(why.isEmpty(),"hand ring imports through the Authoring importer: "+why);
    // The independent seed transformer, unchanged, from the same hand ring.
    QTemporaryDir seeds;
    const auto node=QStandardPaths::findExecutable("node");
    QProcess process;process.setWorkingDirectory(repository);
    process.start(node,{repository+"/planning/fluid/validation/PT2-ring-seeds.cjs",seeds.path(),repository+"/fe/vanetank-zero-thickness.fe"});
    const bool ran=!node.isEmpty()&&process.waitForFinished(60000)&&process.exitStatus()==QProcess::NormalExit&&process.exitCode()==0;
    u.check(seeds.isValid()&&ran,"PT2-ring-seeds.cjs ran with node: "+node+" "+QString::fromUtf8(process.readAllStandardError()).left(200));
    if(!why.isEmpty()||!ran)return;
    const QString emitDir=qEnvironmentVariable("ZV_EMIT_DIR");
    if(!emitDir.isEmpty())QDir().mkpath(emitDir);
    QJsonArray manifest;QStringList record;
    auto emitFile=[&](const QString &name,const QByteArray &bytes) {
        if(emitDir.isEmpty())return;
        QFile file(QDir(emitDir).filePath(name));
        u.check(file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size(),"emitted "+name);
    };
    auto caseRecord=[&](const QString &caseName,const QString &file,const GeneratedStudy &s,const QByteArray &bytes,
                        const FluidDesign &d,const QString &hand) {
        QJsonArray pushes;
        for(const auto &p:d.sweep.pushes)pushes.append(p.x+","+p.y+","+p.z);
        manifest.append(QJsonObject{{"case",caseName},{"model",file},{"sha256",sha(bytes)},{"seed",seedStateText(s.seam.state)},
            {"seed_name",summarizeSeed(s.seam.state,4).name},{"euler",s.seam.expectedEuler},
            {"target_volume",s.model.bodies.value(0).targetVolume.value_or(QString())},{"mesh_target",s.seam.meshTarget},
            {"bond",d.gravity.bond},{"requested_bond",s.requestedBaseBond},
            {"acceleration",shortest(s.seam.acceleration.x)+","+shortest(s.seam.acceleration.y)+","+shortest(s.seam.acceleration.z)},
            {"start_fill",fillOf(s)},{"sweep_from",d.sweep.from},{"sweep_to",d.sweep.to},{"sweep_step",d.sweep.step},{"pushes",pushes},
            {"push_bond",d.sweep.pushBond},{"max_iterations",d.sweep.maxIterations},{"refinements",d.study.refinements},
            {"generator_defaults","SeamProgramInputs pushSteps 30, polishIterations 1500"},{"hand_reference",hand}});
    };
    QMap<QString,QByteArray> emitted;
    const auto variants=standardSeeds(4);
    const auto authored=loadTemplate(":/fluid/templates/15-zero-vane-tank.fe",&why);
    u.check(authored.has_value(),"production-authored template15 loads for equivalence: "+why);
    for(const QString name:{"W1","W2","W3","W4"}) {
        auto d=base;
        for(const auto &v:variants)if(v.name.startsWith(name))d.features[1].dims["seed_state"]=seedStateText(v.state);
        const auto s=generate(d);
        u.check(s.errors.isEmpty()&&s.seam.enabled,name+" generated: "+s.errors.join("; "));
        if(!s.errors.isEmpty())continue;
        const auto bytes=emitDatafile(s);emitted[name]=bytes;
        const auto handModel=name=="W4"?ring:importHand(seeds.path()+"/seed-"+name+".fe",&why);
        u.check(why.isEmpty(),name+" hand seed imports: "+why);
        const auto hand=meshOf(handModel,true),gen=meshOf(s.model,false);
        if(authored) {
            const auto layout=zeroVaneLayout(*authored);
            for(const auto &v:variants)if(v.name.startsWith(name)) {
                const auto study=generate(withSeedState(*authored,layout.bodyFeature,v.state,4));
                const auto actual=meshOf(study.model,false);
                const auto equal=compare(hand,actual,[](Vec3 p){return p;},1e-12);
                u.check(study.errors.isEmpty()&&equal.problems.isEmpty(),"template15 "+name+" matches independent hand seed with inherited constraints: "+(study.errors+equal.problems).mid(0,3).join("; "));
            }
        }
        u.check(hand.errors.isEmpty()&&gen.errors.isEmpty(),name+" meshes read: "+(hand.errors+gen.errors).join("; "));
        const auto c=compare(hand,gen,[](Vec3 p){return p;},1e-12);
        u.check(c.problems.isEmpty(),name+" equals hand at 1e-12: "+c.problems.mid(0,3).join("; "));
        const auto t=topology(gen);
        const int euler=summarizeSeed(s.seam.state,4).euler;
        u.check(t.manifold,name+" every edge valence 2 with opposite orientations");
        u.check(t.euler==euler&&s.seam.expectedEuler==euler&&topology(hand).euler==euler,name+QString(" Euler %1 expected %2").arg(t.euler).arg(euler));
        const double target=s.model.bodies.value(0).targetVolume.value_or("nan").toDouble();
        u.near(t.volume,target,1e-12*target,name+" outward signed volume equals target");
        u.near(hand.volume,target,1e-12*target,name+" hand initial volume equals target");
        if(name=="W4")u.check(gen.v.size()==32&&gen.edges.size()==96&&gen.tri.size()==64,"W4 is the hand ring 32/96/64");
        u.check(gen.explicitTankEdges==gen.sourceEdges&&gen.explicitTankFacets==gen.sourceFacets
            &&hand.explicitTankEdges==hand.sourceEdges&&hand.explicitTankFacets==hand.sourceFacets,name+" edges and facets carry tank 1 in both");
        const auto imported=Authoring::importProgramText(s.program.emitReadSection(1).source);
        u.check(imported.valid&&imported.opaque.isEmpty(),name+" typed Program round-trip, zero opaque blocks");
        int rows=0;bool finite=true;
        const QRegularExpression patch("gui_constraint_patches\\[(\\d+)\\]\\[(\\d+)\\] := (\\S+)");
        for(auto m=patch.globalMatch(QString::fromUtf8(bytes));m.hasNext();) {
            const auto match=m.next();rows=std::max(rows,match.captured(1).toInt());
            if(match.captured(2).toInt()>1){bool ok=false;const double v=match.captured(3).toDouble(&ok);finite=finite&&ok&&std::isfinite(v);}
        }
        u.check(finite&&rows>=5&&rows<=16,name+QString(" display patch arrays finite (%1 rows)").arg(rows));
        record.append(QString("%1 V/E/F %2/%3/%4 Euler %5 target %6 meshTarget %7 matched V%8 E%9 F%10 tags V%11 E%12 F%13 problems %14")
            .arg(name).arg(gen.v.size()).arg(gen.edges.size()).arg(gen.tri.size()).arg(t.euler).arg(target,0,'g',17).arg(s.seam.meshTarget)
            .arg(c.vertices).arg(c.edges).arg(c.facets).arg(c.vertexTags).arg(c.edgeTags).arg(c.facetTags).arg(c.problems.size()));
        emitFile("generated-"+name+".fe",bytes);
        caseRecord("generated-"+name,"generated-"+name+".fe",s,bytes,d,name=="W4"?"fe/vanetank-zero-thickness.fe":"PT2-ring-seeds.cjs seed-"+name+".fe");
        if(name!="W4")emitFile("hand-seed-"+name+".fe",readAll(seeds.path()+"/seed-"+name+".fe"));
        {
            // Constraint formulas and flags, at the hand vertices and a few interior points.
            QVector<Vec3> samples=hand.v;samples+={{0.2,0.1,0.3},{-0.5,0.4,-0.9},{0.1,-0.7,1.0},{0.6,0.6,-0.65}};
            int formulas=0;
            for(auto it=handNames.cbegin();it!=handNames.cend();++it) {
                const auto difference=formulaDifference(handModel,it.key(),s.model,it.value(),samples,[](Vec3 p){return p;});
                u.check(difference.isEmpty(),name+" constraint "+it.key()+" = "+it.value()+" formula and sign"+difference);
                formulas+=difference.isEmpty();
            }
            u.check(s.model.constraints.size()==handNames.size(),name+" declares exactly the hand's constraints");
            record.append(QString("%1 constraints %2/%3 equal at %4 points").arg(name).arg(formulas).arg(handNames.size()).arg(samples.size()));
            // Gas first moments: the hand's momx/momy/momz integrands.
            const QStringList handMoments{"momx","momy","momz"};const auto names=s.bodyMomentQuantities.value("1");
            auto instance=[](const Authoring::ModelDocument &m,const Authoring::QuantityMethod &qm) {
                if(qm.inlineInstance)return qm.instance;
                for(const auto &i:m.methodInstances)if(i.authorId==qm.reference)return i;
                return Authoring::MethodInstance{};
            };
            int moments=0;
            for(int axis=0;names.size()==3&&axis<3;++axis)
                for(const auto &q:s.model.quantities)if(q.name==names[axis])
                    for(const auto &hq:handModel.quantities)if(hq.name==handMoments[axis]) {
                        const auto gi=instance(s.model,q.methods.value(0)),hi=instance(handModel,hq.methods.value(0));
                        bool same=q.methods.size()==1&&gi.method==hi.method&&gi.vectorIntegrand.size()==3&&hi.vectorIntegrand.size()==3;
                        for(int j=0;same&&j<3;++j)
                            for(const auto &p:samples) {
                                const auto a=formulaAt(s.model,gi.vectorIntegrand[j]+"=0",p),b=formulaAt(handModel,hi.vectorIntegrand[j]+"=0",p);
                                same=same&&a&&b&&std::fabs(*a-*b)<=1e-12;
                            }
                        moments+=same;
                    }
            u.check(moments==3,name+" gas moments equal the hand momx/momy/momz integrands");
        }
    }
    // Task 9 cases: the same W2 model at Bo0, a baked +y Bo.3 model, and a W4
    // model whose Program starts fresh at fill .20 from the .80-seeded geometry.
    if(emitted.contains("W2")) {
        emitFile("W2-Bo0.fe",emitted["W2"]);
        auto d=base;
        for(const auto &v:variants)if(v.name.startsWith("W2"))d.features[1].dims["seed_state"]=seedStateText(v.state);
        caseRecord("W2-Bo0","W2-Bo0.fe",generate(d),emitted["W2"],d,"PT2-ring-seeds.cjs seed-W2.fe");
        FluidDesign bonded;ZeroVaneFixture::build(&bonded,{"0.3","0.8","0.75",false});
        bonded.features[1].dims["seed_state"]=d.features[1].dims["seed_state"];
        const auto s=generate(bonded);const auto bytes=emitDatafile(s);
        u.check(s.errors.isEmpty()&&s.requestedBaseBond==0.3&&s.seam.acceleration.y==1&&bytes!=emitted["W2"],"W2 Bo.3 bakes +y Bond .3: "+s.errors.join("; "));
        emitFile("generated-W2-Bo03.fe",bytes);caseRecord("W2-Bo03","generated-W2-Bo03.fe",s,bytes,bonded,"PT2-ring-seeds.cjs seed-W2.fe");
    }
    {
        FluidDesign low;ZeroVaneFixture::build(&low,{"0","0.2","0.25",false});
        const auto s=generate(low);const auto bytes=emitDatafile(s);
        u.check(s.errors.isEmpty()&&fillOf(s)=="0.8"&&s.model.bodies.value(0).targetVolume==generate(base).model.bodies.value(0).targetVolume,
            "W4 fill .20 keeps the .80-seeded geometry: "+s.errors.join("; "));
        emitFile("W4-Bo0-fill020.fe",bytes);caseRecord("W4-Bo0-fill020","W4-Bo0-fill020.fe",s,bytes,low,"fe/vanetank-zero-thickness.fe");
    }
    // A nontrivial common rigid placement: coordinates and local constraints transform once.
    {
        const Vec3 axis{1,2,2},shift{0.3,-0.2,0.5};const double degrees=37;
        auto moved=base;
        const auto copyAxis=rotate(axis,degrees,{0,0,1});
        for(auto &f:moved.features) {
            f.origin={shortest(shift.x),shortest(shift.y),shortest(shift.z)};f.rotationAxis={"1","2","2"};f.rotationDegrees="37";
        }
        moved.features[2].dims["copy_axis_point"]=shortest(shift.x)+","+shortest(shift.y)+","+shortest(shift.z);
        moved.features[2].dims["copy_axis_dir"]=shortest(copyAxis.x)+","+shortest(copyAxis.y)+","+shortest(copyAxis.z);
        const auto s=generate(moved);
        u.check(s.errors.isEmpty(),"rigidly placed W4 generated: "+s.errors.join("; "));
        if(s.errors.isEmpty()) {
            const auto hand=meshOf(ring,true);auto gen=meshOf(s.model,false);
            auto place=[&](Vec3 p){return rotate(axis,degrees,p)+shift;};
            // Under a general rotation opposite copies' planes are the same
            // plane written with different rounding, so they may be declared
            // separately. Map each generated constraint to the hand constraint
            // it equals once transformed (an equality may differ in sign).
            QVector<Vec3> samples=hand.v;samples+={{0.2,0.1,0.3},{-0.5,0.4,-0.9},{0.1,-0.7,1.0},{0.6,0.6,-0.65}};
            QMap<QString,QString> equivalent;int flipped=0;
            for(const auto &g:s.model.constraints)
                for(auto it=handNames.cbegin();it!=handNames.cend();++it) {
                    const auto *h=constraintNamed(ring,it.key());
                    if(!h||h->nonnegative!=g.nonnegative)continue;
                    bool same=true,opposite=!g.nonnegative;
                    for(const auto &p:samples) {
                        const auto a=formulaAt(ring,h->formula,p),b=formulaAt(s.model,g.formula,place(p));
                        same=same&&a&&b&&std::fabs(*a-*b)<=1e-12;opposite=opposite&&a&&b&&std::fabs(*a+*b)<=1e-12;
                    }
                    if(same||opposite){equivalent[g.sourceLabel]=it.value();flipped+=!same;break;}
                }
            QSet<QString> covered;
            for(const auto &label:equivalent)covered.insert(label);
            u.check(equivalent.size()==s.model.constraints.size()&&covered.size()==handNames.size(),
                QString("placed constraints evaluate as the hand once transformed (%1 declared, %2 hand, %3 sign-reversed)")
                    .arg(s.model.constraints.size()).arg(covered.size()).arg(flipped));
            auto relabel=[&](QStringList tags){for(auto &t:tags)t=equivalent.value(t,"unmapped:"+t);tags.sort();return tags;};
            for(auto &t:gen.vtags)t=relabel(t);
            for(auto &t:gen.ttags)t=relabel(t);
            for(auto &t:gen.edges)t=relabel(t);
            const auto c=compare(hand,gen,place,1e-12);
            u.check(c.problems.isEmpty(),"placed W4 equals transformed hand at 1e-12: "+c.problems.mid(0,3).join("; "));
            u.near(topology(gen).volume,topology(meshOf(generate(base).model,false)).volume,1e-12,"placed volume unchanged");
            record.append(QString("placed W4 axis 1,2,2 37deg shift .3,-.2,.5: matched V%1 E%2 F%3 tags V%4 E%5 F%6; constraints %7 declared equal %8 hand (%9 sign-reversed); problems %10")
                .arg(c.vertices).arg(c.edges).arg(c.facets).arg(c.vertexTags).arg(c.edgeTags).arg(c.facetTags)
                .arg(s.model.constraints.size()).arg(covered.size()).arg(flipped).arg(c.problems.size()));
        }
    }
    {
        FluidDesign finite;ZeroVaneFixture::build(&finite,{"0","0.8","0.75",true});
        const auto s=generate(finite);const auto bytes=emitDatafile(s);
        emitFile("finite-baseline.fe",bytes);
        u.check(s.errors.isEmpty()&&!s.seam.enabled&&!bytes.isEmpty(),"finite obstacle stays on the finite path: "+s.errors.join("; "));
        const auto normalized=sha(withoutAuthorIds(bytes,finite));
        u.check(normalized==finiteBaselineSha,"finite fixture emits the implementation-baseline bytes "+normalized);
        const auto again=emitDatafile(generate(finite));
        u.check(again==bytes,"finite emission repeats exact bytes including generated AuthorIds");
        record.append(QString("finite fixture %1 bytes sha256 without AuthorIds %2 baseline %3").arg(bytes.size()).arg(normalized).arg(finiteBaselineSha));
    }
    u.check(base.serialize()==originalBytes,"generation preserves fixture JSON bytes");
    if(!emitDir.isEmpty()) {
        QFile file(QDir(emitDir).filePath("manifest.json"));
        const auto json=QJsonDocument(QJsonObject{{"generator","fluidZeroVaneEquivalence"},{"cases",manifest}}).toJson();
        u.check(file.open(QIODevice::WriteOnly)&&file.write(json)==json.size(),"manifest written");
        QFile summary(QDir(emitDir).filePath("equivalence.txt"));
        const auto text=(record.join("\n")+"\n").toUtf8();
        u.check(summary.open(QIODevice::WriteOnly)&&summary.write(text)==text.size(),"equivalence summary written");
    }
}
