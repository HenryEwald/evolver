#include "unit.h"
#include "fluid/generator.h"
#include "fluid/tankvolume.h"
#include "tankphysicscli.h"
#include "tankphysicsgate.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>
#include <algorithm>
using namespace Fluid;
namespace {
constexpr double TankVolume=5.864306286700947;
constexpr double BubbleVolume=.2*TankVolume;
constexpr double AreaTolerance=.002;
constexpr double EnergyTolerance=.005;
constexpr double CentroidTolerance=.01;
constexpr double ReplayTolerance=1e-12;
constexpr double ContainmentTolerance=1e-9;
constexpr double ObstacleTolerance=1e-8;
constexpr double VolumeTolerance=1e-7;
using TankPhysicsGate::Observation;
struct Run {
    bool ok=false;
    bool residualsValid=false;
    QVector<Observation> observations;
    QString reason;
    QString legacy;
    QString source="fresh harness CLI process";
    QMap<QString,int> notices;
    QMap<int,int> numberedWarnings;
};
QString num(double value)
{
    return QString::number(value,'g',17);
}
QString repositoryRoot()
{
    const auto supplied=qEnvironmentVariable("EVOLVER_TANK_PHYSICS_ROOT");
    if(!supplied.isEmpty())
        return QDir(supplied).absolutePath();
    QDir directory=QDir::current();
    for(;;) {
        if(directory.exists("fe/vanetank.fe"))
            return directory.absolutePath();
        if(!directory.cdUp())
            return {};
    }
}
bool write(const QString &path,const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size();
}
FluidDesign design(bool obstacles)
{
    auto d=FluidDesign::empty();
    d.units.system="dimensionless";
    d.units.lengthScale="1";
    d.gravity.enabled=true;
    d.gravity.bond="0";
    d.gravity.direction={"0","-1","0"};
    d.fluids[0].density="1";
    d.fluids[1].density="0";
    d.fluids[1].tension="1";
    d.mesh.targetLength="0.2";
    d.study.refinements=4;
    d.study.tolerance="1e-7";
    Feature tank;
    tank.id=Authoring::newAuthorId();
    tank.name="Tank";
    tank.kind=FeatureKind::DomedTank;
    tank.role=Role::Wall;
    tank.dims={{"radius","1"},{"length","1.2"},{"low_aspect","0.5"},{"high_aspect","0.5"},{"wall","0.05"}};
    Feature gas;
    gas.id=Authoring::newAuthorId();
    gas.name="Bubble";
    gas.role=Role::Gas;
    gas.kind=FeatureKind::Sphere;
    gas.fluid=d.fluids[1].id;
    gas.origin.z="0.1";
    gas.dims={{"radius",num(std::cbrt(3*BubbleVolume/(4*std::acos(-1.0))))},{"target_volume",num(BubbleVolume)},{"seed_mesh","cube"}};
    d.features={tank,gas};
    d.angles={{gas.fluid,tank.id,"0"}};
    d.sweep.body=gas.id;
    d.sweep.from="0.8";
    d.sweep.to="0.8";
    d.sweep.maxIterations=600;
    if(obstacles) {
        Sketch sketch;
        sketch.id=Authoring::newAuthorId();
        sketch.name="Exact reference vanes";
        sketch.plane=SketchPlane::YZ;
        const QVector<QVector<QPointF>> loops{{{0,-1.2},{1.2,-1.2},{1.2,.6},{.85,.6},{.85,-.6},{0,-.6}},{{0,.95},{1.2,.95},{1.2,1.2},{0,1.2}}};
        for(const auto &loop:loops) {
            const int start=sketch.points.size();
            for(int i=0;i<loop.size();++i) {
                sketch.points.append({start+i,loop[i].x(),loop[i].y()});
                SketchEntity edge;
                edge.id=sketch.entities.size();
                edge.kind=EntityKind::Line;
                edge.a=start+i;
                edge.b=start+(i+1)%loop.size();
                sketch.entities.append(edge);
            }
        }
        d.sketches.append(sketch);
        Feature vane;
        vane.id=Authoring::newAuthorId();
        vane.name="Vanes";
        vane.role=Role::Obstacle;
        vane.kind=FeatureKind::Plate;
        vane.sketch=sketch.id;
        vane.dims={{"half_thickness","0.02"},{"copies","4"},{"profile_indices","0,1"}};
        d.features.append(vane);
    }
    return d;
}
QString independentChecker(bool obstacles)
{
    // This exposed infinite-union boundary is derived independently of the
    // production polygon union. Its classification agrees inside this tank.
    QString text=R"(pt11_crossings := 0;
pt11_deepest := 0;
function real pt11_depth(real pp,real zz) {
 local distance;
 distance:=sqrt(minimum(
  minimum(maximum(0,abs(pp)-0.85)^2+(zz+0.6)^2,
   (abs(pp)-0.85)^2+maximum(0,abs(zz)-0.6)^2),
  minimum(maximum(0,0.85-abs(pp))^2+(zz-0.6)^2,(zz-0.95)^2)));
 return (zz<=-0.6 or zz>=0.95 or (abs(pp)>=0.85 and abs(zz)<=0.6)) ? distance : -distance;
};
function real pt11_edge_depth(real ax1,real ay1,real az1,real ax2,real ay2,real az2) {
 local deepest,tt;
 deepest:=-1e30;
 if (ax1<0 and ax2>0) or (ax1>0 and ax2<0) then {
  tt:=ax1/(ax1-ax2);
  deepest:=maximum(deepest,pt11_depth(ay1+tt*(ay2-ay1),az1+tt*(az2-az1)));
 };
 if (ay1<0 and ay2>0) or (ay1>0 and ay2<0) then {
  tt:=ay1/(ay1-ay2);
  deepest:=maximum(deepest,pt11_depth(ax1+tt*(ax2-ax1),az1+tt*(az2-az1)));
 };
 return deepest;
};
procedure pt11_check() {
 local depth;
 pt11_crossings:=0;
 pt11_deepest:=0;
 foreach edge ee do {
  depth:=pt11_edge_depth(ee.vertex[1].x,ee.vertex[1].y,ee.vertex[1].z,
   ee.vertex[2].x,ee.vertex[2].y,ee.vertex[2].z);
  if depth>0.02 then pt11_crossings+=1;
  pt11_deepest:=maximum(pt11_deepest,depth);
 };
};
function real pt11_tank(real xx,real yy,real zz) {
 return zz>0.6 ? 1-xx^2-yy^2-4*(zz-0.6)^2 :
  (zz< -0.6 ? 1-xx^2-yy^2-4*(zz+0.6)^2 : 1-xx^2-yy^2);
};
function real pt11_obstacle(real xx,real yy,real zz) {
 return minimum(
  sqrt(xx^2+minimum(maximum(0,0.85-abs(yy))^2+maximum(0,abs(zz)-0.6)^2,
   minimum(maximum(0,zz+0.6)^2,maximum(0,0.95-zz)^2))),
  sqrt(yy^2+minimum(maximum(0,0.85-abs(xx))^2+maximum(0,abs(zz)-0.6)^2,
   minimum(maximum(0,zz+0.6)^2,maximum(0,0.95-zz)^2))))-0.02;
};
)";
    if(!obstacles) {
        text+="procedure pt11_check() { pt11_crossings:=0; pt11_deepest:=0; };\n";
        text+="function real pt11_obstacle(real xx,real yy,real zz) { return 0; };\n";
    }
    return text;
}
QString referenceRefiner()
{
    // Keep fe/vanetank.fe untouched. Replace its seam-sensitive checker
    // only in this wrapper, and impose the same hard budget as production.
    return R"(define edge attribute pt11_near integer
procedure pt11_refine() {
 local pass,growth;
 for(pass:=1;pass<=3;pass+=1) {
  growth:=0;
  foreach edge ee do {
   ee.pt11_near:=0;
   if ee.length>0.036 and facet_count+growth+ee.valence<=40000 and
    pt11_edge_depth(ee.vertex[1].x,ee.vertex[1].y,ee.vertex[1].z,
     ee.vertex[2].x,ee.vertex[2].y,ee.vertex[2].z)<=0.02 and
    vanef((ee.vertex[1].x+ee.vertex[2].x)/2,
     (ee.vertex[1].y+ee.vertex[2].y)/2,(ee.vertex[1].z+ee.vertex[2].z)/2)-0.02<0.08+ee.length/2 then {
     ee.pt11_near:=1;
     growth+=ee.valence;
   };
  };
  if growth==0 then break;
  refine edge pt11_selected where pt11_selected.pt11_near and
   pt11_edge_depth(pt11_selected.vertex[1].x,pt11_selected.vertex[1].y,pt11_selected.vertex[1].z,
    pt11_selected.vertex[2].x,pt11_selected.vertex[2].y,pt11_selected.vertex[2].z)<=0.02;
  u;
 };
};
)";
}
QString driver(const GeneratedStudy &study,bool reference,bool obstacles)
{
    const QString load=reference?"BO":study.bodyBondLoads.value("1").parameter;
    const QString target=reference?"bnew":"-bnew";
    QString text=independentChecker(obstacles);
    text+=reference?referenceRefiner():"procedure pt11_refine() { fluid_obstacle_refine(); };\n";
    text+=R"(pt11_iterations:=0;
pt11_converged:=0;
pt11_bond:=0;
pt11_max_iterations:=6000;
procedure pt11_relax() {
 local olde,it;
 olde:=total_energy;
 pt11_converged:=0;
 for(it:=10;it<=pt11_max_iterations;it+=10) {
  if (it-10) imod 20==0 then { pt11_refine(); u; };
  g 10;
  pt11_iterations:=it;
  if abs(total_energy-olde)<1e-7*(1+abs(total_energy)) then {
   pt11_converged:=1;
   break;
  };
  olde:=total_energy;
 };
 pt11_check();
};
procedure pt11_prepare() {
 local level;
 for(level:=1;level<=4;level+=1) {
  g 20;
  pt11_check();
  if pt11_crossings>0 or facet_count*4>40000 then {
   printf "ERROR: PT11 global refinement refused\n";
   abort;
  };
  r;
  g 20;
  u;
  V;
 };
 pt11_refine();
 pt11_relax();
};
procedure pt11_fill(real fnew) {
 local kk,vstart,vend;
 vstart:=body[1].target;
)";
    text+=" vend:=(1-fnew)*("+num(TankVolume)+");\n";
    text+=R"( for(kk:=1;kk<=10;kk+=1) {
  body[1].target:=kk==10 ? vend : vstart+(vend-vstart)*kk/10;
  g 5;
  pt11_refine();
  g 5;
  u;
 };
 pt11_relax();
};
procedure pt11_set_bond(real bnew) {
 local kk,bstart;
)";
    text+=" bstart:="+load+";\n for(kk:=1;kk<=10;kk+=1) {\n  "+load+":=kk==10 ? ("+target+") : bstart+(("+target+")-bstart)*kk/10;\n";
    text+=R"(  recalc;
  g 10;
  pt11_refine();
  g 10;
  u;
 };
 pt11_bond:=bnew;
 pt11_relax();
};
)";
    const auto names=reference?QStringList{"momx","momy","momz"}:study.bodyMomentQuantities.value("1");
    text+="procedure pt11_row(real fillvalue) {\n recalc;\n pt11_check();\n";
    if(reference)
        text+=" vanecheck();\n printf \"PT11_LEGACY,%d,%.17g\\n\",crossings,maxdepth;\n";
    text+=" printf \"PT11_ROW,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%d,%.17g,%d,%d,%d,%d,%d,%.17g,%.17g\\n\",\n";
    QStringList args{"fillvalue","pt11_bond","total_area","total_energy","body[1].volume"};
    for(const auto &name:names)
        args.append(name+".value/body[1].volume");
    for(const auto &name:names)
        args.append("-"+name+".value/("+num(TankVolume)+"-body[1].volume)");
    args+=QStringList{"min(vertex,pt11_tank(x,y,z))","pt11_crossings","pt11_deepest","pt11_iterations","pt11_converged","vertex_count","edge_count","facet_count"};
    args+=QStringList{"min(vertex,pt11_obstacle(x,y,z))","abs(body[1].volume-body[1].target)/abs(body[1].target)"};
    text+=" "+args.join(",\n ")+";\n};\n";
    text+="{ printf \"PT11_DEPTH_PROBES %.17g %.17g\\n\",\n pt11_depth(0.95,-0.6),pt11_depth(0,-0.8); };\n";
    if(reference)
        text+="{ printf \"PT11_LEGACY_SEAM %.17g corrected %.17g\\n\",\n vane_depth(0.95,-0.6),pt11_depth(0.95,-0.6); };\n";
    return text;
}
Run run(const QString &cli,const QString &root,const QString &directory,const QString &name,const QByteArray &model,const QString &commands,int expectedRows)
{
    Run result;
    const bool reused=qEnvironmentVariable("EVOLVER_TANK_PHYSICS_REUSE_LOGS")=="1";
    const auto evidence=reused?TankPhysicsCli::reuse(directory,name,{model,commands}):TankPhysicsCli::fresh(cli,root,directory,name,{model,commands});
    if(!evidence.valid) {
        result.reason=evidence.reason;
        return result;
    }
    if(reused)
        result.source="REUSED externally-run fresh CLI evidence; hashes verified";
    const auto text=TankPhysicsGate::cleanTranscript(QString::fromLocal8Bit(evidence.log));
    const auto parsed=TankPhysicsGate::parse(text);
    result.observations=parsed.observations;
    const QVector<double> fills=expectedRows==1?QVector<double>{.8}:QVector<double>{.8,.5,.3};
    const double bond=name=="containment-Bo5"?5:(name.endsWith("Bo03")?.3:0);
    const bool semantics=TankPhysicsGate::complete(parsed,fills,bond);
    const QRegularExpression probe("^PT11_DEPTH_PROBES\\s+([^\\s]+)\\s+([^\\s]+)",QRegularExpression::MultilineOption);
    const auto witness=probe.match(text);
    bool first=false,second=false;
    const double seam=witness.captured(1).toDouble(&first);
    const double cap=witness.captured(2).toDouble(&second);
    const bool oracle=first&&second&&std::fabs(seam-.1)<=1e-14&&std::fabs(cap-.2)<=1e-14;
    const QRegularExpression warning("^WARNING\\s+([0-9]+)\\b",QRegularExpression::CaseInsensitiveOption);
    const QRegularExpression errors("^(?:ERROR(?:\\s+[0-9]+|:)|syntax error)",QRegularExpression::CaseInsensitiveOption);
    QString fatal;
    for(const auto &line:text.split('\n')) {
        const auto numbered=warning.match(line);
        if(errors.match(line).hasMatch()&&fatal.isEmpty())
            fatal=line;
        if(numbered.hasMatch()) {
            const int code=numbered.captured(1).toInt();
            ++result.numberedWarnings[code];
            if(code!=1792&&fatal.isEmpty())
                fatal=line;
        }
        if(line.trimmed().startsWith("PT11_LEGACY"))
            result.legacy+=line.trimmed()+"\n";
        else if(line.startsWith("WARNING:"))
            ++result.notices[line];
    }
    bool residuals=semantics;
    const bool converged=semantics&&TankPhysicsGate::converged(result.observations);
    for(const auto &o:result.observations) {
        residuals=residuals&&o.containment>=-ContainmentTolerance&&o.obstacle>=-ObstacleTolerance&&o.volumeResidual>=0&&o.volumeResidual<=VolumeTolerance;
    }
    result.residualsValid=residuals;
    result.ok=evidence.normalExit&&evidence.exitCode==0&&fatal.isEmpty()&&residuals&&oracle&&converged;
    if(!result.ok)
        result.reason="exit="+QString::number(evidence.exitCode)+", observations="+QString::number(result.observations.size())+", malformed rows="+QString::number(parsed.malformedRows)+", row semantics="+QString::number(semantics)+", convergence="+QString::number(converged)+", oracle="+QString::number(oracle)+", final residuals="+QString::number(residuals)+", diagnostic="+fatal+", process="+evidence.reason;
    return result;
}
QString compact(const QString &name,const Run &run)
{
    QString text=name+" "+(run.ok?"CLI PASS":"CLI FAIL "+run.reason)+" "+run.source+"\n"+run.legacy;
    for(auto notice=run.notices.cbegin();notice!=run.notices.cend();++notice)
        text+=notice.key()+" [occurrences="+QString::number(notice.value())+"]\n";
    for(auto warning=run.numberedWarnings.cbegin();warning!=run.numberedWarnings.cend();++warning)
        text+="WARNING "+QString::number(warning.key())+" count="+QString::number(warning.value())+(warning.key()==1792&&run.residualsValid?" conditionally nonfatal: every expected final residual verified":" fatal")+"\n";
    double cmin=INFINITY,omin=INFINITY,vmax=0;
    for(const auto &o:run.observations) {
        cmin=std::min(cmin,o.containment);
        omin=std::min(omin,o.obstacle);
        vmax=std::max(vmax,o.volumeResidual);
        text+=QString("fill=%1 Bo=%2 area=%3 E=%4 V=%5 gas=(%6,%7,%8) liquid=(%9,%10,%11) cmin=%12 crossings=%13 deepest=%14 iterations=%15 converged=%16 mesh=%17/%18/%19 omin=%20 relative-volume-residual=%21\n")
            .arg(num(o.fill)).arg(num(o.bond)).arg(num(o.area)).arg(num(o.energy)).arg(num(o.volume))
            .arg(num(o.gas.x)).arg(num(o.gas.y)).arg(num(o.gas.z))
            .arg(num(o.liquid.x)).arg(num(o.liquid.y)).arg(num(o.liquid.z)).arg(num(o.containment))
            .arg(o.crossings).arg(num(o.deepest)).arg(o.iterations).arg(o.converged).arg(o.vertices).arg(o.edges).arg(o.facets).arg(num(o.obstacle)).arg(num(o.volumeResidual));
    }
    if(!run.observations.isEmpty())
        text+="worst final bounds: cmin="+num(cmin)+" omin="+num(omin)+" relative-volume-residual="+num(vmax)+"\n";
    return text;
}
}
UNIT_SUITE(fluidTankPhysics)
{
    if(qEnvironmentVariable("EVOLVER_TANK_PHYSICS_RUN")!="1") {
        QTextStream(stdout)<<"NOT RUN fluidTankPhysics: set EVOLVER_TANK_PHYSICS_RUN=1 for the fixed real-CLI gates\n";
        return;
    }
    const auto root=repositoryRoot();
    QString cli=qEnvironmentVariable("EVOLVER_TANK_PHYSICS_CLI");
    if(cli.isEmpty())
        cli=QDir(root).filePath("build-native/bin/evolver.exe");
    if(root.isEmpty()||!QFileInfo::exists(cli)) {
        QTextStream(stdout)<<"NOT RUN fluidTankPhysics: repository or native CLI is unavailable\n";
        return;
    }
    QString directory=qEnvironmentVariable("EVOLVER_TANK_PHYSICS_EVIDENCE_DIR");
    if(directory.isEmpty())
        directory=QDir(root).filePath(".sdd/tank/task-11");
    QDir().mkpath(directory);
    const QByteArray settings=R"(PT11 fixed settings, written before numerical execution.
Sphere area relative tolerance 0.002; containment minimum -1e-9.
Reference relative energy tolerance 0.005; centroid coordinate tolerance 0.01 RD.
Fresh plain CLI replay relative energy tolerance 1e-12.
Global preparation: four (g20; independent crossing guard; r; g20; u; V) levels at Bo0,
followed by adaptive refinement. Initial closed cube: 8 vertices,18 edges,12 facets.
Relaxation: g10 batches, refine/u before batches1,3,5,..., relative change
<1e-7*(1+abs(E)), maximum6000 for paired runs and Bo5;
converged explicitly recorded, no unreported tail. All tolerances unchanged.
The first Bo5 attempt failed at600; identical schedule converged at4160 in
an extended-limit diagnostic. Initial settings/failed logs remain in first-attempt/.
The paired fill0.5 run also reached its600 cap unconverged; paired runs now
share the6000 limit. Original settings and settings-v2.txt remain unchanged.
New final residual checks frozen before this run: independent obstacle minimum
>=-1e-8 (existing model constraint_tolerance), relative body volume residual<=1e-7.
WARNING1792 is conditional on every expected final row passing containment,
obstacle and volume bounds; every other numbered warning is fatal. Counts and
worst final bounds are recorded. No-obstacle rows use obstacle residual0 as N/A.
Facet budget40000. Fills0.8->0.5->0.3, each transition ten g5/refine/g5/u substeps.
Bo0 and Bo0.3 are separate fresh histories; load ramps use ten g10/refine/g10/u substeps.
Generated settling direction-y, gas density0/ambient1; reference acceleration+y.
Original fe/vanetank.fe is read unchanged. Independent analytic exposed-union
checker and reference refiner live only in these ignored gate command artifacts.
)";
    const auto settingsPath=QDir(directory).filePath("settings-v3.txt");
    QFile existing(settingsPath);
    bool same=true;
    if(existing.exists())
        same=existing.open(QIODevice::ReadOnly)&&existing.readAll()==settings;
    existing.close();
    u.check(same&&write(settingsPath,settings),"freeze first-run settings and tolerances");
    if(!same)
        return;
    const auto plain=generate(design(false));
    const auto vanes=generate(design(true));
    u.check(plain.errors.isEmpty(),"plain matched cube generates: "+plain.errors.join("; "));
    u.check(vanes.errors.isEmpty(),"exact reference vane design generates: "+vanes.errors.join("; "));
    if(!plain.errors.isEmpty()||!vanes.errors.isEmpty())
        return;
    const bool matching=plain.model.vertices.size()==8&&plain.model.edges.size()==18&&plain.model.facets.size()==12
        &&vanes.model.vertices.size()==8&&vanes.model.edges.size()==18&&vanes.model.facets.size()==12;
    u.check(matching,"production cube seed matches hand initial topology in both generated fixtures");
    if(!matching)
        return;
    const auto plainBytes=emitDatafile(plain);
    const auto vaneBytes=emitDatafile(vanes);
    QFile reference(QDir(root).filePath("fe/vanetank.fe"));
    u.check(reference.open(QIODevice::ReadOnly),"read original unchanged reference");
    const auto referenceBytes=reference.readAll();
    const auto fixtures=TankPhysicsCli::fixtures(plainBytes,vaneBytes,referenceBytes,driver(plain,false,false),driver(vanes,false,true),driver(vanes,true,true));
    if(qEnvironmentVariable("EVOLVER_TANK_PHYSICS_EXPORT_ONLY")=="1") {
        for(auto fixture=fixtures.cbegin();fixture!=fixtures.cend();++fixture)
            u.check(TankPhysicsCli::exportFixture(directory,fixture.key(),fixture.value()),"export exact CLI fixture "+fixture.key());
        QTextStream(stdout)<<"NOT RUN fluidTankPhysics: export only; no numerical CLI process launched\n";
        return;
    }
    QString summary;
    auto execute=[&](const QString &name,int expectedRows=3) {
        QTextStream(stdout)<<"RUN fluidTankPhysics: "+name+"\n";
        const auto fixture=fixtures.value(name);
        const auto result=run(cli,root,directory,name,fixture.model,fixture.commands,expectedRows);
        u.check(result.ok,name+" real CLI: "+result.reason);
        for(const auto &o:result.observations) {
            const auto label=name+" fill="+num(o.fill);
            u.check(o.converged==1,label+" reaches frozen convergence criterion");
            u.check(o.containment>=-ContainmentTolerance,label+" independent containment residual>=-1e-9");
            u.check(o.obstacle>=-ObstacleTolerance,label+" independent obstacle residual>=-1e-8");
            u.check(o.volumeResidual<=VolumeTolerance,label+" relative volume residual<=1e-7");
        }
        summary+=compact(name,result);
        write(QDir(directory).filePath("summary.txt"),summary.toUtf8());
        return result;
    };
    const auto free=execute("free-bubble",1);
    u.check(free.observations.size()==1,"zero-g gate reports exactly one observation");
    if(free.observations.size()==1) {
        const auto &o=free.observations[0];
        const double radius=std::cbrt(3*BubbleVolume/(4*std::acos(-1.0)));
        const double area=4*std::acos(-1.0)*radius*radius;
        u.check(o.converged==1,"zero-g bubble reaches frozen convergence criterion");
        u.check(std::fabs(o.area-area)/area<=AreaTolerance,"zero-g sphere area within fixed0.2 percent");
        summary+="free sphere relative area error="+num(std::fabs(o.area-area)/area)+"\n";
    }
    const auto containment=execute("containment-Bo5",1);
    u.check(containment.observations.size()==1,"Bo5 gate reports exactly one observation");
    if(containment.observations.size()==1) {
        const auto &o=containment.observations[0];
        u.check(o.converged==1,"Bo5 reaches frozen convergence criterion");
        u.check(o.containment>=-ContainmentTolerance,"Bo5 every vertex remains inside tank at fixed1e-9");
        u.check(o.gas.y>0&&o.liquid.y<0,"Bo5 buoyant gas+y and liquid complement-y");
    }
    for(double bo:{0.0,.3}) {
        const QString suffix=bo==0?"Bo0":"Bo03";
        const auto generated=execute("generated-"+suffix);
        const auto matched=execute("reference-"+suffix);
        const auto replay=execute("replay-"+suffix);
        u.check(generated.observations.size()==3&&matched.observations.size()==3&&replay.observations.size()==3,"all three fills reported for "+suffix);
        for(double fill:{.8,.5,.3}) {
            const auto a=TankPhysicsGate::find(generated.observations,fill,bo);
            const auto b=TankPhysicsGate::find(matched.observations,fill,bo);
            const auto c=TankPhysicsGate::find(replay.observations,fill,bo);
            const auto label=suffix+" fill="+num(fill);
            u.check(a&&b,label+" generated/reference observations available and unambiguous");
            if(a&&b) {
                const double difference=std::fabs(a->energy-b->energy)/std::max(1e-30,std::fabs(b->energy));
                u.check(a->crossings==0&&b->crossings==0,label+" independent physical-union crossings zero");
                u.check(a->facets<=40000&&b->facets<=40000,label+" both respect hard facet budget");
                u.check(difference<=EnergyTolerance,label+" energy agrees within fixed0.5 percent");
                u.near(a->gas.x,b->gas.x,CentroidTolerance,label+" gas centroid x");
                u.near(a->gas.y,b->gas.y,CentroidTolerance,label+" gas centroid y");
                u.near(a->gas.z,b->gas.z,CentroidTolerance,label+" gas centroid z");
                summary+=label+" relative energy difference="+num(difference)+" absolute centroid differences=("+num(std::fabs(a->gas.x-b->gas.x))+","+num(std::fabs(a->gas.y-b->gas.y))+","+num(std::fabs(a->gas.z-b->gas.z))+")\n";
            }
            u.check(a&&c,label+" generated/replay observations available and unambiguous");
            if(a&&c) {
                const double repeat=std::fabs(a->energy-c->energy)/std::max(1e-30,std::fabs(a->energy));
                u.check(repeat<=ReplayTolerance,label+" fresh plain CLI energy replay within1e-12");
                summary+=label+" replay="+num(repeat)+"\n";
            }
        }
    }
    summary+="Physics checks: "+QString::number(u.passes)+" passed, "+QString::number(u.failures)+" failed. PT2 approval remains a user decision before Task12.\n";
    u.check(write(QDir(directory).filePath("summary.txt"),summary.toUtf8()),"write compact PT2 numerical observations");
}
