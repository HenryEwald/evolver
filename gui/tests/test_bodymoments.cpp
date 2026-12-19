#include "unit.h"
#include "fluid/bodymoments.h"
#include "fluid/results.h"
#include "fluid/tankvolume.h"
#include "fluidfixture.h"
#include "fluid/templates.h"
#include "fluid/datafiledoc.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <algorithm>
using namespace Fluid;
namespace {
FluidDesign closedDesign(bool sphere=false, bool tank=false)
{
    auto d=FluidDesign::empty();
    d.gravity.enabled=false;
    d.units.length="m";
    d.mesh.targetLength="0.1";
    d.study.refinements=0;
    Feature body;
    body.id=Authoring::newAuthorId();
    body.name=sphere?"Sphere":"Box";
    body.role=Role::Gas;
    body.fluid=d.fluids[1].id;
    body.origin={"2","3","4"};
    body.kind=sphere?FeatureKind::Sphere:FeatureKind::Box;
    body.dims=sphere?QMap<QString,QString>{{"radius","0.3"}}:QMap<QString,QString>{{"width","1"},{"depth","0.6"},{"height","0.8"}};
    d.features={body};
    if(tank) {
        Feature wall;
        wall.id=Authoring::newAuthorId();
        wall.name="Tank";
        wall.role=Role::Wall;
        wall.kind=FeatureKind::DomedTank;
        wall.dims={{"radius","10"},{"length","12"},{"low_aspect","0.5"},{"high_aspect","0.5"},{"wall","0.5"}};
        d.features.prepend(wall);
        d.angles={{body.fluid,wall.id,"0"}};
    }
    return d;
}
GeneratedStudy withoutMoments(GeneratedStudy study)
{
    QSet<QString> names;
    for(const auto &entry:study.bodyMomentQuantities)
        for(const auto &name:entry)
            names.insert(name);
    QSet<Id> methods;
    for(const auto &q:study.model.quantities)
        if(names.contains(q.name))
            for(const auto &m:q.methods)
                methods.insert(m.reference);
    study.model.quantities.removeIf([&](const auto &q){return names.contains(q.name);});
    study.model.methodInstances.removeIf([&](const auto &m){return methods.contains(m.authorId);});
    for(auto &facet:study.model.facets)
        facet.properties.quantities.removeIf([&](const auto &id){return methods.contains(id);});
    study.bodyMomentQuantities.clear();
    study.bodyMomentUnavailable.clear();
    return study;
}
Vec3 meshCentroid(const GeneratedStudy &study,const QString &ordinal)
{
    // Independent signed tetrahedra for validation only. Production Results
    // obtains moments exclusively from the engine's published/report values.
    QMap<Id,Vec3> vertices;
    QMap<Id,Authoring::Edge> edges;
    QMap<Id,Authoring::Facet> facets;
    for(const auto &vertex:study.model.vertices)
        vertices[vertex.authorId]={vertex.coordinates.value(0).toDouble(),vertex.coordinates.value(1).toDouble(),vertex.coordinates.value(2).toDouble()};
    for(const auto &edge:study.model.edges)
        edges[edge.authorId]=edge;
    for(const auto &facet:study.model.facets)
        facets[facet.authorId]=facet;
    if(vertices.isEmpty())
        return {NAN,NAN,NAN};
    // Rebase tetrahedra near the body so a translated small volume does not
    // suffer cancellation from tetrahedra extending to the global origin.
    const Vec3 origin=vertices.cbegin().value();
    long double volume=0, mx=0, my=0, mz=0;
    for(const auto &body:study.model.bodies) {
        if(body.sourceLabel!=ordinal)
            continue;
        for(const auto &ref:body.boundary) {
            const auto facet=facets.value(ref.target);
            if(facet.boundary.size()!=3)
                return {NAN,NAN,NAN};
            QVector<Vec3> triangle;
            for(const auto &boundary:facet.boundary) {
                const auto edge=edges.value(boundary.target);
                triangle.append(vertices.value(boundary.reversed?edge.head:edge.tail)-origin);
            }
            const auto a=triangle[0],b=triangle[1],c=triangle[2];
            long double part=((long double)a.x*((long double)b.y*c.z-(long double)b.z*c.y)
                +(long double)a.y*((long double)b.z*c.x-(long double)b.x*c.z)
                +(long double)a.z*((long double)b.x*c.y-(long double)b.y*c.x))/6;
            if(ref.reversed)
                part=-part;
            volume+=part;
            mx+=part*((long double)a.x+b.x+c.x)/4;
            my+=part*((long double)a.y+b.y+c.y)/4;
            mz+=part*((long double)a.z+b.z+c.z)/4;
        }
    }
    if(!(volume>0) || !std::isfinite(volume))
        return {NAN,NAN,NAN};
    return {double(mx/volume)+origin.x,double(my/volume)+origin.y,double(mz/volume)+origin.z};
}
void evidence(Unit &u,const QString &name,const GeneratedStudy &study,Vec3 expected,double volume=NAN,Vec3 complement={NAN,NAN,NAN},bool expectMesh=false)
{
    const auto directory=qEnvironmentVariable("EVOLVER_BODY_MOMENTS_EVIDENCE_DIR");
    if(directory.isEmpty())
        return;
    QDir().mkpath(directory);
    QFile model(QDir(directory).filePath(name+".fe"));
    const auto data=emitDatafile(study);
    u.check(!data.isEmpty()&&model.open(QIODevice::WriteOnly)&&model.write(data)==data.size(),"export moment CLI model "+name);
    const auto moments=study.bodyMomentQuantities.value("1");
    if(moments.size()!=3)
        return;
    auto num=[](double n) {
        return QString::number(n,'g',17);
    };
    QString commands="fluid_report()\n";
    auto print=[&](const QString &tag,const QStringList &arguments) {
        commands+="{\n printf \""+tag+" %.17g %.17g %.17g\\n\",\n "+arguments.join(",\n ")+";\n}\n";
    };
    print("TASK9_CENTROID",{moments[0]+".value/body[1].volume",moments[1]+".value/body[1].volume",moments[2]+".value/body[1].volume"});
    const auto meshExpected=meshCentroid(study,"1");
    const auto expectedModel=expectMesh?meshExpected:expected*(1/study.scales.L0);
    print("TASK9_EXPECTED",{num(expectedModel.x),num(expectedModel.y),num(expectedModel.z)});
    print("TASK9_MESH_EXPECTED",{num(meshExpected.x),num(meshExpected.y),num(meshExpected.z)});
    print("TASK9_CAD_PROXY_EXPECTED",{num(expected.x/study.scales.L0),num(expected.y/study.scales.L0),num(expected.z/study.scales.L0)});
    if(!study.containers.isEmpty()&&std::isfinite(volume)) {
        const auto exact=containmentMoments(study.containers[0]);
        const QString denominator="("+num(exact->volume)+"-body[1].volume)";
        print("TASK9_COMPLEMENT",{"("+num(exact->moment.x)+"-"+moments[0]+".value)/"+denominator,"("+num(exact->moment.y)+"-"+moments[1]+".value)/"+denominator,"("+num(exact->moment.z)+"-"+moments[2]+".value)/"+denominator});
        print("TASK9_COMPLEMENT_EXPECTED",{num(complement.x/study.scales.L0),num(complement.y/study.scales.L0),num(complement.z/study.scales.L0)});
    }
    if(name=="box") {
        // A coordinate edit invalidates content independently of info-only
        // quantities. The existing explicit report refreshes both authorities.
        commands+="set vertex x 2*x\nfluid_report()\n";
        print("TASK9_EDIT_CENTROID",{moments[0]+".value/body[1].volume",moments[1]+".value/body[1].volume",moments[2]+".value/body[1].volume"});
        print("TASK9_EDIT_EXPECTED",{num(2*expected.x/study.scales.L0),num(expected.y/study.scales.L0),num(expected.z/study.scales.L0)});
        const double expectedVolume=.96/std::pow(study.scales.L0,3);
        commands+="{\n printf \"TASK9_EDIT_VOLUME %.17g expected %.17g\\n\",\n body[1].volume,\n "+num(expectedVolume)+";\n}\n";
    }
    commands+="q\nq\n";
    QFile command(QDir(directory).filePath(name+".cmd"));
    u.check(command.open(QIODevice::WriteOnly)&&command.write(commands.toUtf8())==commands.toUtf8().size(),"export moment CLI commands "+name);
}
QJsonObject published(const GeneratedStudy &study,const QMap<QString,double> &volumes,const QMap<QString,Vec3> &moments)
{
    auto num=[](double v) {
        return QString::number(v,'g',17);
    };
    QJsonArray bodies,quantities;
    for(auto i=volumes.cbegin();i!=volumes.cend();++i)
        bodies.append(QJsonObject{{"ordinal",i.key()},{"volume",num(i.value())}});
    for(auto i=moments.cbegin();i!=moments.cend();++i) {
        const auto names=study.bodyMomentQuantities.value(i.key());
        if(names.size()!=3)
            continue;
        const double values[]={i.value().x,i.value().y,i.value().z};
        for(int k=0;k<3;++k)
            quantities.append(QJsonObject{{"name",names[k]},{"value",num(values[k])},{"stale",false}});
    }
    return {{"bodies",bodies},{"quantities",quantities}};
}
}
UNIT_SUITE(fluidBodyMoments)
{
    auto design=closedDesign();
    auto study=generate(design);
    u.check(study.errors.isEmpty(),"closed translated box generates: "+study.errors.join("; "));
    u.check(study.bodyMomentQuantities.value("1").size()==3&&study.bodyMomentUnavailable.isEmpty(),"exclusive closed body publishes three moment names");
    u.check(study.bodyFeatures.value("1")==design.features[0].id&&study.bodyFeatureMembers.value("1").contains(design.features[0].id),"stable body provenance");
    int momentMethods=0;
    for(const auto &q:study.model.quantities) {
        if(q.role!="info_only")
            continue;
        ++momentMethods;
        u.check(q.methods.size()==1,"ordinary closed moment has one method");
    }
    u.check(momentMethods==3,"exactly three info-only moments");
    evidence(u,"box",study,{2,3,4.4});
    auto reversed=withoutMoments(study);
    auto &facet=reversed.model.facets[0];
    std::reverse(facet.boundary.begin(),facet.boundary.end());
    for(auto &edge:facet.boundary)
        edge.reversed=!edge.reversed;
    for(auto &ref:reversed.model.bodies[0].boundary)
        if(ref.target==facet.authorId)
            ref.reversed=!ref.reversed;
    addBodyMoments(reversed);
    bool signedMethods=false;
    for(const auto &method:reversed.model.methodInstances)
        signedMethods=signedMethods||(method.name.contains("negative")&&method.vectorIntegrand.join(" ").contains("-x^2/2"));
    u.check(reversed.bodyMomentQuantities.value("1").size()==3&&signedMethods,"reversed facet/body reference uses signed moment instance");
    evidence(u,"box-reversed",reversed,{2,3,4.4});
    study=generate(closedDesign(true));
    u.check(study.errors.isEmpty()&&study.bodyMomentQuantities.value("1").size()==3,"translated sphere moments");
    evidence(u,"sphere",study,{2,3,4},NAN,{NAN,NAN,NAN},true);
    design=closedDesign(false,true);
    study=generate(design);
    const auto exact=domedTankMoments(10,12,.5,.5,{}, {0,0,1});
    const Vec3 complement=Vec3{2,3,4.4}*(-.48/(exact->volume-.48));
    u.check(study.containerBodyFeatures.value(design.features[0].id)==QSet<Id>{design.features[1].id},"container keeps its body feature membership");
    u.check(study.containerBodies.value(design.features[0].id)==QSet<QString>{"1"},"container keeps final engine ordinal membership");
    evidence(u,"tank-box",study,{2,3,4.4},.48,complement);
    auto duplicate=design.features[0];
    duplicate.id=Authoring::newAuthorId();
    duplicate.name="Alias tank";
    design.features.append(duplicate);
    design.angles.append({design.features[1].fluid,duplicate.id,"0"});
    study=generate(design);
    u.check(study.containers.size()==1&&study.containerAliases.value(duplicate.id)==design.features[0].id
        &&study.containerBodyFeatures.value(design.features[0].id).size()==1,"equivalent container aliases retain one membership");
    u.check(generate(sessileDesign()).bodyMomentUnavailable.value("1")=="open boundary","wetted open surface centroid explicitly unavailable");
    u.check(generate(bridgeDesign(true)).bodyMomentUnavailable.value("1")=="open boundary","pinned open surface centroid explicitly unavailable");
    // FIX-049: the documented open-boundary limit is not a generation (save review) warning.
    for(const auto &open:{generate(sessileDesign()),generate(bridgeDesign(true))})
        u.check(!open.warnings.join("\n").contains("centroid"),"open boundary adds no centroid warning: "+open.warnings.join("; "));
    for(const auto &info:templateLibrary()) {
        QFile file(info.resource); if(!file.open(QIODevice::ReadOnly)) continue;
        const auto parsed=readDesignFile(file.readAll()); if(!parsed.design) continue;
        const auto g=generate(*parsed.design);
        u.check(!g.warnings.join("\n").contains("centroid not available"),"template saves without a centroid warning: "+info.resource+" "+g.warnings.join("; "));
    }
    auto pair=closedDesign();
    pair.mesh.targetLength="0.1";
    pair.features[0].origin={"0","0","0"};
    auto other=pair.features[0];
    other.id=Authoring::newAuthorId();
    other.origin.x="1";
    auto fluid=pair.fluids[1];
    fluid.id=Authoring::newAuthorId();
    fluid.name="Other";
    pair.fluids.append(fluid);
    other.fluid=fluid.id;
    pair.features.append(other);
    pair.tensions={{pair.features[0].fluid,other.fluid,"30"}};
    study=generate(pair);
    u.check(study.errors.isEmpty()&&study.bodyMomentQuantities.isEmpty()&&study.bodyMomentUnavailable.size()==2,"shared facets make both centroids unavailable");
    pair.features[0].kind=pair.features[1].kind=FeatureKind::Sphere;
    pair.features[0].dims={{"radius","1"}};
    pair.features[1].dims={{"radius","0.3"}};
    pair.features[1].origin={};
    study=generate(pair);
    u.check(study.errors.isEmpty()&&study.bodyMomentQuantities.isEmpty()&&study.bodyMomentUnavailable.size()==2,"nested interfaces make both centroids unavailable");
    auto collision=closedDesign(true);
    collision.features[0].name="Bubble";
    collision.parameters.append({Authoring::newAuthorId(),"MOMENT_BUBBLE_X","1",true});
    auto second=collision.features[0];
    second.id=Authoring::newAuthorId();
    second.name="bubble";
    second.origin.x="-2";
    collision.features.append(second);
    study=generate(collision);
    QSet<QString> names{"moment_bubble_x"};
    bool unique=study.errors.isEmpty();
    for(const auto &entry:study.bodyMomentQuantities)
        for(const auto &name:entry) {
            unique=unique&&name.size()<=31&&!names.contains(name.toCaseFolded());
            names.insert(name.toCaseFolded());
        }
    u.check(unique&&study.bodyMomentQuantities.size()==2,"moment names avoid case-insensitive existing and body collisions");
    collision.features[0].name=QString(80,'A');
    collision.features[1].name=QString(80,'a');
    study=generate(collision);
    bool lengths=study.errors.isEmpty();
    for(const auto &entry:study.bodyMomentQuantities)
        for(const auto &name:entry)
            lengths=lengths&&name.size()<=31;
    for(const auto &method:study.model.methodInstances)
        lengths=lengths&&method.name.size()<40;
    u.check(lengths,"long quantity and method identifiers fit engine limits");
    evidence(u,"long-names",study,{2,3,4},NAN,{NAN,NAN,NAN},true);
}
UNIT_SUITE(fluidCentroidResults)
{
    GeneratedStudy s;
    s.scales.L0=.002;
    s.scales.sigma0=.07;
    s.bodyNames={{"1","Bubble"}};
    s.bodyFeatures={{"1","gas-feature"}};
    s.bodyFeatureMembers["1"]={"gas-feature","joined-alias"};
    s.bodyMomentQuantities["1"]={"mx","my","mz"};
    auto state=published(s,{{"1",2}},{{"1",{2,4,6}}});
    auto results=toPhysical(s,state,{});
    u.near(results.bodies[0].centroid.x,.002,1e-18,"published moment divided by actual volume and scaled by L0");
    u.near(results.bodies[0].centroid.y,.004,1e-18,"published centroid y");
    u.near(results.bodies[0].centroid.z,.006,1e-18,"published centroid z");
    const auto csv=toCsv(results,Units{});
    u.check(csv.contains("\"Centroid Bubble\",\"2, 4, 6\",\"mm\""),"centroid triple shares selected units and CSV quoting");
    auto broken=state;
    broken["quantities"]=QJsonArray{};
    u.check(std::isnan(toPhysical(s,broken,{}).bodies[0].centroid.x),"missing moments remain unavailable");
    auto quantities=state["quantities"].toArray();
    auto item=quantities[0].toObject();
    item["value"]="bad";
    quantities[0]=item;
    broken["quantities"]=quantities;
    u.check(std::isnan(toPhysical(s,broken,{}).bodies[0].centroid.x),"malformed moment remains unavailable");
    item["value"]="inf";
    quantities[0]=item;
    broken["quantities"]=quantities;
    u.check(std::isnan(toPhysical(s,broken,{}).bodies[0].centroid.x),"nonfinite moment remains unavailable");
    broken=published(s,{{"1",0}},{{"1",{2,4,6}}});
    u.check(std::isnan(toPhysical(s,broken,{}).bodies[0].centroid.x),"zero engine volume refuses centroid");
    broken=state;
    broken["values_stale"]=true;
    u.check(std::isnan(toPhysical(s,broken,{}).bodies[0].centroid.x),"stale published quantities refuse centroid");
    ReportResult report;
    report.quantities={{"MX",2},{"my",4},{"mz",6}};
    results=toPhysical(s,broken,report);
    u.near(results.bodies[0].centroid.z,.006,1e-18,"explicit report refreshes case-insensitive quantity values");
    u.check(results.warnings.join(" ").contains("marked stale"),"explicit report retains published stale-state warning");
    broken["volumes_current"]=false;
    u.check(std::isnan(toPhysical(s,broken,report).bodies[0].centroid.x),"current report moments cannot divide by an outdated body volume");
    report.bodyVolumes["1"]=4;
    u.near(toPhysical(s,broken,report).bodies[0].centroid.z,.003,1e-18,"explicit current report volume replaces stale denominator");
    report.bodyVolumes.clear();
    broken=state;
    quantities=state["quantities"].toArray();
    item=quantities[1].toObject();
    item["stale"]=true;
    quantities[1]=item;
    broken["quantities"]=quantities;
    u.check(std::isnan(toPhysical(s,broken,{}).bodies[0].centroid.x),"per-quantity stale flag refuses entire triple");
    {
        // N1 step 3 (D-278): walls, volumes and centroids read published values one way.
        GeneratedStudy w=s; GeneratedStudy::Wall wall; wall.name="Floor"; wall.body="1"; wall.label="1"; wall.area="wa"; wall.length="wl"; w.reportWalls={wall};
        auto walled=published(w,{{"1",2}},{{"1",{2,4,6}}});
        auto list=walled["quantities"].toArray();
        list.append(QJsonObject{{"name","wa"},{"value","3"},{"stale",true}}); list.append(QJsonObject{{"name","WL"},{"value","5"}});
        walled["quantities"]=list;
        auto r=toPhysical(w,walled,{});
        u.check(std::isnan(r.walls[0].wettedArea) && std::isfinite(r.walls[0].contactLength) && std::isfinite(r.bodies[0].centroid.x),"stale wall quantity unavailable; unrelated length and centroid kept");
        u.check(r.warnings.join(" ").contains("Stale published quantities are shown as unavailable: wa"),"stale wall quantity is named");
        ReportResult fresh; fresh.quantities["WA"]=3;
        r=toPhysical(w,walled,fresh);
        u.check(r.walls[0].wettedArea==3*w.scales.L0*w.scales.L0 && !r.warnings.join(" ").contains("Stale published"),"explicit report value replaces a stale one, case-insensitively");
        walled["volumes_current"]=false;
        r=toPhysical(w,walled,{});
        u.check(std::isnan(r.bodies[0].volume) && r.warnings.join(" ").contains("body volumes are not current"),"outdated body volume unavailable and named");
    }
    report.quantities["my"]=INFINITY;
    u.check(std::isnan(toPhysical(s,state,report).bodies[0].centroid.x),"nonfinite explicit report cannot become zero");

    s.scales.L0=1;
    s.containers={domedTank({}, {0,0,1},1,1.2,.5,.5)};
    s.containerFeatures={"tank"};
    s.containerNames["tank"]="Tank";
    s.containerBodies["tank"]={"1"};
    const double bubbleVolume=1.172861;
    state=published(s,{{"1",bubbleVolume}},{{"1",{0,.4116*bubbleVolume,.02696*bubbleVolume}}});
    results=toPhysical(s,state,{});
    u.near(results.complements[0].centroid.x,0,1e-5,"reference complement centroid x");
    u.near(results.complements[0].centroid.y,-.10290,1e-5,"reference complement centroid y");
    u.near(results.complements[0].centroid.z,-.00674,1e-5,"reference complement centroid z");
    u.check(results.complements[0].containerId=="tank","complement retains container identity");
    broken=state;
    broken["quantities"]=QJsonArray{};
    results=toPhysical(s,broken,{});
    u.check(std::isfinite(results.complements[0].volume)&&std::isnan(results.complements[0].centroid.x),"missing body moment poisons only complement centroid");
    broken=state;
    broken["bodies"]=QJsonArray{};
    u.check(std::isnan(toPhysical(s,broken,{}).complements[0].volume),"missing body volume poisons complement volume");
    broken=published(s,{{"1",100}},{{"1",{0,0,0}}});
    results=toPhysical(s,broken,{});
    u.check(std::isnan(results.complements[0].volume)&&std::isnan(results.complements[0].centroid.x),"negative complement volume explicitly unavailable");
    s.bodyNames["2"]="Other";
    s.bodyFeatures["2"]="other-feature";
    s.bodyMomentQuantities["2"]={"ox","oy","oz"};
    s.containers.append(domedTank({10,0,0},{0,0,1},1,1.2,.5,.5));
    s.containerFeatures.append("other-tank");
    s.containerNames["other-tank"]="Other tank";
    s.containerBodies["other-tank"]={"2"};
    state=published(s,{{"1",1},{"2",2}},{{"1",{1,0,0}},{"2",{20,0,0}}});
    results=toPhysical(s,state,{});
    const double tankVolume=containmentMoments(s.containers[0])->volume;
    u.near(results.complements[0].volume,tankVolume-1,1e-14,"first disjoint tank subtracts only its member once");
    u.near(results.complements[1].volume,tankVolume-2,1e-14,"second disjoint tank keeps independent volume");
    u.near(results.complements[1].centroid.x,10,1e-14,"translated second complement uses exact placed moments");
    s.bodyMomentQuantities.remove("1");
    s.bodyMomentUnavailable["1"]="shared interface";
    results=toPhysical(s,state,{});
    u.check(std::isnan(results.complements[0].centroid.x)&&std::isfinite(results.complements[1].centroid.x),"unavailable shared body poisons only its own container");
    s.containerPhases["other-tank"]="Air";
    u.check(toCsv(toPhysical(s,state,{}),Units{}).contains("Air in Other tank volume"),"nongas contents use actual ambient name");
    s.containerBodies.remove("other-tank");
    u.check(std::isnan(toPhysical(s,state,{}).complements[1].volume),"missing membership never silently describes an empty tank");

    // Two disjoint rectangle copies, with distinct physical half-thicknesses.
    PlateObstacle obstacle;
    obstacle.halfThickness=.1;
    obstacle.pieces={{{0,0},{2,0},{2,3},{0,3}}};
    s.obstacles={obstacle,obstacle};
    s.obstacles[1].halfThickness=.2;
    s.scales.L0=.01;
    results=toPhysical(s,state,{});
    u.check(results.obstacleEstimates.size()==2,"distinct obstacle thickness estimates retained");
    u.near(results.obstacleEstimates[0].volume,1.2e-6,1e-20,"flat plate volume scales by L0 cubed");
    const auto obstacleCsv=toCsv(results,Units{});
    u.check(obstacleCsv.contains("half-thickness 1 mm")&&obstacleCsv.contains("about 1200")&&obstacleCsv.contains("overlap corrections"),"obstacle ignored note converts thickness and volume to active units");
    Units dimensionless;
    dimensionless.system="dimensionless";
    const auto dimensionlessCsv=toCsv(results,dimensionless);
    u.check(!dimensionlessCsv.contains("\"mm")&&!dimensionlessCsv.contains("1^")&&dimensionlessCsv.contains("\"1\""),
            "dimensionless complement/obstacle rows use effective units, with volume unit 1");
}
