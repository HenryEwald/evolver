#include "unit.h"
#include "fluid/sweep.h"
#include "fluid/tankvolume.h"
#include "authoring/programsource.h"
#include "fluidfixture.h"
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <limits>
using namespace Fluid;
namespace {
using Statement=Authoring::Statement;
QString number(double value)
{
    return QString::number(value,'g',17);
}
FluidDesign sweepDesign(bool obstacle=true)
{
    auto d=FluidDesign::empty();
    d.units.system="dimensionless";
    d.units.lengthScale="1";
    d.gravity.enabled=true;
    d.gravity.bond="0.3";
    d.gravity.direction={"0","1","0"};
    d.mesh.targetLength="0.2";
    d.study.refinements=1;
    d.study.iterations=1;
    d.fluids[0].density="1";
    d.fluids[1].density="0";
    d.fluids[1].tension="1";
    Feature tank;
    tank.id=Authoring::newAuthorId();
    tank.name="Tank";
    tank.kind=FeatureKind::DomedTank;
    tank.role=Role::Wall;
    tank.dims={{"radius","1"},{"length","1.2"},{"low_aspect","0.5"},{"high_aspect","0.5"},{"wall","0.05"}};
    Feature body;
    body.id=Authoring::newAuthorId();
    body.name="Bubble";
    body.kind=FeatureKind::Box;
    body.role=Role::Gas;
    body.fluid=d.fluids[1].id;
    body.origin={"0","0","0"};
    body.dims={{"width","0.2"},{"depth","0.2"},{"height","0.2"}};
    d.features={tank,body};
    d.angles={{body.fluid,tank.id,"0"}};
    if(obstacle) {
        Feature plate;
        plate.id=Authoring::newAuthorId();
        plate.name="Distant plate";
        plate.role=Role::Obstacle;
        plate.kind=FeatureKind::Plate;
        plate.origin.z="0.7";
        plate.dims={{"width","0.4"},{"depth","0.4"},{"half_thickness","0.02"}};
        d.features.append(plate);
    }
    d.sweep.body=body.id;
    d.sweep.from="0.998";
    d.sweep.to="0.998";
    d.sweep.step="0.001";
    d.sweep.maxIterations=10;
    d.sweep.tolerance="1e-7";
    return d;
}
QString callable(const Authoring::ProgramDocument &program,const Statement &s)
{
    const auto variable=program.variable(s.variable);
    return variable?variable->name:s.callee;
}
const Statement *definition(const Authoring::ProgramDocument &p,const QString &name)
{
    for(const auto &s:p.statements)
        if(s.isDefinition()&&!s.prototype&&callable(p,s)==name)
            return &s;
    return nullptr;
}
QStringList errors(const Authoring::ProgramDocument &p,const GeneratedStudy &s)
{
    QStringList names,failures;
    for(const auto &parameter:s.model.parameters)
        names.append(parameter.name);
    for(const auto &diagnostic:p.validate(names))
        if(diagnostic.severity==Authoring::Diagnostic::Error)
            failures.append(diagnostic.message);
    return failures;
}
bool bounded(const QByteArray &source,int limit)
{
    for(const auto &line:source.split('\n'))
        if(line.size()>limit)
            return false;
    return true;
}
void exportEvidence(Unit &u,const QString &name,const GeneratedStudy &study,const QString &commands)
{
    const auto directory=qEnvironmentVariable("EVOLVER_SWEEP_EVIDENCE_DIR");
    if(directory.isEmpty())
        return;
    QDir().mkpath(directory);
    const auto model=emitDatafile(study);
    const auto script=(commands+"q\nq\n").toUtf8();
    QFile datafile(QDir(directory).filePath(name+".fe"));
    QFile commandfile(QDir(directory).filePath(name+".cmd"));
    u.check(bounded(script,240),"CLI probe lines fit initial input buffer: "+name);
    u.check(!model.isEmpty()&&datafile.open(QIODevice::WriteOnly)&&datafile.write(model)==model.size(),"export sweep model "+name);
    u.check(commandfile.open(QIODevice::WriteOnly)&&commandfile.write(script)==script.size(),"export sweep commands "+name);
}
QString print(const QString &tag,const QStringList &values)
{
    QStringList formats;
    for(int i=0;i<values.size();++i)
        formats.append("%.17g");
    return "{\n printf \""+tag+" "+formats.join(" ")+"\\n\",\n "+values.join(",\n ")+";\n}\n";
}
QString endpointExpression(const Authoring::ProgramDocument &program,const QString &procedure,const QString &variable)
{
    for(const auto &row:program.rows()) {
        const auto &s=*row.statement;
        if(s.kind!=Statement::Kind::Assignment||callable(program,s)!=variable||!s.expression.contains("kk"))
            continue;
        for(const auto ancestor:program.ancestors(s.authorId))
            if(ancestor->isDefinition()&&callable(program,*ancestor)==procedure)
                return s.expression;
    }
    return {};
}
}
UNIT_SUITE(fluidSweepParser)
{
    const QString fixture="FLUID_SWEEP,0.8,0.3,none,1.172861,0,0.4116,0.02696,0,-0.1029,-0.00674,1.23,0,20";
    const auto rows=parseSweep("noise\n  "+fixture+"  \r\nFLUID_SWEEP,0.7,-0.2,push_1,2,1,2,3,-1,-2,-3,9,4,600\n"+fixture+"\nfluid_report obstacle_crossings 0 deepest 0\n");
    u.check(rows.size()==3,"three exact fourteen-field rows amid noise and CRLF");
    if(rows.size()==3) {
        const auto &r=rows[0];
        u.near(r.value,.8,0,"fixture value");
        u.near(r.bond,.3,0,"fixture signed Bond");
        u.check(r.start=="none"&&r.crossings==0&&r.iterations==20,"fixture label and integer counts");
        u.near(r.vGas,1.172861,0,"fixture gas volume");
        u.near(r.gasCentroid.x,0,0,"fixture gas x");
        u.near(r.gasCentroid.y,.4116,0,"fixture gas y");
        u.near(r.gasCentroid.z,.02696,0,"fixture gas z");
        u.near(r.liquidCentroid.x,0,0,"fixture liquid x");
        u.near(r.liquidCentroid.y,-.1029,0,"fixture liquid y");
        u.near(r.liquidCentroid.z,-.00674,0,"fixture liquid z");
        u.near(r.energy,1.23,0,"fixture energy");
        u.check(rows[1].start=="push_1"&&rows[1].crossings==4&&rows[1].iterations==600,"second row preserves distinct push and counts");
        u.near(rows[1].bond,-.2,0,"negative Bond preserved");
    }
    auto replace=[&](int field,const QString &value) {
        auto fields=fixture.split(',');
        fields[field]=value;
        return fields.join(',');
    };
    const QStringList invalidReals{"bad","NaN","nan","inf","-inf","1e999"};
    for(int field:{1,2,4,5,6,7,8,9,10,11})
        for(const auto &value:invalidReals)
            u.check(parseSweep(replace(field,value)).isEmpty(),"reject real field "+QString::number(field)+"="+value+" despite valid integer tails");
    const QStringList invalidCounts{"bad","1.5","-1","2147483648","999999999999999999999999","1e2",""};
    for(int field:{12,13})
        for(const auto &value:invalidCounts)
            u.check(parseSweep(replace(field,value)).isEmpty(),"reject count field "+QString::number(field)+"="+value);
    u.check(parseSweep(replace(3,"")).isEmpty()&&parseSweep(replace(3,"   ")).isEmpty(),"empty and whitespace starting labels refused");
    auto fields=fixture.split(',');
    fields.removeLast();
    u.check(parseSweep(fields.join(',')).isEmpty(),"thirteen fields refused");
    u.check(parseSweep(fixture+",0").isEmpty(),"fifteen fields refused");
    u.check(parseSweep("prefix "+fixture).isEmpty(),"tag must begin the trimmed line");
    const auto maximum=parseSweep(replace(12,"2147483647"));
    u.check(maximum.size()==1&&maximum[0].crossings==std::numeric_limits<int>::max(),"maximum valid integer count accepted");
}
UNIT_SUITE(fluidSweepProcedures)
{
    GeneratedStudy geometry;
    PlateObstacle plate;
    plate.pieces={{{-1,-1},{1,-1},{1,1},{-1,1}}};
    for(int i=0;i<4;++i) {
        plate.origin.z=3*i;
        plate.halfThickness=.02*(i+1);
        geometry.obstacles.append(plate);
    }
    const auto source=obstacleProcedureText(geometry,999).toUtf8();
    const auto imported=Authoring::importProgramText(source);
    u.check(imported.valid&&imported.diagnostics.isEmpty(),"four obstacle procedures import without diagnostics");
    if(!imported.valid)
        return;
    int distances=0,depths=0;
    bool safe=true;
    for(const auto &s:imported.program.statements) {
        if(s.kind!=Statement::Kind::Function||s.prototype)
            continue;
        const auto name=callable(imported.program,s);
        distances+=name.startsWith("fluid_obstacle_dist_");
        depths+=name.startsWith("fluid_obstacle_depth_");
        if(name.startsWith("fluid_obstacle_depth_")) {
            QStringList formals;
            for(const auto &id:s.parameters)
                formals.append(imported.program.variable(id)->name);
            safe=safe&&formals==QStringList{"ax1","ay1","az1","ax2","ay2","az2"};
        }
    }
    u.check(distances==4&&depths==4,"exactly four distance and four depth definitions");
    u.check(safe,"depth arguments safely renamed coordinate tokens");
    u.check(definition(imported.program,"fluid_obstacle_refine")&&definition(imported.program,"fluid_obstacle_check"),"refine and crossing-check definitions emitted");
    const auto emitted=imported.program.emitCommandFile().source;
    const auto reimported=Authoring::importProgramText(emitted);
    u.check(reimported.valid&&reimported.diagnostics.isEmpty(),"canonical obstacle source reimports");
    QString difference;
    u.check(reimported.valid&&Authoring::sameProgram(imported.program,reimported.program,&difference),"canonical emission preserves function semantics: "+difference);
    u.check(bounded(source,900)&&bounded(emitted,1000),"actual function expressions and canonical text fit continuation buffer");
    u.check(obstacleProcedureText(GeneratedStudy{},.02).isEmpty(),"no obstacles emit no obstacle procedures");
    QStringList failures=errors(imported.program,geometry);
    u.check(failures.isEmpty(),"obstacle IR validates: "+failures.join("; "));
    auto design=sweepDesign(false);
    design.sweep.body.clear();
    auto fixture=generate(design);
    if(fixture.errors.isEmpty()) {
        fixture.program=imported.program;
        fixture.obstacles=geometry.obstacles;
        QString probes;
        probes+=print("TASK10_COPY_THRESHOLDS",{"fluid_obstacle_cuts(0.985,0,-0.1,0.985,0,0.1)","fluid_obstacle_cuts(0.97,0,-0.1,0.97,0,0.1)","fluid_obstacle_cuts(0.97,0,2.9,0.97,0,3.1)","fluid_obstacle_cuts(0.94,0,2.9,0.94,0,3.1)"});
        if(!fixture.model.edges.isEmpty()) {
            const auto &edge=fixture.model.edges[0];
            QString tail,head;
            for(const auto &vertex:fixture.model.vertices) {
                if(vertex.authorId==edge.tail)
                    tail=vertex.sourceLabel;
                if(vertex.authorId==edge.head)
                    head=vertex.sourceLabel;
            }
            auto point=[&](const QString &id,double x,double z) {
                return "vertex["+id+"].x := "+number(x)+"\nvertex["+id+"].y := 0\nvertex["+id+"].z := "+number(z)+"\n";
            };
            const QString cuts="fluid_obstacle_cuts(vertex["+tail+"].x,vertex["+tail+"].y,vertex["+tail+"].z,\n vertex["+head+"].x,vertex["+head+"].y,vertex["+head+"].z)";
            const QString selector="refine edge fluid_obstacle_edge where fluid_obstacle_edge.id == "+edge.sourceLabel+" and \n fluid_obstacle_cuts(fluid_obstacle_edge.vertex[1].x,fluid_obstacle_edge.vertex[1].y,fluid_obstacle_edge.vertex[1].z,\n fluid_obstacle_edge.vertex[2].x,fluid_obstacle_edge.vertex[2].y,fluid_obstacle_edge.vertex[2].z) == 0;\n";
            probes+=point(tail,0,-.1)+point(head,0,.1);
            probes+="fluid_obstacle_check()\n";
            probes+=print("TASK10_DEEP_EDGE",{cuts,"fluid_obstacle_crossings","fluid_obstacle_deepest"});
            probes+="fluid_probe_before := vertex_count\n{\n "+selector+"}\n";
            probes+=print("TASK10_DEEP_SPLIT_DELTA",{"vertex_count-fluid_probe_before"});
            probes+=point(tail,.99,-.1)+point(head,.99,.1);
            probes+=print("TASK10_SHALLOW_EDGE",{cuts});
            probes+="fluid_probe_before := vertex_count\n{\n "+selector+"}\n";
            probes+=print("TASK10_SHALLOW_SPLIT_DELTA",{"vertex_count-fluid_probe_before"});
        }
        exportEvidence(u,"procedures",fixture,probes);
        const int budget=fixture.model.facets.size()+1;
        const auto budgetImport=Authoring::importProgramText(obstacleProcedureText(geometry,0,budget).toUtf8());
        u.check(budgetImport.valid&&budgetImport.diagnostics.isEmpty(),"tight facet-budget source imports");
        if(budgetImport.valid) {
            fixture.program=budgetImport.program;
            QString budgetCommands="fluid_probe_before := facet_count\nfluid_obstacle_refine()\n";
            budgetCommands+=print("TASK10_HARD_BUDGET",{"fluid_probe_before","facet_count",QString::number(budget)});
            exportEvidence(u,"facet-budget",fixture,budgetCommands);
        }
    }
}
UNIT_SUITE(fluidSweepIntegration)
{
    const auto d=sweepDesign();
    const auto study=generate(d);
    u.check(study.errors.isEmpty(),"sweep fixture generates: "+study.errors.join("; "));
    if(!study.errors.isEmpty())
        return;
    u.check(study.bodyMomentQuantities.value("1").size()==3&&study.containerBodies.size()==1,"sweep retains engine moments and unambiguous container membership");
    u.near(study.requestedBaseBond,.3,1e-15,"requested base Bond survives coarse-model zeroing");
    u.check(study.bodyBondLoads.size()==1,"one body signed load metadata retained");
    for(const auto &load:study.bodyBondLoads) {
        u.near(load.requested,load.ratio*.3,1e-15,"requested body load retains density ratio");
        bool zero=false;
        for(const auto &parameter:study.model.parameters)
            if(parameter.name==load.parameter)
                zero=parameter.value.toDouble()==0;
        u.check(zero,"obstacle coarse mesh starts with zero "+load.parameter);
        u.check(load.ratio<0,"gas Bond ratio preserves negative sign");
    }
    bool hooks=true,protectedSelectors=true,rampAfter=true;
    int refineCount=0,rampIndex=-1,lastRefine=-1,definitions=0;
    for(const auto &s:study.program.statements) {
        if(s.isDefinition()&&!s.prototype&&callable(study.program,s)=="fluid_obstacle_refine")
            ++definitions;
        if(s.kind!=Statement::Kind::Command||callable(study.program,s)!="fluid_solve")
            continue;
        for(int i=0;i<s.body.size();++i) {
            const auto &operation=s.body[i];
            if(callable(study.program,operation)=="fluid_set_bond")
                rampIndex=i;
            if(!operation.actionId.startsWith("mesh.refine"))
                continue;
            ++refineCount;
            lastRefine=i;
            hooks=hooks&&i+1<s.body.size()&&callable(study.program,s.body[i+1])=="fluid_obstacle_refine";
            if(operation.actionId=="mesh.refine")
                protectedSelectors=protectedSelectors&&i>0&&callable(study.program,s.body[i-1])=="fluid_obstacle_guard";
            else
                protectedSelectors=protectedSelectors&&operation.arguments.value("selector").contains("fluid_obstacle_cuts");
        }
        rampAfter=rampAfter&&rampIndex>lastRefine;
    }
    u.check(definitions==1,"stub replacement leaves one obstacle-refine definition");
    u.check(refineCount>0&&hooks,"each solve refinement retains its immediately following obstacle hook");
    u.check(protectedSelectors,"solve protects crossings before splitting edges");
    u.check(rampIndex>=0&&rampAfter,"requested Bond ramp occurs after global refinement");
    const auto failures=errors(study.program,study);
    u.check(failures.isEmpty(),"integrated program bindings validate: "+failures.join("; "));
    const auto sweep=definition(study.program,"fluid_sweep");
    u.check(sweep&&!sweep->body.isEmpty(),"configured sweep has a callable definition");
    const auto source=study.program.emitCommandFile().source;
    const auto imported=Authoring::importProgramText(source);
    u.check(imported.valid&&imported.diagnostics.isEmpty(),"actual composed solve/sweep canonical source reimports");
    u.check(bounded(source,1000),"composed source preserves expression wrapping");
    int rows=0;
    bool fields=true;
    for(const auto &row:study.program.rows()) {
        const auto &s=*row.statement;
        if(s.kind!=Statement::Kind::Printf||!s.format.startsWith("FLUID_SWEEP,"))
            continue;
        ++rows;
        fields=fields&&s.format.split(',').size()==14&&s.values.size()==13;
        fields=fields&&s.values.value(2)=="\"none\"";
    }
    u.check(rows==1&&fields,"default none output binds exactly thirteen values to fourteen CSV fields");
    const auto volume=containmentMoments(study.containers[0])->volume;
    const auto direct=sweepProcedureText(study,d.sweep,volume,"1",{});
    const auto directImported=Authoring::importProgramText(direct.toUtf8());
    u.check(!direct.isEmpty()&&directImported.valid&&directImported.diagnostics.isEmpty(),"sweep text helper imports actual body moments and volume");
    const auto moments=study.bodyMomentQuantities.value("1");
    QString probes;
    probes+=print("TASK10_FUNCTIONS",{"fluid_obstacle_dist_1(0,0,0.75)","fluid_obstacle_depth_1(0,0,0.65,0,0,0.75)"});
    probes+=print("TASK10_GUARDS",{"fluid_obstacle_depth_1(0,0,0.75,0,0,0.8)","fluid_obstacle_depth_1(0,0,0.7,0.1,0,0.7)","fluid_obstacle_depth_1(0,0,0.7,0,0,0.8)"});
    probes+="fluid_obstacle_check()\nfluid_obstacle_refine()\nfluid_obstacle_check()\n";
    probes+=print("TASK10_INITIAL",{"fluid_obstacle_crossings","fluid_obstacle_deepest","facet_count"});
    probes+="fluid_set_bond(0.003)\n";
    QStringList loads;
    for(const auto &load:study.bodyBondLoads)
        loads.append(load.parameter);
    probes+=print("TASK10_LOADS",loads);
    probes+="fluid_set_bond(0)\nfluid_sweep()\n";
    probes+=print("TASK10_MOMENTS",{moments[0]+".value",moments[1]+".value",moments[2]+".value"});
    exportEvidence(u,"sweep",study,probes);
    const QMap<QString,QString> constants{{"kk","10"},{"bnew","0.125"},{"bstart","1e30"},{"savedbase","-0.125"},{"loadstart1","1e30"},{"loadtarget1","0.125"},{"restoreload1","1e30"},{"savedload1","-0.125"}};
    QString endpointCommands;
    for(auto i=constants.cbegin();i!=constants.cend();++i) {
        endpointCommands+=i.key()+" := "+i.value()+"\n";
    }
    const auto load=study.bodyBondLoads.cbegin().value();
    const QVector<QPair<QString,QString>> endpointCases{{"fluid_ramp_bond","fluid_bond"},{"fluid_ramp_bond",load.parameter},{"fluid_kick",load.parameter}};
    int endpoint=0;
    for(const auto &test:endpointCases) {
        const auto expression=endpointExpression(study.program,test.first,test.second);
        // Conditional expressions exceed the arithmetic-only advisory
        // evaluator. The real CLI evaluates these exact emitted expressions
        // against +/-0.125 with a 1e30 interpolation start.
        u.check(!expression.isEmpty(),"generated endpoint expression exported: "+test.first+" "+test.second);
        endpointCommands+=print("TASK10_EXACT_ENDPOINT_"+QString::number(endpoint++),{expression});
    }
    exportEvidence(u,"exact-endpoints",study,endpointCommands);
}
UNIT_SUITE(fluidSweepValidation)
{
    const auto base=sweepDesign(false);
    const auto valid=generate(base);
    u.check(valid.errors.isEmpty(),"unobstructed sweep baseline generates: "+valid.errors.join("; "));
    if(!valid.errors.isEmpty())
        return;
    auto rejected=[&](FluidDesign d,const QString &description) {
        const auto generated=generate(d);
        u.check(!generated.errors.isEmpty(),description+": "+generated.errors.join("; "));
    };
    for(const auto &boundary:QStringList{"0","1","-0.01","1.01","nan","inf","missing"}) {
        auto d=base;
        d.sweep.from=boundary;
        rejected(d,"reject invalid fill "+boundary);
    }
    for(const auto &step:QStringList{"0","-0.1","inf","nan","1e-300"}) {
        auto d=base;
        d.sweep.to="0.8";
        d.sweep.step=step;
        rejected(d,"reject unsafe step "+step);
    }
    for(const auto &tolerance:QStringList{"0","-1","inf","nan"}) {
        auto d=base;
        d.sweep.tolerance=tolerance;
        rejected(d,"reject invalid tolerance "+tolerance);
    }
    for(int maximum:{0,-1}) {
        auto d=base;
        d.sweep.maxIterations=maximum;
        rejected(d,"reject nonpositive maximum "+QString::number(maximum));
    }
    auto d=base;
    d.sweep.pushes={{"0","0","0"}};
    rejected(d,"zero push vector refused");
    d.sweep.pushes={{"inf","0","1"}};
    rejected(d,"nonfinite push vector refused");
    d=base;
    d.sweep.variable="undeclared";
    rejected(d,"undeclared runtime parameter refused");
    d.parameters.append({Authoring::newAuthorId(),"undeclared","1",false});
    rejected(d,"nonruntime design parameter refused");
    d.parameters[0].runtime=true;
    const auto runtime=generate(d);
    u.check(runtime.errors.isEmpty(),"declared runtime parameter sweep accepted: "+runtime.errors.join("; "));
    d.sweep.variable="fluid_viscosity";
    d.parameters[0].name="fluid_viscosity";
    const auto prefixedRuntime=generate(d);
    u.check(prefixedRuntime.errors.isEmpty(),"fluid-prefixed runtime parameter remains legal when it does not collide: "+prefixedRuntime.errors.join("; "));
    d.sweep.variable="index";
    d.parameters[0].name="index";
    rejected(d,"runtime parameter cannot silently bind to a sweep loop local");
    d=base;
    d.sweep.body="missing-body";
    rejected(d,"unknown selected body refused");
    d=base;
    d.features[1].gasModel="ideal_gas";
    rejected(d,"ideal gas cannot silently change a nonexistent fixed target");
    const double volume=containmentMoments(valid.containers[0])->volume;
    auto missing=valid;
    missing.bodyMomentQuantities.clear();
    missing.bodyMomentUnavailable["1"]="shared interface";
    u.check(sweepProcedureText(missing,base.sweep,volume,"1",{}).isEmpty(),"unavailable moment refuses direct sweep text");
    missing=valid;
    missing.containerBodies.clear();
    u.check(sweepProcedureText(missing,base.sweep,volume,"1",{}).isEmpty(),"missing container association refuses direct sweep text");
    missing=valid;
    missing.containers.append(valid.containers[0]);
    missing.containerFeatures.append("ambiguous");
    missing.containerBodies["ambiguous"]={"1"};
    u.check(sweepProcedureText(missing,base.sweep,volume,"1",{}).isEmpty(),"ambiguous containers refuse direct sweep text");
    missing=valid;
    const auto obstructed=generate(sweepDesign());
    missing.obstacles=obstructed.obstacles;
    if(!missing.obstacles.isEmpty())
        missing.obstacles.append(missing.obstacles[0]);
    u.check(sweepProcedureText(missing,base.sweep,volume,"1",{}).isEmpty(),"unsupported overlapping obstacles refuse direct sweep text");
    auto closeDensity=base;
    closeDensity.fluids[0].density="9999999999999998";
    closeDensity.fluids[1].density="10000000000000000";
    const auto contrast=generate(closeDensity);
    u.check(contrast.errors.isEmpty(),"near-equal finite densities generate");
    u.near(contrast.bodyBondLoads.value("1").ratio,2e-16,1e-30,"ramp density contrast retains subtraction precision");
    u.check(sweepProcedureText(valid,base.sweep,volume,"1",{{0,0,0}}).isEmpty(),"direct zero push refused");
    const auto subnormal=sweepProcedureText(valid,base.sweep,volume,"1",{{1e-320,0,0}});
    u.check(!subnormal.isEmpty()&&subnormal.contains("fluid_kick(1,0,0)"),"finite subnormal push normalizes to the unit x direction");
    const QRegularExpression nonfinite("\\b(nan|inf)\\b",QRegularExpression::CaseInsensitiveOption);
    u.check(!nonfinite.match(subnormal).hasMatch(),"subnormal push emits no nonfinite literals");
}
UNIT_SUITE(fluidSweepMultipleBodies)
{
    auto d=sweepDesign();
    d.mesh.targetLength="0.04";
    d.features[1].origin.x="-0.4";
    auto second=d.features[1];
    second.id=Authoring::newAuthorId();
    second.name="Other bubble";
    second.origin.x="0.4";
    auto fluid=d.fluids[1];
    fluid.id=Authoring::newAuthorId();
    fluid.name="Other";
    fluid.density="3";
    second.fluid=fluid.id;
    d.fluids.append(fluid);
    d.features.append(second);
    d.tensions.append({d.fluids[1].id,fluid.id,"1"});
    d.angles.append({fluid.id,d.features[0].id,"0"});
    d.sweep.pushes={{"2","0","0"}};
    d.sweep.pushBond="0.002";
    const auto study=generate(d);
    u.check(study.errors.isEmpty(),"two-body pushed sweep generates: "+study.errors.join("; "));
    if(!study.errors.isEmpty())
        return;
    u.check(study.bodyBondLoads.size()==2&&study.containerBodies.cbegin().value().size()==2,"two independent loads and container members retained");
    u.near(study.bodyBondLoads.value("1").ratio,-1.0/3,1e-15,"gas ratio uses largest reference density");
    u.near(study.bodyBondLoads.value("2").ratio,2.0/3,1e-15,"second body retains distinct positive density ratio");
    // N3 step 3: unequal tensions with a direct dimensionless Bond. One base serves both
    // bodies, so each target is continuous on either side of the base, in either order.
    for(const bool reversed:{false,true}) {
        auto unequal=d;
        // Body order follows the solids, so reverse which body carries the larger tension.
        (reversed?unequal.fluids[1]:unequal.fluids.last()).tension="2";
        const auto mixed=generate(unequal);
        u.check(mixed.errors.isEmpty()&&mixed.bodyBondLoads.size()==2,"unequal-tension bodies generate: "+mixed.errors.join("; "));
        if(!mixed.errors.isEmpty())
            continue;
        const double base=mixed.requestedBaseBond;
        u.near(base,reversed?.6:.3,1e-15,"base Bond refers to the first body's tension");
        for(const auto &load:mixed.bodyBondLoads) {
            u.near(load.ratio*base,load.requested,1e-15,"ratio at the base reproduces the requested load "+load.parameter);
            u.near(load.ratio*base*(1+1e-9),load.requested,1e-9,"ramp target just above the base stays continuous "+load.parameter);
            u.near(load.ratio*base*(1-1e-9),load.requested,1e-9,"ramp target just below the base stays continuous "+load.parameter);
        }
    }
    const auto source=QString::fromUtf8(study.program.emitCommandFile().source);
    for(const auto &entry:study.bodyMomentQuantities)
        for(const auto &name:entry)
            u.check(source.contains(name+".value"),"container complement uses member moment "+name);
    QStringList expressions;
    for(const auto &load:study.bodyBondLoads)
        expressions.append(load.parameter);
    expressions+=QStringList{"gx","gy","gz"};
    QString commands;
    int i=0;
    for(const auto &load:study.bodyBondLoads)
        commands+=load.parameter+" := "+number(i++==0?-.001:.004)+"\n";
    commands+="gx := 0\ngy := 1\ngz := 0\nfluid_sweep()\n";
    commands+=print("TASK10_RESTORED",expressions);
    exportEvidence(u,"multiple-push",study,commands);
}
UNIT_SUITE(fluidSweepContactComposition)
{
    auto d=FluidDesign::empty();
    d.gravity.enabled=false;
    d.mesh.targetLength="0.3";
    d.study.refinements=1;
    Feature tank;
    tank.id=Authoring::newAuthorId();
    tank.name="Tank";
    tank.kind=FeatureKind::DomedTank;
    tank.role=Role::Wall;
    tank.dims={{"radius","10"},{"length","12"},{"low_aspect","0.5"},{"high_aspect","0.5"},{"wall","0.5"}};
    Feature wet;
    wet.id=Authoring::newAuthorId();
    wet.name="Wetted";
    wet.kind=FeatureKind::Cylinder;
    wet.role=Role::Gas;
    wet.fluid=d.fluids[1].id;
    wet.origin.z="-2";
    wet.dims={{"radius","10"},{"height","4"}};
    auto gas=d.fluids[1];
    gas.id=Authoring::newAuthorId();
    gas.name="Other gas";
    d.fluids.append(gas);
    auto bubble=wet;
    bubble.id=Authoring::newAuthorId();
    bubble.name="Free bubble";
    bubble.kind=FeatureKind::Sphere;
    bubble.origin={};
    bubble.fluid=gas.id;
    bubble.dims={{"radius","1"}};
    Feature obstacle;
    obstacle.id=Authoring::newAuthorId();
    obstacle.name="Remote obstacle";
    obstacle.role=Role::Obstacle;
    obstacle.kind=FeatureKind::Plate;
    obstacle.origin.z="8";
    obstacle.dims={{"width","1"},{"depth","1"},{"half_thickness","0.02"}};
    d.features={tank,wet,bubble,obstacle};
    d.angles={{wet.fluid,tank.id,"30"},{gas.id,tank.id,"0"}};
    d.tensions={{wet.fluid,gas.id,"72.75"}};
    const auto study=generate(d);
    u.check(study.errors.isEmpty(),"mixed contact/free multibody obstacle composition: "+study.errors.join("; "));
    if(!study.errors.isEmpty())
        return;
    int contacts=0,globals=0;
    bool hooks=true,selectors=true;
    for(const auto &s:study.program.statements) {
        if(s.kind!=Statement::Kind::Command||callable(study.program,s)!="fluid_solve")
            continue;
        for(int i=0;i<s.body.size();++i) {
            const auto &operation=s.body[i];
            if(!operation.actionId.startsWith("mesh.refine"))
                continue;
            contacts+=operation.actionId=="mesh.refine_selected";
            globals+=operation.actionId=="mesh.refine";
            hooks=hooks&&i+1<s.body.size()&&callable(study.program,s.body[i+1])=="fluid_obstacle_refine";
            if(operation.actionId=="mesh.refine_selected") {
                const auto selector=operation.arguments.value("selector");
                selectors=selectors&&selector.contains("on_constraint")&&selector.contains("fluid_obstacle_cuts")&&selector.contains("and");
            }
            else
                selectors=selectors&&i>0&&callable(study.program,s.body[i-1])=="fluid_obstacle_guard";
        }
    }
    u.check(contacts>0&&globals>0,"mixed solve contains both contact and global refinements");
    u.check(hooks,"contact composition retains hooks immediately after each refinement");
    u.check(selectors,"contact selector restriction and global guard both protect crossing parents");
    const auto failures=errors(study.program,study);
    u.check(failures.isEmpty(),"mixed composed bindings validate: "+failures.join("; "));
}
