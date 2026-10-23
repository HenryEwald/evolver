#include "zerovanegen.h"
#include "bodymoments.h"
#include "evaluator.h"
#include "report.h"
#include "tankvolume.h"
#include "vaneprofiles.h"
#include "orbit.h"
#include "vecmath.h"
#include <QUuid>
#include <QRegularExpression>
#include <algorithm>
#include <limits>
namespace Fluid {
namespace {
// Stable document identities are independent of traversal through hash tables.
Id generatedId(const FluidDesign &d,const QString &key)
{
    return QUuid::createUuidV5(QUuid(d.id),"zero-vane/"+key.toUtf8()).toString(QUuid::WithoutBraces);
}
QString featureName(const FluidDesign &d,const Id &id)
{
    const auto f=d.feature(id);
    return f ? f->name : id;
}
bool scopedToBody(const Feature &f,const Id &body)
{
    const QString scope=f.dims.value("applies_to").trimmed();
    return scope.isEmpty() || scope==body;
}
// Check each triangle against its known extruded sector patch, rather than
// accepting a mesh with a positive aggregate volume but inverted faces.
bool orientedSeed(const ZeroVaneLayout &l,double low,double high)
{
    QMap<QPair<int,int>,QPair<int,int>> uses;
    for(int i=0;i<l.seed.mesh.triangles.size();++i) {
        const auto &t=l.seed.mesh.triangles[i];
        const auto a=l.seed.mesh.vertices[t.v[0]].p;
        const auto b=l.seed.mesh.vertices[t.v[1]].p;
        const auto c=l.seed.mesh.vertices[t.v[2]].p;
        const auto n=cross(b-a,c-a);
        if(!(norm(n)>2e-12) || !std::isfinite(norm(n)))return false;
        const double ta=dot(a-l.set.point,l.set.axis),tb=dot(b-l.set.point,l.set.axis),tc=dot(c-l.set.point,l.set.axis);
        if(std::fabs(ta-tb)<1e-10 && std::fabs(ta-tc)<1e-10) {
            const double sign=std::fabs(ta-high)<1e-8?1:(std::fabs(ta-low)<1e-8?-1:0);
            if(sign*dot(n,l.set.axis)<=0)return false;
        } else {
            const auto &polygon=l.seed.sectorPolygons[l.seed.triangleSector[i]];
            bool outward=false;
            for(int j=0;j<polygon.size();++j) {
                const auto p=polygon[j],q=polygon[(j+1)%polygon.size()];
                const auto start=l.set.point+l.set.e1*p.x()+l.set.e2*p.y();
                const auto edge=l.set.e1*(q.x()-p.x())+l.set.e2*(q.y()-p.y());
                const auto expected=unit(cross(edge,l.set.axis));
                if(std::fabs(dot(a-start,expected))<1e-8 && std::fabs(dot(b-start,expected))<1e-8 &&
                   std::fabs(dot(c-start,expected))<1e-8 && dot(n,expected)>0)outward=true;
            }
            if(!outward)return false;
        }
        for(int j=0;j<3;++j) {
            const int p=t.v[j],q=t.v[(j+1)%3];
            auto &u=uses[qMakePair(std::min(p,q),std::max(p,q))];
            ++u.first;u.second+=p<q?1:-1;
        }
    }
    return !uses.isEmpty() && std::all_of(uses.cbegin(),uses.cend(),[](const auto &u){return u.first==2&&u.second==0;});
}
}
GeneratedStudy generateZeroVanes(const FluidDesign &stored,const GenerateOptions &)
{
    auto d=stored;d.units=effectiveUnits(d.units);
    GeneratedStudy s;
    s.model=Authoring::ModelDocument::linearSoapFilm();
    s.model.authorId=generatedId(d,"model");
    s.program=Authoring::ProgramDocument::empty();
    const auto l=zeroVaneLayout(d);s.errors=l.errors;
    if(!s.errors.isEmpty())return s;
    Evaluator evaluator(d);
    auto value=[&](const QString &expression) {
        QString why;const auto v=evaluator.value(expression,&why);
        if(!v)s.errors.append("Zero (vane): "+why);
        return v.value_or(NAN);
    };
    s.scales={1,value(d.units.lengthScale),0,false};
    const double bond=d.gravity.enabled?value(d.gravity.bond.isEmpty()?d.gravity.magnitude:d.gravity.bond):0;
    Vec3 acceleration=d.gravity.enabled?Vec3{value(d.gravity.direction.x),value(d.gravity.direction.y),value(d.gravity.direction.z)}:Vec3{};
    if(d.gravity.enabled && !(norm(acceleration)>0))s.errors.append("Zero (vane): acceleration direction must be nonzero");
    acceleration=unit(acceleration);
    const auto body=d.feature(l.bodyFeature);
    const auto fluid=d.fluid(body->fluid);
    if(!fluid || !d.ambient())s.errors.append("Zero (vane): Gas and ambient fluid definitions are required");
    if(!s.errors.isEmpty())return s;
    const double tension=value(fluid->tension);
    if(!(tension>0))s.errors.append("Zero (vane): surface tension must be positive");
    s.scales.g=d.gravity.enabled?std::fabs(bond):0;
    // Connectivity removes sectors from the initial seed, not from the user's
    // requested full-annulus gas volume. Match the hand model: a W2 seed starts
    // smaller, then prepare restores the same requested fill as the ring.
    const auto solids=bodySolids(d,&s.errors);
    double annulusVolume=0;
    for(const auto &solid:solids)
        if(solid.feature==body->id)annulusVolume=solid.volume/std::pow(s.scales.L0,3);
    const double fill=1-annulusVolume/l.tankVolume;
    if(!(fill>0&&fill<1))s.errors.append("Zero (vane): full annulus gas volume must be strictly inside the tank volume");
    s.seam.enabled=true;s.seam.bodyFeature=l.bodyFeature;s.seam.obstacleFeature=l.obstacleFeature;s.seam.containerFeature=l.containerFeature;
    s.seam.set=l.set;s.seam.constraints=l.constraints;s.seam.state=l.state;
    s.seam.variants=body->dims.value("seed_variants").isEmpty()?standardSeeds(l.set.count):parseSeedVariants(body->dims.value("seed_variants"),l.set.count);
    s.seam.expectedEuler=l.summary.euler;s.seam.tankVolume=l.tankVolume;s.seam.tankMoment=l.tankMoment;s.seam.acceleration=acceleration;
    s.bodyNames["1"]=body->name;s.bodyFeatures["1"]=body->id;s.bodyFeatureMembers["1"]={body->id};
    s.containers={l.container};s.containerFeatures={l.containerFeature};
    s.containerBodies[l.containerFeature]={"1"};s.containerBodyFeatures[l.containerFeature]={body->id};
    s.containerAliases[l.containerFeature]=l.containerFeature;s.containerNames[l.containerFeature]=featureName(d,l.containerFeature);s.containerPhases[l.containerFeature]="Liquid";
    // V25c gas energy uses a negative acceleration potential. fluid_bond is
    // the positive requested Bond; the body's signed load remains negative.
    s.requestedBaseBond=bond;s.bodyBondLoads["1"]={"fluid_bond",-1,-bond};
    auto parameter=[&](const QString &name,double v) {
        s.model.parameters.append({generatedId(d,"parameter/"+name),name,shortest(v)});
    };
    const QSet<QString> controls{"fluid_bond","fluid_ax","fluid_ay","fluid_az","fluid_fill","fluid_tank_volume","gx","gy","gz"};
    for(const auto &p:d.parameters) {
        if(controls.contains(p.name.toLower()))s.errors.append("Zero (vane): design parameter collides with generated control: "+p.name);
        if(p.runtime) {parameter(p.name,value(p.expression));s.runtimeParameters.insert(p.name);}
    }
    parameter("fluid_bond",0);parameter("fluid_ax",acceleration.x);parameter("fluid_ay",acceleration.y);parameter("fluid_az",acceleration.z);
    parameter("fluid_fill",fill);parameter("fluid_tank_volume",l.tankVolume);
    parameter("gx",acceleration.x);parameter("gy",acceleration.y);parameter("gz",acceleration.z);
    Authoring::Constraint tank;
    tank.authorId=generatedId(d,"constraint/1");tank.sourceLabel="1";tank.formula=containmentFormula(l.container);tank.global=true;tank.nonnegative=true;
    s.model.constraints.append(tank);
    QMap<QString,Id> declarations;
    for(const auto &c:l.constraints.list) {
        Authoring::Constraint out;out.authorId=generatedId(d,"constraint/"+c.name);out.sourceLabel=c.name;
        out.formula=c.expression+" = 0";out.nonnegative=c.nonnegative;
        declarations[c.name]=out.authorId;s.model.constraints.append(out);
    }
    auto tags=[&](const QStringList &names) {
        // Keep containment on edges/facets too, as in the hand model. Global
        // containment covers newly created vertices, while these explicit tags
        // preserve element ownership through refinement and topology changes.
        QVector<Id> out{tank.authorId};
        for(const auto &name:names)out.append(declarations.value(name));
        return out;
    };
    for(int i=0;i<l.seed.mesh.vertices.size();++i) {
        Authoring::Vertex v;v.authorId=generatedId(d,"vertex/"+QString::number(i+1));v.sourceLabel=QString::number(i+1);
        const auto p=l.seed.mesh.vertices[i].p;v.coordinates={shortest(p.x),shortest(p.y),shortest(p.z)};
        v.properties.constraints=tags(l.seed.vertexConstraints[i]);s.model.vertices.append(v);
    }
    QMap<QPair<int,int>,Id> edges;
    for(auto it=l.seed.edgeConstraints.cbegin();it!=l.seed.edgeConstraints.cend();++it) {
        Authoring::Edge e;e.sourceLabel=QString::number(s.model.edges.size()+1);e.authorId=generatedId(d,"edge/"+e.sourceLabel);
        e.tail=s.model.vertices[it.key().first].authorId;e.head=s.model.vertices[it.key().second].authorId;
        e.properties.constraints=tags(it.value());edges[it.key()]=e.authorId;s.model.edges.append(e);
    }
    Authoring::Body gas;gas.sourceLabel="1";gas.authorId=generatedId(d,"body/1");gas.targetVolume=shortest(l.seed.volume);
    for(int i=0;i<l.seed.mesh.triangles.size();++i) {
        Authoring::Facet f;f.sourceLabel=QString::number(i+1);f.authorId=generatedId(d,"facet/"+f.sourceLabel);
        const auto &t=l.seed.mesh.triangles[i];
        for(int j=0;j<3;++j) {
            const int a=t.v[j],b=t.v[(j+1)%3];
            f.boundary.append({edges.value(qMakePair(std::min(a,b),std::max(a,b))),a>b});
        }
        f.properties.constraints=tags(l.seed.triangleConstraints[i]);f.properties.density=shortest(tension);
        s.model.facets.append(f);gas.boundary.append({f.authorId,false});
    }
    s.model.bodies={gas};
    Authoring::Quantity energy;energy.authorId=generatedId(d,"quantity/fluid_accel");energy.name="fluid_accel";
    Authoring::QuantityMethod method;method.instance.authorId=generatedId(d,"method/fluid_accel");method.instance.method="facet_vector_integral";method.instance.global=true;
    for(const auto &axis:QStringList{"fluid_ax","fluid_ay","fluid_az"})
        method.instance.vectorIntegrand.append("-fluid_bond*(fluid_ax*x+fluid_ay*y+fluid_az*z)^2/2*"+axis);
    energy.methods.append(method);s.model.quantities.append(energy);
    if(d.acceleration.model=="gradient" || d.acceleration.model=="both") {
        // D-225: this gas seed has a closed triangulated boundary, including
        // the planar caps. No wetted surface is omitted, hence no wall-line
        // correction is needed. Use the same signed density and cubic field
        // as ordinary closed volumetric bodies (MR-9).
        const auto &a=d.acceleration;
        Vec3 axis{value(a.axis.x),value(a.axis.y),value(a.axis.z)},normal{value(a.normal.x),value(a.normal.y),value(a.normal.z)};
        Vec3 centre{value(a.cm.x)/s.scales.L0,value(a.cm.y)/s.scales.L0,value(a.cm.z)/s.scales.L0};
        if(!(norm(axis)>0)||!std::isfinite(norm(axis))||!(norm(normal)>0)||!std::isfinite(norm(normal))||!std::isfinite(norm(centre)))
            s.errors.append("invalid gravity-gradient axis, normal or centre");
        else {axis=unit(axis);normal=unit(normal);}
        double mu=NAN,radius=NAN;
        for(const auto &body:orbitBodies())if(body.name==a.body){mu=body.mu;radius=body.radius;}
        if(!a.mu.isEmpty())mu=value(a.mu);if(!a.bodyRadius.isEmpty())radius=value(a.bodyRadius);
        s.omega=a.omega.isEmpty()?orbitOmega(mu,radius,value(a.altitude)):value(a.omega);
        const double density=value(fluid->density),ambient=value(d.ambient()->density);
        const double load=(density-ambient)*s.omega*s.omega*std::pow(s.scales.L0,3)/s.scales.sigma0;
        if(density<0||ambient<0||!std::isfinite(load)||!std::isfinite(s.omega)||s.omega<0)s.errors.append("invalid gravity-gradient density or orbit");
        const QVector<QPair<QString,double>> parameters{{"gg_ax",axis.x},{"gg_ay",axis.y},{"gg_az",axis.z},
            {"gg_nx",normal.x},{"gg_ny",normal.y},{"gg_nz",normal.z},{"gg_cx",centre.x},{"gg_cy",centre.y},{"gg_cz",centre.z},
            {"gg_k",a.coefficient=="published"?1.0:0.5},{"gg_t",a.tidal=="full"?1.0:0.0},{"ggbond_gas",load}};
        for(const auto &entry:parameters) {
            for(const auto &p:d.parameters)if(p.name.compare(entry.first,Qt::CaseInsensitive)==0)s.errors.append("design parameter collides with gravity-gradient control: "+p.name);
            parameter(entry.first,entry.second);
        }
        if(!s.errors.isEmpty())return s;
        Authoring::Quantity q;q.authorId=generatedId(d,"quantity/ggrad_gas");q.name="ggrad_gas";
        Authoring::QuantityMethod m;m.instance.authorId=generatedId(d,"method/ggrad_gas");m.instance.method="facet_vector_integral";m.instance.global=true;m.instance.modulus="ggbond_gas";
        const QString S="(gg_ax*(x-gg_cx)+gg_ay*(y-gg_cy)+gg_az*(z-gg_cz))",M="(gg_nx*(x-gg_cx)+gg_ny*(y-gg_cy)+gg_nz*(z-gg_cz))";
        for(const auto &pair:QVector<QPair<QString,QString>>{{"gg_ax","gg_nx"},{"gg_ay","gg_ny"},{"gg_az","gg_nz"}})
            m.instance.vectorIntegrand.append("-gg_k*"+S+"^3*"+pair.first+"+gg_t*"+M+"^3*"+pair.second+"/6");
        q.methods.append(m);s.model.quantities.append(q);
        s.model.settings.integralOrder1D="4";s.model.settings.integralOrder2D="3";
    }
    addBodyMoments(s);
    QMap<Id,Id> momentIds;
    for(auto &m:s.model.methodInstances) {
        const auto stable=generatedId(d,"method/"+m.name);momentIds[m.authorId]=stable;m.authorId=stable;
    }
    for(auto &q:s.model.quantities) {
        const auto stable=generatedId(d,"quantity/"+q.name);momentIds[q.authorId]=stable;q.authorId=stable;
        for(auto &m:q.methods)
            if(!m.inlineInstance)m.reference=momentIds.value(m.reference,m.reference);
    }
    for(auto &f:s.model.facets)
        for(auto &id:f.properties.quantities)id=momentIds.value(id,id);
    SeamProgramInputs in;in.set=l.set;in.constraints=l.constraints;
    in.tankExpression=tank.formula.left(tank.formula.lastIndexOf('=')).trimmed();
    in.tankVolume=l.tankVolume;in.tankMoment=l.tankMoment;in.startFill=fill;in.bond=bond;in.acceleration=acceleration;
    in.refinements=d.study.refinements;
    // Freeze the full annulus budget across connectivity variants. The hand
    // reference uses 4096 for W1-W4, even though their initial counts differ.
    // A sector with p boundary corners has p top and p bottom fan triangles
    // plus four for each of its p-2 inner/outer wall segments.
    in.initialFacets=0;
    for(const auto &polygon:l.seed.sectorPolygons)in.initialFacets+=6*polygon.size()-8;
    in.seedName=l.summary.name;in.seedEuler=l.summary.euler;
    in.moments=s.bodyMomentQuantities.value("1");
    in.from=value(d.sweep.from);in.to=value(d.sweep.to);in.step=value(d.sweep.step);in.pushBond=value(d.sweep.pushBond);in.maxIterations=d.sweep.maxIterations;
    in.pushSteps=d.sweep.pushSteps;
    if(in.pushSteps<1 || in.pushSteps>1000000)
        s.errors.append("Zero (vane): Push steps must be in 1..1000000");
    if(!(in.from>0&&in.from<1&&in.to>0&&in.to<1&&in.step>0) || in.pushBond<0 || in.maxIterations<=0 || in.refinements<0 || in.refinements>6)
        s.errors.append("Zero (vane): use fills strictly between 0 and 1, positive sweep step/iterations, nonnegative push Bond and 0..6 refinements");
    const double intervals=std::fabs(in.to-in.from)/in.step;
    if(!std::isfinite(intervals) || intervals>10000 || std::fabs(intervals-std::round(intervals))>1e-7)
        s.errors.append("Zero (vane): sweep endpoints must be an integral number of steps apart, at most 10000");
    for(const auto &p:d.sweep.pushes) {
        const Vec3 v{value(p.x),value(p.y),value(p.z)};
        if(!(norm(v)>0))s.errors.append("Zero (vane): push direction must be nonzero");
        in.pushes.append(unit(v));
    }
    QString why;const auto section=sectionPolygon(l.set,l.container,64,&why);
    if(!section)s.errors.append("Zero (vane): "+why);
    if(!s.errors.isEmpty())return s;
    // Conservative finite tank bounds from the exact axis and maximum radius.
    std::array<double,6> bounds;
    const auto low=l.container.c0+l.container.axis*l.container.pieces.first().sFrom;
    const auto high=l.container.c0+l.container.axis*l.container.pieces.last().sTo;
    const double lo[]={low.x,low.y,low.z},hi[]={high.x,high.y,high.z};
    const double axis[]={l.container.axis.x,l.container.axis.y,l.container.axis.z};
    for(int j=0;j<3;++j) {
        const double radial=l.container.R*std::sqrt(std::max(0.0,1-axis[j]*axis[j]));
        bounds[2*j]=std::min(lo[j],hi[j])-radial;bounds[2*j+1]=std::max(lo[j],hi[j])+radial;
    }
    in.patches.append({"1",bounds});
    for(int k=0;k<l.set.count;++k) {
        const auto pieces=l.set.profiles.isEmpty()?vaneRegion(l.set,*section):vaneDisplayRegion(l.set,*section,k);
        const auto label=l.constraints.planes[k];
        if(!in.displayConstraints.contains(label))in.displayConstraints.append(label);
        for(const auto &piece:pieces) {
            std::array<double,6> box{INFINITY,-INFINITY,INFINITY,-INFINITY,INFINITY,-INFINITY};
            for(const auto &p:piece) {
                const auto x=l.set.point+vaneDirection(l.set,k)*p.x()+l.set.axis*p.y();
                const double v[]={x.x,x.y,x.z};
                for(int j=0;j<3;++j) {box[2*j]=std::min(box[2*j],v[j]);box[2*j+1]=std::max(box[2*j+1],v[j]);}
            }
            in.patches.append({label,box});
        }
    }
    // D-222: the engine takes up to 1024 patch rows (CONVIS_MAX_PATCHES) but
    // still samples at most 16 selected constraints.
    if(in.patches.size()>1024) {
        s.errors.append("Zero (vane): clipped vane display exceeds 1024 patches; reduce copies or simplify the outline");return s;
    }
    if(in.displayConstraints.size()+1>16) {
        s.errors.append("Zero (vane): the display selects more than 16 constraints; use at most 15 distinct vane planes");return s;
    }
    s.seam.meshTarget=seamMeshTarget(in);
    // Match loadProcedureText's header binding convention: Program globals
    // assigned by procedures need an earlier assignment for typed validation.
    // These update the existing header symbols; they do not declare new ones.
    QString initializers;
    for(const auto &p:s.model.parameters)
        if(controls.contains(p.name) || s.runtimeParameters.contains(p.name))
            initializers+=p.name+" := "+p.value+";\n";
    if(!appendGeneratedProcedures(s,initializers+seamProgramText(in)+reportProcedureText(s)))return s;
    QStringList parameters;
    for(const auto &p:s.model.parameters)parameters.append(p.name);
    for(const auto &diagnostic:s.program.validate(parameters))
        if(diagnostic.severity==Authoring::Diagnostic::Error)s.errors.append("Zero (vane) Program: "+diagnostic.message);
    for(const auto &diagnostic:s.model.validate())
        if(diagnostic.severity==Authoring::Diagnostic::Error)s.errors.append("Zero (vane) model: "+diagnostic.message);
    return s;
}
bool zeroVaneDesign(const FluidDesign &d)
{
    return std::any_of(d.features.cbegin(),d.features.cend(),[](const auto &f) {
        return !f.suppressed && f.role==Role::Obstacle && f.dims.value("thickness")=="zero";
    });
}
ZeroVaneLayout zeroVaneLayout(const FluidDesign &stored)
{
    ZeroVaneLayout l;
    auto d=stored;d.units=effectiveUnits(d.units);
    auto fail=[&](const QString &why){l.errors.append("Zero (vane): "+why);};
    Evaluator evaluator(d);
    auto value=[&](const QString &text) {
        QString why;const auto v=evaluator.value(text,&why);
        if(!v)fail(why);
        return v.value_or(NAN);
    };
    const double scale=value(d.units.lengthScale);
    if(d.units.system!="dimensionless" || !(scale>0) || !std::isfinite(scale))
        fail("use dimensionless units with a positive finite length scale");
    if(d.mesh.order!="linear")fail("the seam mesh and Euler audit require linear mesh order");
    if(d.sweep.variable!="fill")fail("seed sweeps support Fill fraction only; select Fill fraction in Configure Sweep");
    const Feature *body=nullptr,*obstacle=nullptr,*tank=nullptr;
    QVector<const Feature *> obstacles;
    for(const auto &f:d.features) {
        if(f.suppressed || f.role==Role::Ghost)continue;
        if(f.role==Role::Gas && !body && f.kind==FeatureKind::Extrude && f.gasModel=="fixed_volume" && !f.profileOpen)
            body=&f;
        else if(f.role==Role::Obstacle && f.dims.value("thickness")=="zero") {
            if(!obstacle)obstacle=&f;
            obstacles.append(&f);
        }
        else if(f.role==Role::Wall && !tank && f.kind==FeatureKind::DomedTank)tank=&f;
        else fail(f.name+": use one fixed-volume Gas Extrude, one DomedTank and one Zero obstacle; suppress other physical features");
    }
    if(!body || !tank || !obstacle)fail("requires one fixed-volume Gas Extrude annulus, one DomedTank and one Zero obstacle");
    if(!l.errors.isEmpty())return l;
    l.bodyFeature=body->id;l.containerFeature=tank->id;l.obstacleFeature=obstacle->id;
    if(!body->dims.value("seed_mesh").isEmpty() || !tank->variableOffset.isEmpty())
        fail(body->name+": use the annulus profile directly and a fixed tank");
    for(const auto &angle:d.angles)
        if(angle.fluid==body->fluid && angle.wall==tank->id && value(angle.degrees)!=0)
            fail(tank->name+": Zero vanes require film-separated contact angle 0");
    if(!scopedToBody(*tank,body->id))fail("container applies_to must include the Gas Extrude");
    for(const auto *vane:obstacles)if(!scopedToBody(*vane,body->id))fail("obstacle applies_to must include the Gas Extrude");
    if(!d.sweep.body.isEmpty() && d.sweep.body!=body->id)fail("sweep body must be the active Gas Extrude");
    if(!l.errors.isEmpty())return l;
    const auto solids=bodySolids(d,&l.errors);
    const auto fields=freeBodyConstraints(d,solids,1/scale,value);
    l.errors+=fields.errors;
    if(fields.zeroPlates.size()!=obstacles.size() || fields.containers.size()!=1 || !fields.obstacles.isEmpty())
        fail("could not derive radial zero obstacles and one containing DomedTank; check placement and contact angle");
    if(!l.errors.isEmpty())return l;
    l.container=fields.containers[0];
    QString why;
    QVector<VaneSet> groups;
    for(int i=0;i<fields.zeroPlates.size();++i) {
        const auto set=radialVanes(fields.zeroPlates[i],fields.zeroAxisPoints[i],fields.zeroAxisDirections[i],fields.zeroCounts[i],&why);
        if(!set){fail(why);return l;}
        groups.append(*set);
    }
    const auto window=groups.size()==1?vaneWindow(groups.first(),l.container,&why):std::optional<VaneWindow>{};
    if(window) {l.set=groups.first();l.set.window=*window;}
    else {
        const auto set=vaneProfiles(groups,fields.zeroFeatures,l.container,&why);
        if(!set){fail(why);return l;}
        l.set=*set;
    }
    l.constraints=vaneConstraints(l.set);
    const auto moments=containmentMoments(l.container);
    if(!moments){fail(tank->name+": exact tank moments unavailable");return l;}
    l.tankVolume=moments->volume;l.tankMoment=moments->moment;
    const auto text=body->dims.value("seed_state");
    const auto state=text.isEmpty()?std::optional<SeedState>(ringState(l.set.count)):parseSeedState(text,l.set.count);
    if(!state){fail(body->name+": malformed seed_state; choose a seed explicitly");return l;}
    l.state=*state;l.summary=summarizeSeed(l.state,l.set.count);
    if(!l.summary.valid){fail(body->name+": "+l.summary.why);return l;}
    const QString variants=body->dims.value("seed_variants");
    if(!variants.isEmpty()) {
        // The pure parser is deliberately permissive; saved records must not
        // disappear silently when a single record is malformed.
        const auto lines=variants.split('\n');
        QSet<QString> names;
        for(const auto &line:lines) {
            const auto fields=line.split('|');
            const auto parsed=fields.size()==3?parseSeedState(fields[1],l.set.count):std::nullopt;
            if(fields.size()!=3 || fields[0].trimmed().isEmpty() || names.contains(fields[0].trimmed()) ||
               (fields[2]!="0"&&fields[2]!="1") || !parsed || !summarizeSeed(*parsed,l.set.count).valid)
                fail(body->name+": malformed seed_variants record");
            names.insert(fields.value(0).trimmed());
        }
    }
    if(!l.errors.isEmpty())return l;
    const Solid *solid=nullptr;
    for(const auto &s:solids)if(s.feature==body->id)solid=&s;
    if(!solid || solid->faces.size()<2 || solid->faces[0].loops.size()!=2 || solid->faces[1].loops.size()!=2) {
        fail(body->name+": sketch one closed annulus with exactly one hole");return l;
    }
    const auto &bottom=solid->faces[0],&top=solid->faces[1];
    if(norm(cross(top.surface.axis,l.set.axis))>1e-8) {
        fail(body->name+": extrusion normal must be coaxial with the vane axis");return l;
    }
    double low=dot(bottom.surface.point*(1/scale)-l.set.point,l.set.axis);
    double high=dot(top.surface.point*(1/scale)-l.set.point,l.set.axis);
    if(low>high)std::swap(low,high);
    auto flatten=[&](const Loop &loop) {
        QVector<Vec3> out;
        for(const auto &p:loop.points) {
            const auto x=p*(1/scale);
            out.append(x-l.set.axis*dot(x-l.set.point,l.set.axis));
        }
        return out;
    };
    l.seed=seamSeed(l.set,l.constraints,flatten(bottom.loops[0]),flatten(bottom.loops[1]),low,high,l.state);
    for(const auto &error:l.seed.errors)fail(error);
    if(!l.errors.isEmpty())return l;
    if(!l.set.profiles.isEmpty())for(int k=0;k<l.set.count;++k)
        if(l.summary.effectiveOpen[k] && !vaneSeedClear(l.set,k,l.seed.innerRadius[k],l.seed.outerRadius[k],low,high))
            fail(body->name+": starting seam cuts vane material; reduce the seed or change the fill");
    if(!l.errors.isEmpty())return l;
    if(l.seed.euler!=l.summary.euler || !orientedSeed(l,low,high))fail(body->name+": seed must be a closed outward manifold without degenerate triangles");
    if(!(l.seed.volume>0 && l.seed.volume<l.tankVolume))fail(body->name+": starting gas volume must be strictly inside the tank volume");
    // Validate carried tags at all vertices (including face centres) without
    // treating local preview evaluation as an engine result.
    auto carried=l.seed.vertexConstraints;
    for(auto it=l.seed.edgeConstraints.cbegin();it!=l.seed.edgeConstraints.cend();++it) {
        carried[it.key().first]+=it.value();carried[it.key().second]+=it.value();
    }
    for(int i=0;i<l.seed.mesh.triangles.size();++i)
        for(int j=0;j<3;++j)carried[l.seed.mesh.triangles[i].v[j]]+=l.seed.triangleConstraints[i];
    for(int i=0;i<l.seed.mesh.vertices.size();++i) {
        const auto p=l.seed.mesh.vertices[i].p;
        if(!std::isfinite(norm(p)) || containmentValue(l.container,p)<-1e-8) {
            fail(body->name+": seed vertex lies outside the tank");break;
        }
        const Authoring::ModelDocument coordinates;
        carried[i].removeDuplicates();
        for(const auto &tag:carried[i]) {
            const int profile=l.constraints.radial.indexOf(tag);
            if(!l.set.profiles.isEmpty() && profile>=0) {
                if(vaneOpeningValue(l.set,profile,p)<-1e-8)fail(body->name+": seed vertex violates carried constraint "+tag);
                continue;
            }
            const auto c=std::find_if(l.constraints.list.cbegin(),l.constraints.list.cend(),[&](const auto &c){return c.name==tag;});
            QString expression=c==l.constraints.list.cend()?QString():c->expression;
            const double components[]={p.x,p.y,p.z};
            const QStringList axes{"x","y","z"};
            for(int j=0;j<3;++j)
                expression.replace(QRegularExpression("\\b"+axes[j]+"\\b"),"("+shortest(components[j])+")");
            const auto residual=coordinates.advisoryValue(expression);
            if(!residual || !std::isfinite(*residual) || (c->nonnegative?*residual < -1e-8:std::fabs(*residual)>1e-8)) {
                fail(body->name+": seed vertex violates carried constraint "+tag);break;
            }
        }
    }
    l.errors.removeDuplicates();
    return l;
}
}
