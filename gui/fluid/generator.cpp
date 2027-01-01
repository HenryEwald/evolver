#include "rigidpins.h"
#include "generator.h"
#include "sweep.h"
#include "geometry.h"
#include "mesher.h"
#include "seedmesh.h"
#include "fluidshape.h"
#include "designchecks.h"
#include "prismfield.h"
#include "evaluator.h"
#include "vecmath.h"
#include "report.h"
#include "reportscales.h"
#include "paramwall.h"
#include "wallrepresentation.h"
#include "filmgen.h"
#include "constraintrole.h"
#include "freebody.h"
#include "bodymoments.h"
#include "zerovanegen.h"
#include "newtonsolve.h"
#include "orbit.h"
#include "spin.h"
#include "../authoring/programsource.h"
#include "../authoring/generatedauthorids.h"
#include "../actions.h"
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QCryptographicHash>
#include <cfenv>
#include <array>
#include <iterator>
namespace Fluid {
namespace {
QString num(double v){return QString::number(v,'g',17);}
QString name(QString s){s.replace(QRegularExpression("[^A-Za-z_0-9]"),"_");if(s.isEmpty()||s[0].isDigit())s.prepend("f_");return s;}
// Parameter names longer than 31 characters are truncated by symtable.c,
// which can merge or break names built from long fluid and wall names (D-171).
QString identifier(const QString &full) {
    if(full.size()<=31)return full;
    return full.left(20)+"_"+QString::fromLatin1(QCryptographicHash::hash(full.toUtf8(),QCryptographicHash::Sha256).toHex().left(10));
}
struct ShapeTarget {QString label,parameter;double seed=0,requested=0;};
void shapeRamps(GeneratedStudy &out,const QVector<ShapeTarget> &targets,const QStringList &fixedPins={}){
    if(targets.isEmpty())return;
    using Statement=Authoring::Statement;Authoring::ProgramVariable counter;counter.authorId=Authoring::newAuthorId();counter.name="kk";counter.role="local";
    bool needsCounter=false;QVector<Statement> prefix;
    auto assign=[&](QString expression){Statement s;s.authorId=Authoring::newAuthorId();s.kind=Statement::Kind::Assignment;s.variable=counter.authorId;s.expression=expression;return s;};
    auto target=[&](const ShapeTarget &t,QString expression){Statement s;s.authorId=Authoring::newAuthorId();s.kind=Statement::Kind::ElementAssign;s.selector.element="body";s.selector.source=Authoring::ElementSelector::Source::Index;s.selector.index=t.label;s.attribute="target";s.expression=expression;return s;};
    for(const auto &t:targets){
        if(std::abs(t.seed-t.requested)<=1e-9*std::max(std::abs(t.seed),std::abs(t.requested))){prefix<<target(t,t.parameter);continue;}
        needsCounter=true;Statement loop;loop.authorId=Authoring::newAuthorId();loop.kind=Statement::Kind::For;loop.init={assign("1")};loop.condition="kk <= 10 and breakflag == 0";loop.step={assign("kk + 1")};
        Statement evolve;evolve.authorId=Authoring::newAuthorId();evolve.kind=Statement::Kind::Action;evolve.actionId="evolve.go";evolve.arguments={{"count","5"}};
        loop.body={target(t,num(t.seed)+" + ("+t.parameter+" - "+num(t.seed)+")*kk/10"),evolve};prefix<<loop;
    }
    for(const auto &pin:fixedPins){Statement reset;reset.authorId=Authoring::newAuthorId();reset.kind=Statement::Kind::Action;reset.actionId="quantity.target";reset.arguments={{"name",pin},{"value",pin+".value"}};prefix<<reset;}
    if(needsCounter){Statement local;local.authorId=Authoring::newAuthorId();local.kind=Statement::Kind::Local;local.variable=counter.authorId;counter.owner=local.authorId;out.program.variables<<counter;prefix.prepend(local);}
    for(auto &s:out.program.statements)if(s.kind==Statement::Kind::Command&&out.program.variable(s.variable)&&out.program.variable(s.variable)->name=="fluid_solve"){
        // Restore gap_evolve before the first target ramp, including repeated solves.
        const int at=!s.body.isEmpty()&&s.body.first().internal=="gap_constant"?1:0;
        for(int k=0;k<prefix.size();++k)s.body.insert(at+k,prefix[k]);
    }
}
QString methodName(const QString &base,const QString &suffix={}) {
    const auto full=base+suffix;if(full.size()<40)return full;
    // read_method_instance() in lexinit2.c has a 40-byte name buffer, even
    // though method_instance.name is larger. Keep twins explicit (MD-10).
    const auto hash=QString::fromLatin1(QCryptographicHash::hash(full.toUtf8(),QCryptographicHash::Sha256).toHex().left(10));
    return base.left(38-suffix.size()-hash.size())+"_"+hash+suffix;
}
Scales designScales(const FluidDesign &d, double sigma, double rho, double ambient, double gravity,
                    double volume, const std::function<double(const QString &)> &value)
{
    if (d.units.system == "dimensionless")
        return {1, value(d.units.lengthScale), gravity, false};
    return Fluid::scales(sigma, rho, ambient, gravity, d.gravity.enabled, volume);
}
// tension is the liquid's emitted tension parameter: D-270 scales a direct
// dimensionless Bond number by it, so Bo keeps its meaning for any tension.
double bodyBond(const FluidDesign &d, double rho, double ambient, double gravity, const Scales &scales, double tension,
                const std::function<double(const QString &)> &value, QStringList &errors)
{
    if (d.units.system != "dimensionless" || d.gravity.bond.isEmpty())
        return d.gravity.enabled ? bond(rho - ambient, gravity, scales.L0, scales.sigma0) : 0;
    const double requested = value(d.gravity.bond);
    double reference = 0;
    for (const auto &fluid : d.fluids) {
        const double density = toSI(Quantity::Density, effectiveUnits(d.units).density, value(fluid.density));
        if (!std::isfinite(density) || density < 0) {
            errors.append("Bond reference densities must be finite and nonnegative");
            return NAN;
        }
        reference = std::max(reference, density);
    }
    if (!(reference > 0) || !std::isfinite(reference)) {
        errors.append("Bond reference density must be finite and positive");
        return NAN;
    }
    return d.gravity.enabled ? requested * ((rho - ambient) / reference) * tension : 0;
}
// D-259 Task 19 (plan 4.6): the roles of holes a Cut made in walls. A sealed
// hole is display only, so its loop is dropped and the wall's constraint
// applies across it. A pinned rim becomes a pinned ring (appended as a
// PinnedEdge solid of the tool, face rims[0] marking it), so the liquid face
// spanning the hole has its contact line on the rim curve: the circle where
// the wall plane meets the tool's cylinder, on both surfaces exactly. A bored
// rim keeps its hole; the bore face is a wall face of its own. Returns the
// number of pinned rings appended.
static int applyHoleRims(QVector<Solid> &solids, QStringList &errors)
{
    QVector<Solid> rings;
    for (auto &solid : solids) {
        if (solid.role != Role::Wall && solid.role != Role::Constraint)
            continue;
        for (auto &face : solid.faces) {
            if (face.rims.isEmpty())
                continue;
            QVector<Loop> loops;
            QVector<HoleRim> kept;
            for (int i = 0; i < face.loops.size(); ++i) {
                const HoleRim *rim = nullptr;
                for (const auto &r : face.rims)
                    if (r.loop == i)
                        rim = &r;
                if (rim && rim->role == "seal")
                    continue;
                if (rim) {
                    HoleRim r = *rim;
                    r.loop = loops.size();
                    kept << r;
                    if (r.role == "pinned") {
                        const bool circle = face.surface.type == SurfaceType::Plane && r.singleSurface && r.lateral.type == SurfaceType::Cylinder
                            && std::fabs(std::fabs(dot(unit(r.lateral.axis), unit(face.surface.axis))) - 1) < 1e-9;
                        if (!circle) {
                            errors.append("a pinned rim needs a circular hole in a planar wall face");
                        } else {
                            Face ring;
                            ring.feature = r.tool;
                            ring.surface = face.surface;
                            ring.outward = face.outward;
                            // The exact circle: the tool axis meets the plane at its centre.
                            const Vec3 n = unit(face.surface.axis), a = unit(r.lateral.axis);
                            const Vec3 centre = r.lateral.point + a * (dot(face.surface.point - r.lateral.point, n) / dot(a, n));
                            const auto basis = frame(centre, n);
                            Loop circle;
                            for (int k = 0; k < 64; ++k) {
                                const double t = 2 * M_PI * k / 64;
                                circle.points << centre + (basis.eu * std::cos(t) + basis.ev * std::sin(t)) * r.lateral.radius;
                                circle.curveKind << 1;
                            }
                            ring.loops = {circle};
                            ring.rims = {r};
                            Solid pin;
                            pin.feature = r.tool;
                            pin.role = Role::PinnedEdge;
                            pin.faces = {ring};
                            rings << pin;
                        }
                    }
                }
                loops << face.loops[i];
            }
            face.loops = loops;
            face.rims = kept;
        }
    }
    solids += rings;
    return rings.size();
}
struct Contact {
    int face;
    const Feature *wall;
    Face wallFace;
    Id constraint, guard;
    QVector<Id> boundaries, instances;
    QMap<int,QVector<Id>> corners;   // FIX-509: sharp corner of the prism -> its two planes
    QString theta, offset;
    Vec3 offsetDirection;
    PlaneFrame frame;
    RevolutionFrame revolution;
    std::optional<RevolvedProfile> profile;
    std::shared_ptr<const PrismProfile> prism;
    FieldText wet, content, gravity, runtimeGravity;
    bool curved = false;
    bool user = false;   // Constraint role: user integrands, no wetting or guard
    // FIX-048 (N2a): the wetted region bounded by fixed curves (wall corners, pinned rings)
    // has no mesh edges. Its area and first moment, in model units, complete the report.
    double fixedArea = 0;
    Vec3 fixedMoment{};
    bool fixedRegion = false;
};
QVector<QString> gravityField(const PlaneFrame &f) {
    // D-144: direction parameters belong in the integrand, not in numeric
    // coefficients fixed by the initial design evaluation.
    const Poly u=Poly::var(5,0),v=Poly::var(5,1),gx=Poly::var(5,2),gy=Poly::var(5,3),gz=Poly::var(5,4);
    auto coord=[&](double o,double eu,double ev){return Poly::constant(5,o)+u*eu+v*ev;};
    const auto gdotx=gx*coord(f.origin.x,f.eu.x,f.ev.x)+gy*coord(f.origin.y,f.eu.y,f.ev.y)+gz*coord(f.origin.z,f.eu.z,f.ev.z);
    const auto P=(gdotx*gdotx*(gx*f.n.x+gy*f.n.y+gz*f.n.z)*(-0.5)).integrate(0);
    const auto x=Poly::var(6,0),y=Poly::var(6,1),z=Poly::var(6,2);
    auto local=[&](Vec3 e){return x*e.x+y*e.y+z*e.z-Poly::constant(6,dot(e,f.origin));};
    const auto global=P.compose({local(f.eu),local(f.ev),Poly::var(6,3),Poly::var(6,4),Poly::var(6,5)});
    const QStringList names{"x","y","z","gx","gy","gz"};
    return {(global*f.ev.x).text(names),(global*f.ev.y).text(names),(global*f.ev.z).text(names)};
}
}
static QVector<QString> variablePlaneField(Density density,const PlaneFrame &f,const QString &offset,Vec3 direction,bool heightMoment=false) {
    // Preserve y.n/3 + c0.n/3 and G=g.c0 symbolically at the shifted origin.
    const int n=6;const auto u=Poly::var(n,0),v=Poly::var(n,1),delta=Poly::var(n,5);
    const Poly gx=Poly::var(n,2),gy=Poly::var(n,3),gz=Poly::var(n,4);
    auto coord=[&](double o,double eu,double ev,double dir){return Poly::constant(n,o)+u*eu+v*ev+delta*dir;};
    const auto x=coord(f.origin.x,f.eu.x,f.ev.x,direction.x),y=coord(f.origin.y,f.eu.y,f.ev.y,direction.y),z=coord(f.origin.z,f.eu.z,f.ev.z,direction.z);
    auto p=Poly::constant(n,1);
    if(density==Density::Content)p=(x*f.n.x+y*f.n.y+z*f.n.z)*(1.0/3);
    if(density==Density::Gravity){const auto ht=gx*x+gy*y+gz*z;p=ht*ht*(gx*f.n.x+gy*f.n.y+gz*f.n.z)*(-0.5);}
    if(heightMoment)p=gx*x+gy*y+gz*z;
    const auto X=Poly::var(7,0),Y=Poly::var(7,1),Z=Poly::var(7,2),D=Poly::var(7,6);
    auto local=[&](Vec3 e){return X*e.x+Y*e.y+Z*e.z-Poly::constant(7,dot(f.origin,e))-D*dot(direction,e);};
    const auto field=p.integrate(0).compose({local(f.eu),local(f.ev),Poly::var(7,3),Poly::var(7,4),Poly::var(7,5),D});
    const QStringList vars{"x","y","z","gx","gy","gz",offset};
    return {(field*f.ev.x).text(vars),(field*f.ev.y).text(vars),(field*f.ev.z).text(vars)};
}
static GeneratedStudy generateOne(const FluidDesign &d,const GenerateOptions &options,const Scales *common=nullptr,InterfaceMeshCache *cache=nullptr,const QString &suffix={},bool nested=false,
                                  const FluidDesign *complete=nullptr,const QVector<Solid> *allSolids=nullptr) {
    GeneratedStudy out;out.model=Authoring::ModelDocument::linearSoapFilm();out.program=Authoring::ProgramDocument::empty();
    out.provenance="// evolver-fluid-design "+d.id+" sha256 "+d.sha256Hex();
    Evaluator evaluator(d);out.errors=evaluator.diagnostics();
    auto value=[&](const QString &s){QString why;auto v=evaluator.value(s,&why);if(!v)out.errors.append(why);return v.value_or(NAN);};
    auto length=[&](const QString &s){QString why;auto v=evaluator.length(s,&why);if(!v)out.errors.append(why);return v.value_or(NAN);};
    QStringList geometryErrors;auto solids=bodySolids(d,&geometryErrors);out.errors+=geometryErrors;joinLiquids(d,solids);
    const int pinnedRims=applyHoleRims(solids,out.errors);   // D-259 Task 19
    const Solid *liquid=nullptr;const Feature *feature=nullptr;
    for(const auto &s:solids) {
        if(s.role==Role::Liquid||s.role==Role::Gas){if(liquid)out.errors.append("single-body generation received multiple bodies");else {liquid=&s;feature=d.feature(s.feature);}}
        if(s.role==Role::Wall||s.role==Role::Constraint){const auto f=d.feature(s.feature);
            if (!QStringList{"auto", "exact", "boundary", "levelset"}.contains(f->wallSurface))
                out.errors.append("unknown wall representation on " + f->name);
            bool separated = false;
            for (const auto &entry : d.angles)
                if (entry.wall == f->id && value(entry.degrees) == 0)
                    separated = true;
            if(f->kind==FeatureKind::Ring && !separated)out.errors.append("torus walls are not wettable");
            for (const auto &face : s.faces) {
                if (face.surface.type == SurfaceType::Freeform) {
                    out.errors.append("spline walls need the R6 wall representation");
                    break;
                }
            }
        }
    }
    if(!liquid)out.errors.append("no liquid to generate");
    if(feature&&feature->kind==FeatureKind::FluidShape&&options.closeWettedFaces)
        out.errors.append("closed wetted-face reference is not available for FluidShape meshes");
    const auto ambient=d.ambient();const auto fluid=feature?d.fluid(feature->fluid):nullptr;
    if(!ambient||!fluid)out.errors.append("liquid and ambient fluids must be defined");
    if(feature&&feature->role==Role::Gas&&feature->gasModel!="fixed_volume"&&feature->gasModel!="ideal_gas")out.errors.append("unknown gas model on "+feature->name);
    if(d.mesh.order!="linear"&&d.mesh.order!="quadratic"&&d.mesh.order!="lagrange")out.errors.append("unknown mesh element order");
    if(!out.errors.isEmpty())return out;
    const double sigma=toSI(Quantity::Tension,d.units.tension,value(fluid->tension));
    const double rho=toSI(Quantity::Density,d.units.density,value(fluid->density)),rhoA=toSI(Quantity::Density,d.units.density,value(ambient->density));
    // D-186: a direct Bond expression makes magnitude irrelevant, even if
    // its stored expression is invalid. The positive magnitude gates support.
    const double gravity=d.units.system!="dimensionless"||d.gravity.bond.isEmpty()?value(d.gravity.magnitude):std::fabs(value(d.gravity.bond));
    Vec3 g{value(d.gravity.direction.x),value(d.gravity.direction.y),value(d.gravity.direction.z)};
    if(!(sigma>0)||!(liquid->volume>0)||rho<0||rhoA<0||gravity<0||norm(g)==0||!std::isfinite(norm(g)))out.errors.append("invalid tension, density, volume or gravity");
    if(!out.errors.isEmpty())return out;
    g=unit(g);out.scales=common?*common:designScales(d,sigma,rho,rhoA,gravity,liquid->volume,value);
    if(!(out.scales.L0>0)||!std::isfinite(out.scales.L0)){out.errors.append("invalid model scales");return out;}
    const double initialBond=bodyBond(complete?*complete:d,rho,rhoA,gravity,out.scales,sigma/out.scales.sigma0,value,out.errors);
    if(!out.errors.isEmpty())return out;
    const QString fluidName=name(fluid->name)+suffix,tension=identifier("tension_"+fluidName),bondName=identifier("bond_"+fluidName);
    const bool tides=d.acceleration.model=="gradient" || d.acceleration.model=="both";
    // SE-FIT D3: steady spin is a second field with the same cubic flux as the
    // tides, so both use the same facet, wall and fixed-face terms.
    const auto spin=spinField(d);
    if(!spin.error.isEmpty()){out.errors.append(spin.error);return out;}
    const bool gradient=tides || spin.active;
    Vec3 ggAxis{},ggNormal{},ggCentre{}; double ggBond=0;
    if(tides) {
        const auto &a=d.acceleration;
        ggAxis={value(a.axis.x),value(a.axis.y),value(a.axis.z)};
        ggNormal={value(a.normal.x),value(a.normal.y),value(a.normal.z)};
        ggCentre={length(a.cm.x)/out.scales.L0,length(a.cm.y)/out.scales.L0,length(a.cm.z)/out.scales.L0};
        if(!(norm(ggAxis)>0) || !std::isfinite(norm(ggAxis)) || !(norm(ggNormal)>0) || !std::isfinite(norm(ggNormal)) ||
           !std::isfinite(ggCentre.x) || !std::isfinite(ggCentre.y) || !std::isfinite(ggCentre.z)) out.errors.append("invalid gravity-gradient axis, normal or centre");
        else { ggAxis=unit(ggAxis); ggNormal=unit(ggNormal); }
        if(!a.omega.isEmpty()) out.omega=value(a.omega);
        else {
            double mu=NAN,radius=NAN;
            for(const auto &body:orbitBodies()) if(body.name==a.body) { mu=body.mu; radius=body.radius; }
            if(!a.mu.isEmpty()) mu=value(a.mu);
            if(!a.bodyRadius.isEmpty()) radius=value(a.bodyRadius);
            out.omega=orbitOmega(mu,radius,value(a.altitude));
        }
        if(!std::isfinite(out.omega) || out.omega<0) out.errors.append("invalid gravity-gradient orbit or omega");
        ggBond=(rho-rhoA)*out.omega*out.omega*std::pow(out.scales.L0,3)/out.scales.sigma0;
        if(!std::isfinite(ggBond)) out.errors.append("non-finite gravity-gradient Bond parameter");
        if(!out.errors.isEmpty()) return out;
    }
    const auto &loadDesign=complete?*complete:d;
    const GradientField ggField{ggAxis,ggNormal,ggCentre,d.acceleration.coefficient=="published"?1.0:0.5,d.acceleration.tidal=="full"?1.0:0.0};
    struct CubicField {
        GradientField flux; QString name,bondName; double bond=0; bool spin=false;
        QString text(const QString &t) const {return spin?spinText(t):t;}
        FieldText text(FieldText t) const {for(auto &c:t.c)c=text(c);return t;}
    };
    QVector<CubicField> fields;
    if(tides)fields.append({ggField,"ggrad",identifier("ggbond_"+fluidName),ggBond,false});
    if(spin.active) {
        const double load=(rho-rhoA)*spin.omega*spin.omega*std::pow(out.scales.L0,3)/out.scales.sigma0;
        if(!std::isfinite(load)){out.errors.append("non-finite steady spin Bond parameter");return out;}
        fields.append({spinFlux(spin.axis,spin.origin*(1/out.scales.L0)),"centrifugal",identifier("spinbond_"+fluidName),load,true});
    }
    const bool loadProgram=!loadDesign.sweep.body.isEmpty()||std::any_of(loadDesign.features.cbegin(),loadDesign.features.cend(),[](const Feature &f){return !f.suppressed&&f.role==Role::Obstacle;});
    if(loadProgram) {
        double reference=0;
        for(const auto &f:loadDesign.fluids) {
            const double density=toSI(Quantity::Density,loadDesign.units.density,value(f.density));
            if(!std::isfinite(density)||density<0)out.errors.append("load ramp reference densities must be finite and nonnegative");
            reference=std::max(reference,density);
        }
        if(!(reference>0)||!std::isfinite(reference))out.errors.append("load ramp reference density must be finite and positive");
        if(!out.errors.isEmpty())return out;
        const long double base=loadDesign.units.system=="dimensionless"&&!loadDesign.gravity.bond.isEmpty()?value(loadDesign.gravity.bond)*(sigma/out.scales.sigma0):
            static_cast<long double>(reference)*gravity*out.scales.L0*out.scales.L0/out.scales.sigma0;
        out.requestedBaseBond=loadDesign.gravity.enabled?double(base):0;
        // Finite nonnegative densities cannot overflow when subtracted.
        // Subtract first to retain a small contrast between large densities.
        const double ratio=(rho-rhoA)/reference;
        if(!std::isfinite(out.requestedBaseBond)||!std::isfinite(initialBond)||!std::isfinite(ratio)) {
            out.errors.append("load ramp Bond values and density ratios must be finite");return out;
        }
        out.bodyBondLoads["1"]={bondName,ratio,initialBond};
    }
    auto parameter=[&](QString n,QString v){Authoring::Parameter p;p.authorId=Authoring::newAuthorId();p.name=n;p.value=v;out.model.parameters.append(p);};
    for(const auto &p:d.parameters)if(p.runtime){parameter(p.name,num(value(p.expression)));out.runtimeParameters.insert(p.name);}
    parameter(tension,num(sigma/out.scales.sigma0));parameter(bondName,num(initialBond));
    parameter("gx",num(g.x));parameter("gy",num(g.y));parameter("gz",num(g.z));
    if(tides) {
        parameter("gg_ax",num(ggAxis.x)); parameter("gg_ay",num(ggAxis.y)); parameter("gg_az",num(ggAxis.z));
        parameter("gg_nx",num(ggNormal.x)); parameter("gg_ny",num(ggNormal.y)); parameter("gg_nz",num(ggNormal.z));
        parameter("gg_cx",num(ggCentre.x)); parameter("gg_cy",num(ggCentre.y)); parameter("gg_cz",num(ggCentre.z));
        parameter("gg_k",d.acceleration.coefficient=="published"?"1":"0.5"); parameter("gg_t",d.acceleration.tidal=="full"?"1":"0");
        parameter(fields[0].bondName,num(ggBond));
    }
    if(spin.active) {
        const auto &f=fields.last();
        for(const auto &p:d.parameters)if(p.runtime&&p.name.startsWith("spin_",Qt::CaseInsensitive)){out.errors.append("design parameter collides with a steady spin control: "+p.name);return out;}
        parameter("spin_ux",num(f.flux.axis.x));parameter("spin_uy",num(f.flux.axis.y));parameter("spin_uz",num(f.flux.axis.z));
        parameter("spin_vx",num(f.flux.normal.x));parameter("spin_vy",num(f.flux.normal.y));parameter("spin_vz",num(f.flux.normal.z));
        parameter("spin_cx",num(f.flux.centre.x));parameter("spin_cy",num(f.flux.centre.y));parameter("spin_cz",num(f.flux.centre.z));
        parameter(f.bondName,num(f.bond));
    }
    double size=std::cbrt(liquid->volume);const double tolerance=1e-9*size;QVector<Contact> contacts;
    std::optional<double> gapConstant, gapEvolve;
    for(int fi=0;fi<liquid->faces.size();++fi) {
        const auto &face=liquid->faces[fi];
        for(const auto &wall:solids)if(wall.role==Role::Wall||wall.role==Role::Constraint)for(const auto &wf:wall.faces) {
            if(wall.role==Role::Constraint&&!constraintApplies(*d.feature(wall.feature),feature->id))continue;
            QString thetaExpr="90";
            for(const auto &a:d.angles)if(a.fluid==fluid->id&&a.wall==wall.feature)thetaExpr=a.degrees;
            if(!wf.boreOf.isEmpty())if(const auto tool=d.feature(wf.feature))thetaExpr=tool->dims.value("bore_angle","90");   // D-259 Task 19: a bore face
            const bool user=wall.role==Role::Constraint;
            QString runtimeTheta;
            if(!user)for(const auto &p:d.parameters)if(p.runtime&&thetaExpr.trimmed().compare(p.name,Qt::CaseInsensitive)==0){runtimeTheta=p.name;break;}
            const double theta=user?90:value(runtimeTheta.isEmpty()?thetaExpr:runtimeTheta);
            if (!user && theta == 0)
                continue;
            if(face.surface.type!=wf.surface.type)continue;
            // R4: spline faces are sampled patches; walls of revolution made
            // from splines get an exact representation in R6.
            if(face.surface.type==SurfaceType::Freeform)continue;
            const bool prism=face.surface.type==SurfaceType::Prism;
            const bool curved=face.surface.type!=SurfaceType::Plane;
            const bool profiled=face.surface.type==SurfaceType::Revolved||face.surface.type==SurfaceType::Torus;   // FIX-012: wetted through the face profile
            if(prism) {
                if(!face.surface.prism||!wf.surface.prism||face.surface.prism->host!=wall.feature||
                   wf.surface.prism->host!=wall.feature||face.outwardAway==wf.outwardAway)continue;
            } else if(!curved) {
                if(dot(face.outward,wf.outward)>-1+1e-9||std::fabs(dot(face.surface.point-wf.surface.point,wf.outward))>tolerance)continue;
                bool contained=true;for(const auto &loop:face.loops)for(auto p:loop.points)contained&=insideFace(p,wf,tolerance);
                // D-259 Task 19: a liquid face spanning a hole does not wet the wall around it.
                if(!wf.rims.isEmpty()&&!face.loops.isEmpty()){Vec3 c{};for(auto p:face.loops[0].points)c=c+p;contained&=insideFace(c*(1.0/face.loops[0].points.size()),wf,tolerance);}
                if(!contained)continue;
            } else {
                if(face.outwardAway==wf.outwardAway||std::fabs(face.surface.radius-wf.surface.radius)>tolerance)continue;
                auto delta=face.surface.point-wf.surface.point;
                // FIX-012: a torus (an arc off the axis, such as a vessel
                // knuckle) is wetted through its profile, as a Level-set wall.
                if(face.surface.type==SurfaceType::Torus&&(norm(delta)>tolerance||std::fabs(face.surface.minor-wf.surface.minor)>tolerance))continue;
                if(face.surface.type==SurfaceType::Torus&&d.feature(wall.feature)->wallSurface=="exact"){out.errors.append("torus walls need the Level-set representation: "+d.feature(wall.feature)->name);continue;}
                if(face.surface.type==SurfaceType::Sphere) {
                    if(norm(delta)>tolerance)continue;
                    if(gradient&&d.feature(wall.feature)->kind==FeatureKind::DomedTank) {
                        Vec3 mean{};for(const auto &loop:face.loops)for(auto p:loop.points)mean=mean+unit(p-face.surface.point);
                        const auto pole=norm(mean)>1e-6?unit(mean):face.surface.axis;
                        if(dot(pole,wf.surface.axis)<-tolerance)continue;
                    }
                }
                else {if(std::fabs(dot(face.surface.axis,wf.surface.axis))<1-1e-9||norm(delta-wf.surface.axis*dot(delta,wf.surface.axis))>tolerance||std::fabs(face.surface.k-wf.surface.k)>1e-9)continue;}
                // A shifted cylinder initial mesh is a free sheared surface,
                // not an exact cylinder merely because its radii match.
                bool exact=true;for(const auto &loop:face.loops)for(auto p:loop.points)exact&=onFaceSurface(p,wf,tolerance);
                if(!exact)continue;
                if(face.surface.type==SurfaceType::Cone&&
                   (dot(face.surface.axis,wf.surface.axis)<1-1e-9||norm(face.surface.point+face.surface.axis*face.surface.s0-wf.surface.point-wf.surface.axis*wf.surface.s0)>tolerance))continue;
            }
            if(std::any_of(contacts.cbegin(),contacts.cend(),[&](const Contact &c){return c.face==fi;})){out.errors.append("ambiguous coincident walls on face "+QString::number(fi));continue;}
            const auto wallFeature=d.feature(wall.feature);
            if(!user&&!(theta>0&&theta<180)){
                out.errors.append("contact angle must be 0 (film-separated) or strictly between 0 and 180 degrees");
                continue;
            }
            if(!user&&(theta<10||theta>170))out.warnings.append(thetaExtremeMessage(wallFeature->name));
            Contact c;
            c.face=fi;
            c.wall=wallFeature;
            c.wallFace=wf;
            if(prism)c.prism=face.surface.prism->closeCircularRim ? face.surface.prism : wf.surface.prism;
            c.user=user;
            if(!user) {
                if(!runtimeTheta.isEmpty())c.theta=runtimeTheta;
                else {
                    c.theta=identifier("theta_"+fluidName+"_"+name(wallFeature->name));
                    if(std::any_of(contacts.cbegin(),contacts.cend(),[&](const Contact &other){return other.theta==c.theta;}))
                        c.theta+="_"+QString::number(wf.index);
                    parameter(c.theta,num(theta));
                }
            }
            c.frame=frame((common&&!curved?wf.surface.point:face.surface.point)*(1/out.scales.L0),face.outward);c.curved=curved;
            if(gradient&&!curved&&!user&&wallFeature->kind==FeatureKind::BoxTank&&!wall.faces.isEmpty()) {
                // D-218: put the primitive on the moving top contact line.
                // A horizontal-u gauge puts it on vertical shared corners,
                // whose initial constants cannot follow a changing height.
                const auto axis=unit(wall.faces[0].outward);
                if(std::abs(dot(axis,c.frame.n))<1e-9) {
                    c.frame.eu=axis;c.frame.ev=cross(c.frame.n,axis);
                }
            }
            if(curved&&!c.prism) {
                auto basis=frame(c.frame.origin,face.surface.axis);
                c.revolution={c.frame.origin,basis.n,basis.eu,basis.ev,face.surface.type,face.surface.radius/out.scales.L0,face.surface.k,face.surface.s0/out.scales.L0,!face.outwardAway};
                if(face.surface.type==SurfaceType::Sphere) {
                    Vec3 mean{};for(const auto &loop:face.loops)for(auto p:loop.points)mean=mean+unit(p-face.surface.point);
                    bool hemisphere=gradient&&face.loops.size()==1;
                    for(const auto &loop:face.loops)for(auto p:loop.points)
                        hemisphere&=std::abs(dot(p-face.surface.point,face.surface.axis))<=tolerance;
                    if(hemisphere) {
                        // The equator's zero mean cannot select a tangent
                        // chart. Use the cap axis with a regular pole gauge.
                        const auto capBasis=frame(c.revolution.c0,face.surface.axis);
                        c.revolution.a=capBasis.n;c.revolution.e1=capBasis.eu;c.revolution.e2=capBasis.ev;
                        c.revolution.capPoleGauge=true;
                    } else {
                        mean=unit(mean);bool wide=norm(mean)<1e-6;
                        for(const auto &loop:face.loops)for(auto p:loop.points)wide|=dot(unit(p-face.surface.point),mean)<=0;
                        if(wide||face.loops.isEmpty()){out.errors.append("wetted cap on sphere "+wallFeature->name+" is wider than a hemisphere");continue;}
                        c.revolution=chooseSphereAxis(c.revolution,mean);
                    }
                }
                if (profiled || wallFeature->wallSurface == "boundary" || wallFeature->wallSurface == "levelset") {
                    c.profile = wallProfile(wf, 1 / out.scales.L0, &out.errors);
                    // The profile's s/rho belong to the wall's origin and directed
                    // axis, even when the coincident liquid uses another frame.
                    const auto wallBasis = frame(wf.surface.point * (1 / out.scales.L0), wf.surface.axis);
                    c.revolution = {wallBasis.origin, wallBasis.n, wallBasis.eu, wallBasis.ev, wf.surface.type,
                        wf.surface.radius / out.scales.L0, wf.surface.k, wf.surface.s0 / out.scales.L0, !face.outwardAway};
                    if (face.surface.type == SurfaceType::Torus) {
                        // A Revolved face's outwardAway is the sign of the
                        // radial part of its outward normal; a torus's is
                        // about its tube centre, so take the radial part here.
                        c.revolution.type = SurfaceType::Revolved;
                        double radial = 0;
                        for (const auto &loop : face.loops)
                            for (auto p : loop.points) {
                                const auto y = p - face.surface.point;
                                const auto away = unit(y - face.surface.axis * dot(y, face.surface.axis));
                                radial += dot(unit(p - face.surface.point - away * face.surface.radius), away) * (face.outwardAway ? 1 : -1);
                            }
                        c.revolution.liquidOutside = radial < 0;
                    }
                }
            }
            QString representation = curved ? wallFeature->wallSurface : QString("exact");
            if(c.prism)representation="levelset";
            if (representation == "auto")
                representation = profiled ? "levelset" : "exact";
            if (profiled && representation == "exact") {
                out.errors.append("Exact wall representation requires an analytic wall: " + wallFeature->name);
                continue;
            }
            if(c.prism&&!wallFeature->variableOffset.isEmpty()) {
                out.errors.append("variable wall offset is not available for prism contacts: "+wallFeature->name);continue;
            }
            if (!wallFeature->variableOffset.isEmpty() && (profiled || representation == "boundary")) {
                out.errors.append("Variable wall offset requires an analytic constraint wall: " + wallFeature->name);
                continue;
            }
            if (c.profile && !c.profile->monotoneInS()) {
                if (representation == "levelset") {
                    out.errors.append("Level-set wall profile is not single-valued in s: " + wallFeature->name);
                    continue;
                }
                out.warnings.append("No wall guard: the profile is not single-valued in s on " + wallFeature->name);
            }
            auto wallField = [&](Density density, bool runtime = false, const GradientField &ggField = {}) {
                if (!out.errors.isEmpty())
                    return FieldText{};
                if(c.prism)return prismField(density,*c.prism,1/out.scales.L0,g,runtime,ggField);
                if (profiled && c.profile)
                    return splineRevolutionField(density, *c.profile, c.revolution, g, runtime, &out.errors, ggField).value_or(FieldText{});
                return curved ? revolutionField(density, c.revolution, g, runtime, {}, {}, ggField) : planeField(density, c.frame, g);
            };
            if (user && !wallFeature->variableOffset.isEmpty()) {
                out.errors.append("Variable wall offset applies to Wall features only: " + wallFeature->name);
                continue;
            }
            if (!user) {
                c.wet = wallField(Density::Wetting);
                c.content = wallField(Density::Content);
                c.gravity = wallField(Density::Gravity);
                c.runtimeGravity = wallField(Density::Gravity, true);
            }
            if (!out.errors.isEmpty())
                continue;
            Authoring::Constraint contact;contact.authorId=Authoring::newAuthorId();contact.sourceLabel=QString::number(2*contacts.size()+1);
            contact.formula=num(wf.outward.x)+"*x+"+num(wf.outward.y)+"*y+"+num(wf.outward.z)+"*z="+num(dot(wf.outward,c.frame.origin));
            contact.convex=wallFeature->convex;
            if(c.prism) {
                contact.formula=prismFormula(*c.prism,1/out.scales.L0)+"=0";
                const double report=value(wallFeature->dims.value("gap_constant","1"));
                const double evolve=value(wallFeature->dims.value("gap_evolve",wallFeature->dims.value("gap_constant","1")));
                if(!std::isfinite(report)||!std::isfinite(evolve)||report<0||evolve<0) {
                    out.errors.append("gap constants must be finite and nonnegative on "+wallFeature->name);continue;
                }
                // FIX-509: an edge leaves no gap to a flat wall, and at a sharp corner the gap energy takes
                // the slope of one wall for the edges on both, which pulls the corner vertex away.
                contact.convex=false;
                if(!prismFlatWalls(*c.prism)) {
                    // GAP_CONSTANT is global in the engine, including multi-host designs.
                    if(gapConstant&&(*gapConstant!=report||*gapEvolve!=evolve)) {
                        out.errors.append("prism contacts must share gap_constant and gap_evolve");continue;
                    }
                    gapConstant=report;gapEvolve=evolve;contact.convex=report!=0;
                    if(report!=0)out.model.settings.physicalSettings["gap_constant"]=num(evolve);
                }
            } else if(curved && !profiled) {
                const auto &r=c.revolution;const Poly x=Poly::var(3,0)-Poly::constant(3,r.c0.x),y=Poly::var(3,1)-Poly::constant(3,r.c0.y),z=Poly::var(3,2)-Poly::constant(3,r.c0.z);
                auto lhs=x*x+y*y+z*z;
                if(r.type!=SurfaceType::Sphere){auto axial=x*r.a.x+y*r.a.y+z*r.a.z;lhs=lhs-axial*axial;if(r.type==SurfaceType::Cone){auto q=axial-Poly::constant(3,r.s0);lhs=lhs-q*q*(r.k*r.k);}}
                contact.formula=lhs.text({"x","y","z"})+"="+num(r.type==SurfaceType::Cone?0:r.R*r.R);
                // A CONVEX curved wall evolves with gap constant 4, which keeps
                // contact-line vertices spread on a coarse seed mesh, and reports
                // with 1, the best gap-area approximation (doc/energies.htm).
                if(contact.convex) {
                    // Gap constants are in units of the liquid's tension (D-270).
                    const double report=value(wallFeature->dims.value("gap_constant","1"))*sigma/out.scales.sigma0;
                    const double evolve=value(wallFeature->dims.value("gap_evolve","4"))*sigma/out.scales.sigma0;
                    if(!std::isfinite(report)||!std::isfinite(evolve)||report<0||evolve<0) {
                        out.errors.append("gap constants must be finite and nonnegative on "+wallFeature->name);continue;
                    }
                    if(gapConstant&&(*gapConstant!=report||*gapEvolve!=evolve)) {
                        out.errors.append("convex contacts must share gap_constant and gap_evolve");continue;
                    }
                    gapConstant=report;gapEvolve=evolve;contact.convex=report!=0;
                    if(report!=0)out.model.settings.physicalSettings["gap_constant"]=num(evolve);
                }
            }
            if (!c.prism && (representation == "levelset" || representation == "boundary")) {
                if (!c.profile)
                    continue;
                if (c.profile->monotoneInS()) {
                    const QString radius = profileRadiusText(*c.profile, axialText(c.revolution), &out.errors);
                    contact.formula = radialText(c.revolution) + "-(" + radius + ")=0";
                } else if (representation == "levelset") {
                    out.errors.append("Level-set wall profile is not single-valued in s: " + wallFeature->name);
                    continue;
                }
            }
            const auto userEnergy = user ? constraintIntegrand(*wallFeature, "e", &out.errors) : QVector<QString>{};
            const auto userContent = user ? constraintIntegrand(*wallFeature, "c", &out.errors) : QVector<QString>{};
            if (user && !options.closeWettedFaces) {
                contact.integrands.energy = userEnergy;
                contact.integrands.content = userContent;
            } else if (!options.closeWettedFaces) {
                for (int j = 0; j < 3; ++j)
                    contact.integrands.content.append("-(" + c.content.c[j] + ")");
            }
            QVector<FieldText> boundaryGradient;
            if (!user && representation == "boundary" && !options.closeWettedFaces)
                for (const auto &f : fields)
                    boundaryGradient.append(f.text(wallField(Density::GravityGradient, true, f.flux)));
            if (representation == "boundary") {
                const auto coordinates = profileParameterText(*c.profile, "p1");
                const auto &r = c.revolution;
                const double origin[] = {r.c0.x, r.c0.y, r.c0.z};
                const double axis[] = {r.a.x, r.a.y, r.a.z};
                const double first[] = {r.e1.x, r.e1.y, r.e1.z};
                const double second[] = {r.e2.x, r.e2.y, r.e2.z};
                for (int chart = 0; chart < 2; ++chart) {
                    Authoring::Boundary boundary;
                    boundary.authorId = Authoring::newAuthorId();
                    boundary.sourceLabel = QString::number(out.model.boundaries.size() + 1);
                    boundary.parameterCount = 2;
                    boundary.convex = wallFeature->convex;
                    for (int j = 0; j < 3; ++j) {
                        boundary.components.append(num(origin[j]) + "+" + num(axis[j]) + "*(" + coordinates.first
                            + ")+(" + coordinates.second + ")*(" + num(first[j]) + "*cos(p2)+" + num(second[j]) + "*sin(p2))");
                        if (user && !options.closeWettedFaces) {
                            // Boundary content uses the inverse edge orientation (Task50).
                            if (!userContent.isEmpty())
                                boundary.integrands.content.append("-(" + userContent[j] + ")");
                            if (!userEnergy.isEmpty())
                                boundary.integrands.energy.append(userEnergy[j]);
                        } else if (!options.closeWettedFaces) {
                            // Boundary content uses the inverse edge orientation (Task50).
                            boundary.integrands.content.append(c.content.c[j]);
                            boundary.integrands.energy.append("(-" + tension + "*cos(" + c.theta + "*pi/180))*("
                                + c.wet.c[j] + ")+" + bondName + "*(" + c.runtimeGravity.c[j] + ")");
                            for (int k = 0; k < fields.size(); ++k)
                                boundary.integrands.energy.last() += "+" + fields[k].bondName + "*(" + boundaryGradient[k].c[j] + ")";
                        }
                    }
                    c.boundaries.append(boundary.authorId);
                    out.model.boundaries.append(boundary);
                }
            } else {
                c.constraint = contact.authorId;
                out.model.constraints.append(contact);
            }
            // A Constraint is the plain surface: no half-space guard (RD-13).
            if (!user && (!c.profile || c.profile->monotoneInS())) {
                Authoring::Constraint guard = contact;
                guard.authorId = Authoring::newAuthorId();
                guard.sourceLabel = QString::number(2 * contacts.size() + 2);
                guard.nonnegative = c.prism || !curved || c.revolution.liquidOutside;
                guard.nonpositive = !c.prism && curved && !c.revolution.liquidOutside;
                if(gradient&&wallFeature->kind==FeatureKind::DomedTank&&wallFeature->variableOffset.isEmpty()&&wall.faces.size()>=3) {
                    // A dome's infinite sphere would clip the cylindrical
                    // interior. Reuse the tank's piecewise containment field.
                    const auto centre=(wall.faces[0].surface.point+wall.faces[2].surface.point)*(0.5/out.scales.L0);
                    guard.formula=containmentFormula(domedTank(centre,wall.faces[1].surface.axis,
                        length(wallFeature->dims.value("radius"))/out.scales.L0,length(wallFeature->dims.value("length"))/out.scales.L0,
                        value(wallFeature->dims.value("low_aspect")),value(wallFeature->dims.value("high_aspect"))));
                    guard.nonnegative=true;guard.nonpositive=false;
                }
                guard.convex = false;
                guard.integrands = {};
                c.guard = guard.authorId;
                out.model.constraints.append(guard);
            } else if (!user) {
                out.warnings.append("No wall guard: the profile is not single-valued in s on " + wallFeature->name);
            }
            if (!c.constraint.isEmpty())
                out.wallConstraintName[wall.feature + "/" + QString::number(wf.index)] = contact.sourceLabel;
            contacts.append(c);
        }
    }
    const FluidDesign &original = complete ? *complete : d;
    QSet<Id> wettedWalls;
    for (const auto &contact : contacts)
        wettedWalls.insert(contact.wall->id);
    const auto freeFields = attachFreeBodyConstraints(out, original, allSolids ? *allSolids : solids, *liquid, wettedWalls, value);
    // D-259: a wall the liquid neither touches nor is contained by is left out
    // of the model. Say so, so a converted CAD part is not silently ignored.
    if (!nested)
        for (const auto &s : solids) {
            if ((s.role != Role::Wall && s.role != Role::Constraint) || wettedWalls.contains(s.feature) || out.containerFeatures.contains(s.feature)
                || std::any_of(out.containers.cbegin(), out.containers.cend(), [&](const Containment &c) { return std::any_of(c.planes.cbegin(), c.planes.cend(), [&](const ContainPlane &p) { return p.feature == s.feature; }); }))
                continue;
            const auto f = d.feature(s.feature);
            if (!f || (s.role == Role::Constraint && !constraintApplies(*f, feature->id)) || f->dims.value("symmetry_plane") == "true"
                || (feature->kind == FeatureKind::FluidShape && feature->dims.value("host") == f->id))
                continue;
            if (isTube(*f))
                continue;   // FIX-481: decided on the mesh, below
            const QString warning = "the liquid " + feature->name + " does not touch " + f->name + ", so " + f->name + " is not in the generated model";
            if (!out.warnings.contains(warning))
                out.warnings.append(warning);
        }
    // A contact constraint supplies support through adhesion, including the
    // pendant G<0 mound gate; an isolated liquid has no such support.
    if(!nested&&d.gravity.enabled&&gravity>0&&contacts.isEmpty()&&out.containers.isEmpty()&&std::none_of(solids.cbegin(),solids.cend(),[](const Solid &s){return s.role==Role::PinnedEdge;}))out.errors.append(noSupportMessage(feature->name));
    for(const auto &c:contacts)for(const auto &wall:solids)if(wall.role==Role::Wall||wall.role==Role::Constraint)for(const auto &wf:wall.faces) {
        if(c.prism&&wall.feature==c.prism->host)continue;
        if(wall.feature==c.wall->id&&wf.index==c.wallFace.index)continue;
        // geometry.cpp emits five inner faces, five outer faces, then rim
        // patches. The reversed inner loops make those patches span bottom
        // and top; use the actual inner-wall top for the rim guard instead.
        if(gradient && c.wall->kind==FeatureKind::BoxTank && wall.feature==c.wall->id && wf.index>=10) {
            if(wf.index==10) {
                const auto axis=wall.faces[0].outward;double top=-INFINITY;
                for(int i=0;i<5;++i)for(const auto &loop:wall.faces[i].loops)for(auto p:loop.points)top=qMax(top,dot(axis,p));
                bool rim=false;for(const auto &loop:liquid->faces[c.face].loops)for(auto p:loop.points)rim|=dot(axis,p)>=top-tolerance;
                if(rim)out.errors.append("contact line on "+c.wall->name+" meets the tank rim");
            }
            continue;
        }
        // A BoxTank's matched interior planes form a single container.
        // Their shared contact vertex is constrained to both planes; rims
        // and unmatched corners still take the refusal below (D-217).
        if(gradient && c.wall->kind==FeatureKind::BoxTank && c.wallFace.index<5 && wf.index<5 && wall.feature==c.wall->id &&
           std::any_of(contacts.cbegin(),contacts.cend(),[&](const Contact &other){return !other.user&&!other.curved&&other.wall->id==wall.feature&&other.wallFace.index==wf.index;}))continue;
        // Fully wetted neighbours have fixed corner curves, not a moving
        // contact line. Only inspect vertices belonging to a free face.
        bool corner=false;
        for(const auto &loop:liquid->faces[c.face].loops)for(auto p:loop.points)
            if(onFaceSurface(p,wf,tolerance)&&(wf.surface.type!=SurfaceType::Plane||insideFace(p,wf,tolerance))) {
                if(gradient&&c.wall->kind==FeatureKind::DomedTank&&wall.feature==c.wall->id&&c.wallFace.index<3&&wf.index<3) {
                    auto normalAt=[&](const Face &f) {
                        auto y=p-f.surface.point;
                        if(f.surface.type==SurfaceType::Cylinder)y=y-f.surface.axis*dot(y,f.surface.axis);
                        return unit(y)*(f.outwardAway?1:-1);
                    };
                    if((wf.surface.type==SurfaceType::Sphere||wf.surface.type==SurfaceType::Cylinder)&&
                       (c.wallFace.surface.type==SurfaceType::Sphere||c.wallFace.surface.type==SurfaceType::Cylinder)&&
                       dot(normalAt(wf),normalAt(c.wallFace))>1-1e-9)continue;
                }
                for(int fi=0;fi<liquid->faces.size();++fi)if(std::none_of(contacts.cbegin(),contacts.cend(),[&](const Contact &other){return other.face==fi;}))
                    for(const auto &freeLoop:liquid->faces[fi].loops)for(auto q:freeLoop.points)if(norm(p-q)<=tolerance)corner=true;
            }
        if(corner)out.errors.append("contact line on "+c.wall->name+" meets the corner with "+d.feature(wall.feature)->name);
    }
    if(!nested)for(const auto &solid:solids)if(solid.role==Role::Constraint) {
        const auto constraint=d.feature(solid.feature);
        const bool met=std::any_of(contacts.cbegin(),contacts.cend(),[&](const Contact &c){return c.wall->id==constraint->id;});
        if(constraintApplies(*constraint,feature->id)&&!met)
            out.warnings.append("Constraint "+constraint->name+" meets no face of "+feature->name);
    }
    if(!out.errors.isEmpty())return out;
    QMap<QString,Id> offsetOwners;
    for(auto &c:contacts)if(!c.wall->variableOffset.isEmpty()) {
        c.offset="delta_"+name(c.wall->name);c.offsetDirection=c.curved?c.wallFace.surface.axis:c.frame.n;
        if(offsetOwners.contains(c.offset)&&offsetOwners[c.offset]!=c.wall->id){out.errors.append("variable wall offset parameter collision: "+c.offset+"; use distinct wall names");continue;}
        for(const auto &previous:contacts)if(previous.wall->id==c.wall->id&&!previous.offset.isEmpty()){c.offsetDirection=previous.offsetDirection;break;}
        bool exists=false;for(const auto &p:out.model.parameters)exists|=p.name==c.offset;
        if(exists&&!offsetOwners.contains(c.offset)){out.errors.append("runtime parameter collides with generated wall offset: "+c.offset);continue;}
        if(!exists)parameter(c.offset,"0");
        offsetOwners[c.offset]=c.wall->id;
        auto shifted=[&](QString text){const QStringList axes{"x","y","z"};const double direction[]={c.offsetDirection.x,c.offsetDirection.y,c.offsetDirection.z};for(int j=0;j<3;++j)text.replace(QRegularExpression("\\b"+axes[j]+"\\b"),"("+axes[j]+"-("+num(direction[j])+")*"+c.offset+")");return text;};
        for(auto &constraint:out.model.constraints)if(constraint.authorId==c.constraint||constraint.authorId==c.guard) {
            constraint.formula=shifted(constraint.formula);
            if(!options.closeWettedFaces&&constraint.authorId==c.constraint){constraint.integrands.content.clear();const auto field=c.curved?revolutionField(Density::Content,c.revolution,g,false,c.offset,c.offsetDirection):FieldText{};const auto components=c.curved?QVector<QString>{field.c[0],field.c[1],field.c[2]}:variablePlaneField(Density::Content,c.frame,c.offset,c.offsetDirection);for(const auto &component:components)constraint.integrands.content.append("-("+component+")");}
        }
    }
    if(!out.errors.isEmpty())return out;
    struct Pin {int face;PlaneFrame frame;double radius;Id boundary;QVector<Vec3> points;QVector<Id> segments;};QVector<Pin> pins;
    auto gradientWall = [&](const Contact &c, bool runtime, const GradientField &ggField) {
        if(c.prism)return prismField(Density::GravityGradient,*c.prism,1/out.scales.L0,g,runtime,ggField);
        if(!c.curved)return planeField(Density::GravityGradient,c.frame,g,ggField,runtime,c.offset,c.offsetDirection);
        if(c.revolution.type==SurfaceType::Revolved && c.profile)
            return splineRevolutionField(Density::GravityGradient,*c.profile,c.revolution,g,runtime,&out.errors,ggField).value_or(FieldText{});
        return revolutionField(Density::GravityGradient,c.revolution,g,runtime,c.offset,c.offsetDirection,ggField);
    };
    double volconst=0;
    if(!options.closeWettedFaces)for(auto &c:contacts) {
        if(c.prism)continue; // CC-4 fields need no reference-face constants.
        const auto &face=liquid->faces[c.face];
        const auto content = c.content;
        const auto wet = c.wet;
        const auto grav = c.gravity;
        // FIX-012: a revolved face's one loop is its patch boundary, which runs
        // counterclockwise in (u, v); it is positive about the outward normal
        // when du x dv is. The tank charts below are two rings instead.
        int patchSign=0;
        if(face.patch&&face.loops.size()==1&&face.loops[0].points.size()==2*(face.patchCols+face.patchRows)&&norm(face.loops[0].points[0]-face.patch(0,0))<=tolerance)
            for(double u:{0.5,0.25,0.75}) {
                const double h=1e-4;
                const Vec3 n=cross(face.patch(u+h,0)-face.patch(u-h,0),face.patch(u,h)-face.patch(u,0));
                if(norm(n)>1e-30){patchSign=dot(n,face.outward)>0?1:-1;break;}
            }
        double theta=90;for(const auto &p:out.model.parameters)if(p.name==c.theta)theta=p.value.toDouble();
        for(int li=0;li<face.loops.size();++li){const auto &loop=face.loops[li];
            Vec3 centre{};for(auto p:loop.points)centre=centre+p;centre=centre*(1.0/loop.points.size());
            for(int j=0;j<loop.points.size();++j){const auto a=loop.points[j],b=loop.points[(j+1)%loop.points.size()];
                bool corner=false;
                bool userCorner=false;
                for(const auto &other:contacts)if(other.face!=c.face) {
                    const auto &neighbour=liquid->faces[other.face];
                    if(onFaceSurface(a,neighbour,tolerance)&&onFaceSurface(b,neighbour,tolerance)) {
                        corner=true;
                        userCorner|=c.user||other.user;
                    }
                }
                if(!corner)continue;
                if(userCorner) {
                    const auto message="a Constraint contact line shares an edge with another contact on "+c.wall->name;
                    if(!out.errors.contains(message))
                        out.errors.append(message);
                    continue;
                }
                const bool arc=loop.curveKind.value(j)==1;
                const auto ca=centre*(1/out.scales.L0),aa=a*(1/out.scales.L0),bb=b*(1/out.scales.L0);
                const auto u=aa-ca,v=bb-ca,n=unit(cross(u,v));const double angle=std::atan2(norm(cross(u,v)),dot(u,v));
                // The cylinder chart's outward boundary is +phi at the
                // bottom and -phi at the top. Plane loops already carry it.
                const double sign=patchSign?patchSign:c.curved?(li==0?1:-1)*(face.outwardAway?1:-1):1;
                // A patch boundary edge is integrated along the patch curve
                // (a seam circle or a profile piece), not along its chord.
                QPointF from,to;
                if(patchSign) {
                    const int C=face.patchCols,R=face.patchRows;
                    if(j<C){from={double(j)/C,0};to={double(j+1)/C,0};}
                    else if(j<C+R){const int k=j-C;from={1,double(k)/R};to={1,double(k+1)/R};}
                    else if(j<2*C+R){const int k=j-C-R;from={double(C-k)/C,1};to={double(C-k-1)/C,1};}
                    else {const int k=j-2*C-R;from={0,double(R-k)/R};to={0,double(R-k-1)/R};}
                }
                auto integral=[&](const FieldText &f){
                    static const double x[]={0.09501250983763744,0.2816035507792589,0.4580167776572274,0.6178762444026438,0.755404408355003,0.8656312023878318,0.9445750230732326,0.9894009349916499};
                    static const double w[]={0.1894506104550685,0.1826034150449236,0.1691565193950025,0.1495959888165767,0.1246289712555339,0.09515851168249278,0.06225352393864789,0.02715245941175409};
                    double sum=0;for(int k=0;k<8;++k)for(int side:{-1,1}){const double t=(1+side*x[k])/2;
                        auto p=arc?ca+u*std::cos(angle*t)+cross(n,u)*std::sin(angle*t):aa+(bb-aa)*t;
                        auto dp=arc?(u*(-std::sin(angle*t))+cross(n,u)*std::cos(angle*t))*angle:bb-aa;
                        if(patchSign) {
                            const QPointF uv=from+(to-from)*t,step=(to-from)*1e-6;
                            p=face.patch(uv.x(),uv.y())*(1/out.scales.L0);
                            dp=(face.patch(uv.x()+step.x(),uv.y()+step.y())-face.patch(uv.x()-step.x(),uv.y()-step.y()))*(1/(2e-6*out.scales.L0));
                        }
                        const QVector<double> at{p.x,p.y,p.z};const auto value=f.evaluate?f.evaluate(p):Vec3{f.p[0].evaluate(at),f.p[1].evaluate(at),f.p[2].evaluate(at)};
                        sum+=w[k]*dot(value,dp)/2;
                    }return sign*sum;
                };
                volconst+=integral(content);out.gravityConstants[bondName]+=integral(grav);
                for(const auto &f:fields) {
                    const double fixed=integral(gradientWall(c,false,f.flux));
                    out.gradientConstants[f.bondName]+=fixed;out.energyConstant+=fixed*f.bond;
                }
                out.energyConstant+=-(sigma/out.scales.sigma0)*std::cos(theta*M_PI/180)*integral(wet);
                // FIX-048: the same fixed-curve integral of the wetted-area field completes the
                // wetted area, as it completes the wetting energy above. On a plane the first
                // moment uses the same antiderivative in u along ev as the wetting field.
                c.fixedRegion=true;c.fixedArea+=integral(wet);
                if(!c.curved) {
                    const auto &fr=c.frame;
                    auto moment=[&](int i){FieldText f;f.evaluate=[fr,i](const Vec3 &p){const Vec3 r=p-fr.origin;const double u=dot(r,fr.eu),v=dot(r,fr.ev);
                        const double o[]={fr.origin.x,fr.origin.y,fr.origin.z},eu[]={fr.eu.x,fr.eu.y,fr.eu.z},ev[]={fr.ev.x,fr.ev.y,fr.ev.z};
                        return fr.ev*(u*(o[i]+v*ev[i])+u*u/2*eu[i]);};return integral(f);};
                    c.fixedMoment=c.fixedMoment+Vec3{moment(0),moment(1),moment(2)};
                }
                out.energyConstant+=integral(grav)*initialBond;
            }
        }
    }
    for(int fi=0;fi<liquid->faces.size();++fi){const auto &face=liquid->faces[fi];
        if(face.surface.type!=SurfaceType::Plane||face.loops.size()!=1)continue;
        const bool userFace=std::any_of(contacts.cbegin(),contacts.cend(),[&](const Contact &c){return c.user&&c.face==fi;});
        const bool pinned=std::any_of(solids.cbegin(),solids.cend(),[](const Solid &s){return s.role==Role::PinnedEdge;});
        if(userFace&&pinned) {
            out.errors.append("a pinned ring cannot share a face with a Constraint contact");
            continue;
        }
        Vec3 centre{};for(auto p:face.loops[0].points)centre=centre+p;centre=centre*(1.0/face.loops[0].points.size());const double radius=norm(face.loops[0].points[0]-centre);
        for(const auto &solid:solids)if(solid.role==Role::PinnedEdge){const auto feature=d.feature(solid.feature);
            const bool circle=(feature->kind==FeatureKind::Ring&&feature->sketch.isEmpty())||solid.faces.value(0).rims.value(0).role=="pinned";   // D-259 Task 19: a pinned hole rim
            if(!circle&&feature->sketch.isEmpty()){out.errors.append("pinned feature must be a ring or closed sketch: "+feature->name);continue;}
            const auto &ring=solid.faces[0];Vec3 c{};for(auto p:ring.loops[0].points)c=c+p;c=c*(1.0/ring.loops[0].points.size());
            if(norm(c-centre)>tolerance||std::fabs(radius-norm(ring.loops[0].points[0]-c))>tolerance||std::fabs(dot(ring.outward,face.outward))<1-1e-9)continue;
            if(circle&&face.loops[0].curveKind.value(0)!=1)continue;
            if(!circle){bool same=face.loops[0].points.size()==ring.loops[0].points.size();for(auto p:face.loops[0].points)same&=std::any_of(ring.loops[0].points.cbegin(),ring.loops[0].points.cend(),[&](Vec3 q){return norm(p-q)<=tolerance;});if(!same)continue;}
            if(std::any_of(pins.cbegin(),pins.cend(),[&](const Pin &p){return p.face==fi;})){out.errors.append("ambiguous pinned ring on "+feature->name);continue;}
            Pin pin{fi,Fluid::frame(centre*(1/out.scales.L0),face.outward),circle?radius/out.scales.L0:0,{},{},{}};
            if(!circle){
                for(auto p:face.loops[0].points)pin.points.append(p*(1/out.scales.L0));
                double content=0,gravityIntegral=0,totalArea=0;
                for(int j=1;j+1<pin.points.size();++j){const auto a=pin.points[0],b=pin.points[j],c=pin.points[j+1];const double area=norm(cross(b-a,c-a))/2,ha=dot(g,a),hb=dot(g,b),hc=dot(g,c);
                    content+=area*dot((a+b+c)*(1.0/3),pin.frame.n)/3;
                    totalArea+=area;
                    gravityIntegral-=area*dot(g,pin.frame.n)/12*(ha*ha+hb*hb+hc*hc+ha*hb+hb*hc+hc*ha);
                }
                for(int j=0;j<pin.points.size();++j){Authoring::Boundary boundary;boundary.authorId=Authoring::newAuthorId();boundary.sourceLabel=QString::number(out.model.boundaries.size()+1);const auto a=pin.points[j],v=pin.points[(j+1)%pin.points.size()]-a;boundary.components={num(a.x)+"+p1*("+num(v.x)+")",num(a.y)+"+p1*("+num(v.y)+")",num(a.z)+"+p1*("+num(v.z)+")"};pin.segments.append(boundary.authorId);out.model.boundaries.append(boundary);}
                pins.append(pin);if(!options.closeWettedFaces){volconst+=content;out.gravityConstants[bondName]+=gravityIntegral;out.energyConstant+=gravityIntegral*initialBond;for(auto &contact:contacts)if(contact.face==fi){double theta=90;for(const auto &p:out.model.parameters)if(p.name==contact.theta)theta=p.value.toDouble();out.energyConstant-=totalArea*std::cos(theta*M_PI/180);
                    // FIX-048: the pinned polygon is wetted but has no mesh contact line.
                    contact.fixedRegion=true;contact.fixedArea+=totalArea;for(int j=1;j+1<pin.points.size();++j){const auto a=pin.points[0],b=pin.points[j],q=pin.points[j+1];contact.fixedMoment=contact.fixedMoment+(a+b+q)*(norm(cross(b-a,q-a))/6);}}
                    for(const auto &f:fields){const auto w=planeField(Density::GravityGradient,pin.frame,g,f.flux);double fixed=0;for(int j=0;j<pin.points.size();++j)fixed+=lineIntegral(w,pin.points[j],pin.points[(j+1)%pin.points.size()]);out.gradientConstants[f.bondName]+=fixed;out.energyConstant+=fixed*f.bond;}}
                continue;
            }
            Authoring::Boundary boundary;boundary.authorId=Authoring::newAuthorId();boundary.sourceLabel=QString::number(out.model.boundaries.size()+1);pin.boundary=boundary.authorId;
            const double c0[]={pin.frame.origin.x,pin.frame.origin.y,pin.frame.origin.z},u[]={pin.frame.eu.x,pin.frame.eu.y,pin.frame.eu.z},v[]={pin.frame.ev.x,pin.frame.ev.y,pin.frame.ev.z};
            for(int j=0;j<3;++j)boundary.components.append(num(c0[j])+"+"+num(pin.radius*u[j])+"*cos(p1)+"+num(pin.radius*v[j])+"*sin(p1)");
            out.model.boundaries.append(boundary);pins.append(pin);
            if(!options.closeWettedFaces){const double area=M_PI*pin.radius*pin.radius;
                volconst+=area*dot(pin.frame.origin,pin.frame.n)/3;
                for(auto &contact:contacts)if(contact.face==fi){double theta=90;for(const auto &p:out.model.parameters)if(p.name==contact.theta)theta=p.value.toDouble();out.energyConstant-=area*std::cos(theta*M_PI/180);
                    contact.fixedRegion=true;contact.fixedArea+=area;contact.fixedMoment=contact.fixedMoment+pin.frame.origin*area;}   // FIX-048: pinned disk
                const double gn=dot(g,pin.frame.n),gc=dot(g,pin.frame.origin);
                const double integral=-area*gn/2*(gc*gc+pin.radius*pin.radius/4*(1-gn*gn));
                out.gravityConstants[bondName]+=integral;
                out.energyConstant+=integral*initialBond;
                for(const auto &f:fields) {
                    auto disk=[&](Vec3 a){const double an=dot(a,pin.frame.n),s=dot(a,pin.frame.origin-f.flux.centre);return area*an*(s*s*s+3*s*pin.radius*pin.radius/4*(dot(a,a)-an*an));};
                    const double fixed=-f.flux.coefficient*disk(f.flux.axis)+f.flux.tidal/6*disk(f.flux.normal);
                    out.gradientConstants[f.bondName]+=fixed;out.energyConstant+=fixed*f.bond;
                }
            }
        }
    }
    // D-259 Task 19: a pinned hole rim no liquid face reaches is reported.
    for(int k=solids.size()-pinnedRims;k<solids.size();++k){const auto &loop=solids[k].faces[0].loops[0].points;Vec3 c{};for(auto p:loop)c=c+p;c=c*(1.0/loop.size());
        if(std::none_of(pins.cbegin(),pins.cend(),[&](const Pin &p){return norm(p.frame.origin*out.scales.L0-c)<=tolerance;}))
            out.warnings.append("the liquid does not reach the pinned rim of "+d.feature(solids[k].feature)->name);}
    if(!nested&&d.gravity.enabled&&gravity>0&&contacts.isEmpty()&&pins.isEmpty()&&out.containers.isEmpty())out.errors.append(noSupportMessage(feature->name));
    if(!out.errors.isEmpty())return out;
    QVector<int> faces;for(int i=0;i<liquid->faces.size();++i)if(options.closeWettedFaces||std::none_of(contacts.cbegin(),contacts.cend(),[&](const Contact &c){return c.face==i;})){if(options.closeWettedFaces||std::none_of(pins.cbegin(),pins.cend(),[&](const Pin &p){return p.face==i;}))faces.append(i);}
    QString meshText=feature->meshLength.isEmpty()?d.mesh.targetLength:feature->meshLength;MeshDiagnostics md;
    const bool explicitSeed=!feature->dims.value("seed_mesh").isEmpty();
    double h=length(meshText);
    const bool shapeSeed=feature->kind==FeatureKind::FluidShape;
    auto shape=shapeSeed?fluidShapeMesh(d,*feature,evaluator,h):ShapeMesh{};
    md.errors+=shape.errors;md.warnings+=shape.warnings;
    auto mesh=shapeSeed?shape.mesh:explicitSeed?cubeSeedMesh(*liquid,*feature,d,&md.errors):
        cache?meshFacesCached(*liquid,faces,h,&md,*cache):meshFaces(*liquid,faces,h,&md);
    // The design-wide default length can be too coarse for a small face (a
    // narrow extrude on a face). A feature's own mesh length stays binding.
    if(feature->meshLength.isEmpty()&&!md.errors.isEmpty()&&md.largestLength>0&&md.largestLength<h&&
       std::all_of(md.errors.cbegin(),md.errors.cend(),[](const QString &e){return e.startsWith("target edge length too large");})) {
        out.warnings.append(QString("target edge length %1 is too large for the smallest face; %2 was used").arg(meshText).arg(fromSI(Quantity::Length,d.units.length,md.largestLength),0,'g',6));
        h=md.largestLength;md=MeshDiagnostics{};mesh=cache?meshFacesCached(*liquid,faces,h,&md,*cache):meshFaces(*liquid,faces,h,&md);
    }
    out.errors+=md.errors;out.warnings+=md.warnings;
    if(!out.errors.isEmpty())return out;
    QMap<int,QPair<Vec3,double>> referenceDisks;
    if(gradient&&options.closeWettedFaces)for(const auto &c:contacts) {
        const auto &face=liquid->faces[c.face];
        if(c.curved||c.user||face.loops.size()!=1||!c.offset.isEmpty())continue;
        const auto &loop=face.loops[0];
        if(loop.points.size()<3||loop.curveKind.size()!=loop.points.size()||std::any_of(loop.curveKind.cbegin(),loop.curveKind.cend(),[](int k){return k!=1;}))continue;
        Vec3 centre{};for(auto p:loop.points)centre=centre+p;centre=centre*(1.0/loop.points.size());
        const double radius=norm(loop.points[0]-centre);
        QVector<int> rim;
        for(int i=0;i<mesh.vertices.size();++i)if(mesh.vertices[i].faces.contains(c.face)&&std::abs(norm(mesh.vertices[i].p-centre)-radius)<tolerance)rim.append(i);
        if(rim.size()<3)continue;
        std::sort(rim.begin(),rim.end(),[&](int a,int b){
            const auto x=mesh.vertices[a].p-centre,y=mesh.vertices[b].p-centre;
            return std::atan2(dot(x,c.frame.ev),dot(x,c.frame.eu))<std::atan2(dot(y,c.frame.ev),dot(y,c.frame.eu));});
        mesh.triangles.erase(std::remove_if(mesh.triangles.begin(),mesh.triangles.end(),[&](const MeshTriangle &t){return t.face==c.face;}),mesh.triangles.end());
        const int middle=mesh.vertices.size();mesh.vertices.append({centre,{c.face}});
        for(int i=0;i<rim.size();++i)mesh.triangles.append({{middle,rim[i],rim[(i+1)%rim.size()]},c.face});
        referenceDisks[c.face]={centre*(1/out.scales.L0),radius/out.scales.L0};
    }
    if(!referenceDisks.isEmpty()) {
        QMap<int,int> used;QVector<MeshVertex> compact;
        for(auto &t:mesh.triangles)for(auto &v:t.v) {
            if(!used.contains(v)){used[v]=compact.size();compact.append(mesh.vertices[v]);}v=used[v];
        }
        mesh.vertices=compact;
    }
    out.errors += validateFreeBodyStart(freeFields, mesh, *liquid, h, 1 / out.scales.L0, *feature, original);
    if (!out.errors.isEmpty())
        return out;
    out.model.settings.order=d.mesh.order;if(d.mesh.order=="lagrange")out.model.settings.lagrangeOrder=2;
    out.model.settings.symmetricContent=true;out.model.settings.gravityConstant="0";
    out.model.settings.metricView.interpBdryParam = std::any_of(contacts.cbegin(), contacts.cend(), [](const Contact &c) {
        return !c.boundaries.isEmpty();
    });
    // Exact for cubic edge fields and quadratic facet gravity in FM1.
    out.model.settings.integralOrder1D="3";out.model.settings.integralOrder2D="2";
    if(gradient) { out.model.settings.integralOrder1D="4"; out.model.settings.integralOrder2D="3"; }
    if(std::any_of(contacts.cbegin(),contacts.cend(),[](const Contact &c){return bool(c.prism);}))
        out.model.settings.integralOrder1D="8";
    if(std::any_of(contacts.cbegin(),contacts.cend(),[](const Contact &c){return c.prism && c.prism->closeCircularRim;}))
        out.model.settings.integralOrder1D="16";
    if(gradient&&std::any_of(contacts.cbegin(),contacts.cend(),[](const Contact &c){return c.curved;}))
        out.model.settings.integralOrder1D="20";
    auto instance=[&](QString n,QString method,QString modulus,QVector<QString> integrand,QString role="energy")->Id {
        Authoring::MethodInstance i;i.authorId=Authoring::newAuthorId();i.name=methodName(n,"_instance");i.method=method;i.modulus="1";
        for(const auto &component:integrand)i.vectorIntegrand.append(modulus=="1"?component:"("+modulus+")*("+component+")");
        out.model.methodInstances.append(i);
        Authoring::Quantity q;q.authorId=Authoring::newAuthorId();q.name=n;q.role=role;Authoring::QuantityMethod qm;qm.inlineInstance=false;qm.reference=i.authorId;q.methods={qm};out.model.quantities.append(q);return i.authorId;
    };
    const QString gx="(gx*x+gy*y+gz*z)^2/2";
    const Id grav=instance("gravity_"+fluidName,"facet_vector_integral",bondName,{"-"+gx+"*gx","-"+gx+"*gy","-"+gx+"*gz"});
    QVector<Id> grads;
    for(const auto &f:fields) {
        const QString S="(gg_ax*(x-gg_cx)+gg_ay*(y-gg_cy)+gg_az*(z-gg_cz))";
        const QString M="(gg_nx*(x-gg_cx)+gg_ny*(y-gg_cy)+gg_nz*(z-gg_cz))";
        QVector<QString> components;
        for(const auto &pair:QVector<QPair<QString,QString>>{{"gg_ax","gg_nx"},{"gg_ay","gg_ny"},{"gg_az","gg_nz"}})
            components.append(f.text("-gg_k*"+S+"^3*"+pair.first+"+gg_t*"+M+"^3*"+pair.second+"/6"));
        grads.append(instance(f.name+"_"+fluidName,"facet_vector_integral",f.bondName,components));
    }
    QMap<int,QVector<Id>> referenceGradient;
    if(gradient&&options.closeWettedFaces)for(const auto &c:contacts) {
        if(!c.curved||c.user||!c.offset.isEmpty()||
           (c.revolution.type!=SurfaceType::Cylinder&&c.revolution.type!=SurfaceType::Sphere))continue;
        // Independent curved reference: pull the physical flux back through
        // radial projection of each closed wall triangle. The cofactor of
        // the projection Jacobian is (R/r)*nn^T for a cylinder and
        // (R/r)^2*nn^T for a sphere. No wall primitive enters this method.
        const auto &r=c.revolution;const double origin[]{r.c0.x,r.c0.y,r.c0.z},axis[]{r.a.x,r.a.y,r.a.z};
        const QStringList xyz{"x","y","z"},cm{"gg_cx","gg_cy","gg_cz"},ga{"gg_ax","gg_ay","gg_az"},gn{"gg_nx","gg_ny","gg_nz"};
        QStringList y,u,p;QString axial="(0";
        for(int j=0;j<3;++j){y.append("("+xyz[j]+"-("+num(origin[j])+"))");axial+="+("+num(axis[j])+")*"+y[j];}axial+=")";
        const bool sphere=r.type==SurfaceType::Sphere;
        QString radius2="(0";
        for(int j=0;j<3;++j){u.append(sphere?y[j]:"("+y[j]+"-("+num(axis[j])+")*"+axial+")");radius2+="+"+u[j]+"^2";}radius2+=")";
        QString S="(0",M="(0",An="(0",Nn="(0";
        for(int j=0;j<3;++j) {
            p.append("("+num(origin[j])+(sphere?QString():"+("+num(axis[j])+")*"+axial)+"+"+num(r.R)+"*"+u[j]+"/sqrt("+radius2+"))");
            S+="+"+ga[j]+"*("+p[j]+"-"+cm[j]+")";M+="+"+gn[j]+"*("+p[j]+"-"+cm[j]+")";
            An+="+"+ga[j]+"*"+u[j];Nn+="+"+gn[j]+"*"+u[j];
        }
        S+=")";M+=")";An+=")";Nn+=")";
        const auto flux="(-gg_k*"+S+"^3*"+An+"+gg_t/6*"+M+"^3*"+Nn+")";
        for(const auto &f:fields) {
            QVector<QString> components;
            for(int j=0;j<3;++j)components.append(f.text(num(sphere?r.R*r.R:r.R)+"*"+u[j]+"*"+flux+"/("+radius2+(sphere?"^2)":"^1.5)")));
            referenceGradient[c.face].append(instance(f.name+"_reference_"+fluidName+"_"+QString::number(c.face),"facet_vector_integral",f.bondName,components));
        }
        out.model.settings.integralOrder2D="20";
    }
    // D-144: implicit facet density is also a load-time scalar. Preserve
    // its nominal value 1 and add the runtime change through a named energy.
    const Id tensionUpdate=instance("tension_update_"+fluidName,"facet_scalar_integral","1",{});
    out.model.methodInstances.last().scalarIntegrand=tension+"-("+num(sigma/out.scales.sigma0)+")";
    // CC-9: axial translation of an infinite prism is always neutral, so its
    // moment stays fixed. The flat and turn candidates wait for the probe.
    QVector<Id> pinFacets,pinEdges;QStringList fixedPins;
    QString pinWhy;const auto pinHost=shapeSeed&&!nested&&!options.closeWettedFaces?fluidShapeHost(d,*feature,&pinWhy):std::nullopt;
    if(pinHost&&pinHost->infinite) {
        const auto integrand=[](const Vec3 &u){const QString s="("+num(u.x)+"*x+"+num(u.y)+"*y+"+num(u.z)+"*z)^2/2";return QVector<QString>{s+"*"+num(u.x),s+"*"+num(u.y),s+"*"+num(u.z)};};
        const QString axis="pin_"+fluidName+"_axis";fixedPins<<axis;
        pinFacets<<instance(axis,"facet_vector_integral","1",integrand(pinHost->a),"fixed");
        out.model.quantities.last().target=num(shapeMoment(shape,*pinHost,pinHost->a)/std::pow(out.scales.L0,4));
        auto candidate=[&](const QString &suffix,const Vec3 &direction){
            const QString n="pin_"+fluidName+"_"+suffix;pinFacets<<instance(n,"facet_vector_integral","1",integrand(direction),"info_only");auto &quantity=out.model.quantities.last();
            const auto field=prismField(Density::Pin,*pinHost,1/out.scales.L0,direction);Authoring::MethodInstance wall;wall.authorId=Authoring::newAuthorId();wall.name=methodName(n+"_wall","_instance");wall.method="edge_vector_integral";wall.modulus="1";wall.vectorIntegrand={field.c[0],field.c[1],field.c[2]};
            Authoring::QuantityMethod method;method.inlineInstance=false;method.reference=wall.authorId;quantity.methods<<method;out.model.methodInstances.append(wall);pinEdges<<wall.authorId;out.pinQuantities["1"]<<n;};
        if(hasFlatDirection(*pinHost)) {int anchored=-1;if(!shape.loops.isEmpty()&&!shape.loops[0].isEmpty())anchored=prismPatch(*pinHost,shape.mesh.vertices[shape.loops[0][0]].p);candidate("flat",flatDirection(*pinHost,anchored));}
        if(pinHost->shape==PrismProfile::Shape::Circle) {
            Vec3 centroid{};for(const auto &v:shape.mesh.vertices)centroid=centroid+v.p;centroid=centroid*(1.0/std::max<qsizetype>(1,shape.mesh.vertices.size()));
            Vec3 radial=centroid-pinHost->c;radial=radial-pinHost->a*dot(radial,pinHost->a);candidate("turn",cross(pinHost->a,norm(radial)>1e-9*pinHost->r?radial*(1/norm(radial)):pinHost->eu));}
    }
    for(auto &c:contacts)if(bool(c.prism)&&!options.closeWettedFaces)c.instances+=pinEdges;
    // FIX-509: the prism is one constraint, and its formula has a kink at a sharp corner. A contact vertex
    // there would slide off, and the edge beside it would cut across the corner, where its integrals belong
    // to neither wall. Two planes through the corner keep the vertex on it, free to move along the tube.
    for(auto &c:contacts)if(c.prism&&!c.prism->sharpCorners.isEmpty())for(const auto &vertex:mesh.vertices)if(vertex.faces.contains(c.face)) {
        const int corner=prismCornerAt(*c.prism,vertex.p,tolerance);if(corner<0||c.corners.contains(corner))continue;
        const auto at=prismCorner(*c.prism,corner)*(1/out.scales.L0);
        for(const auto &n:{c.prism->eu,c.prism->ev}) {
            Authoring::Constraint plane;plane.authorId=Authoring::newAuthorId();int label=0;
            for(const auto &old:out.model.constraints)label=std::max(label,old.sourceLabel.toInt());
            plane.sourceLabel=QString::number(label+1);plane.formula=num(n.x)+"*x+"+num(n.y)+"*y+"+num(n.z)+"*z="+num(dot(n,at));
            c.corners[corner].append(plane.authorId);out.model.constraints.append(plane);
        }
    }
    // FIX-481: a Tube wall that the liquid starts inside but does not touch is a one-sided constraint on the
    // whole surface. It has no wetting energy: the contact angle acts only on a liquid that starts on the wall.
    QVector<Id> tubeGuards;
    for(const auto &wall:solids)if(wall.role==Role::Wall&&!wettedWalls.contains(wall.feature)) {
        const auto tube=d.feature(wall.feature);
        if(!tube||!isTube(*tube)||(feature->kind==FeatureKind::FluidShape&&feature->dims.value("host")==tube->id))continue;
        const auto side=std::find_if(wall.faces.cbegin(),wall.faces.cend(),[&](const Face &f){return f.surface.prism&&f.surface.prism->host==wall.feature;});
        if(side==wall.faces.cend())continue;
        QVector<Vec3> seed;for(const auto &vertex:mesh.vertices)seed.append(vertex.p);
        const bool holds=prismHolds(*side->surface.prism,seed);
        if(holds) {
            Authoring::Constraint guard;guard.authorId=Authoring::newAuthorId();int label=0;
            for(const auto &old:out.model.constraints)label=std::max(label,old.sourceLabel.toInt());
            guard.sourceLabel=QString::number(label+1);guard.formula=prismFormula(*side->surface.prism,1/out.scales.L0)+"=0";guard.nonnegative=true;
            tubeGuards.append(guard.authorId);out.model.constraints.append(guard);
        }
        const QString warning="the liquid "+feature->name+" does not touch "+tube->name+", so "+
            (holds?tube->name+" only keeps it inside: no contact angle acts on it":tube->name+" is not in the generated model");
        if((!nested||holds)&&!out.warnings.contains(warning))out.warnings.append(warning);
    }
    for(auto &c:contacts)if(!options.closeWettedFaces&&!c.user) {
        const QString suffix=fluidName+"_"+name(c.wall->name)+"_"+QString::number(c.wallFace.index);
        const auto wet = c.wet;
        QVector<QString> wetText{wet.c[0],wet.c[1],wet.c[2]};
        if(!c.offset.isEmpty()){if(c.curved){const auto field=revolutionField(Density::Wetting,c.revolution,g,false,c.offset,c.offsetDirection);wetText={field.c[0],field.c[1],field.c[2]};}else wetText=variablePlaneField(Density::Wetting,c.frame,c.offset,c.offsetDirection);}
        QVector<QString> correction;
        if(c.curved){const auto w=c.offset.isEmpty()?c.runtimeGravity:revolutionField(Density::Gravity,c.revolution,g,true,c.offset,c.offsetDirection);correction={w.c[0],w.c[1],w.c[2]};}else correction=c.offset.isEmpty()?gravityField(c.frame):variablePlaneField(Density::Gravity,c.frame,c.offset,c.offsetDirection);
        if (c.boundaries.isEmpty()) {
            c.instances = {instance("wetting_" + suffix, "edge_vector_integral", "-" + tension + "*cos(" + c.theta + "*pi/180)", wetText),
                instance("gravity_wall_" + suffix, "edge_vector_integral", bondName, correction)};
        }
        if(c.boundaries.isEmpty())for(const auto &f:fields) {
            const auto field=f.text(gradientWall(c,true,f.flux));
            c.instances.append(instance(f.name+"_wall_"+suffix,"edge_vector_integral",f.bondName,{field.c[0],field.c[1],field.c[2]}));
        }
        c.instances.append(instance("wetted_area_" + suffix, "edge_vector_integral", "1", wetText, "info_only"));
        c.instances.append(instance("contact_length_" + suffix, "edge_length", "1", {}, "info_only"));
        if(!c.curved)c.instances.append(instance("pressure_height_"+suffix,"edge_vector_integral","1",variablePlaneField(Density::Wetting,c.frame,c.offset.isEmpty()?"0":c.offset,c.offsetDirection,true),"info_only"));
        GeneratedStudy::Wall w;
        w.label = c.constraint.isEmpty() ? out.model.boundary(c.boundaries.first())->sourceLabel : out.model.constraint(c.constraint)->sourceLabel;
        w.guard = c.guard.isEmpty() ? QString() : out.model.constraint(c.guard)->sourceLabel;
        for (const auto &boundary : c.boundaries)
            w.boundaries.append(out.model.boundary(boundary)->sourceLabel);
        w.body="1";w.name=c.wall->name;w.face=c.wallFace;w.planar=!c.curved;w.theta=c.theta;w.tension=tension;
        w.offset=c.offset;w.offsetDirection=c.offsetDirection;
        for(const auto &planes:c.corners)w.corners.append(out.model.constraint(planes.first())->sourceLabel);
        w.bond=bondName;if(!c.curved)w.heightMoment="pressure_height_"+suffix;
        w.area="wetted_area_"+suffix;w.length="contact_length_"+suffix;
        // FIX-048: a moving wall moves its fixed corners, so the constants hold only for a fixed wall.
        if(c.fixedRegion&&c.offset.isEmpty()){w.fixedArea=c.fixedArea;w.fixedMoment=c.fixedMoment;}
        else if(c.fixedRegion)out.warnings.append("the wetted area reported on "+c.wall->name+" omits the region enclosed by its fixed corners while the wall offset varies");
        if(!c.curved)w.normal={num(-c.frame.n.x),num(-c.frame.n.y),num(-c.frame.n.z)};
        else if(c.prism) {
            // prismNormalText is the liquid outward normal; reports use inward.
            for(const auto &n:prismNormalText(*c.prism,1/out.scales.L0))w.normal.append("-("+n+")");
        } else {
            // Normal into liquid: normalized gradient of the exact wall.
            const auto &r=c.revolution;QStringList y{"(x-("+num(r.c0.x)+"))","(y-("+num(r.c0.y)+"))","(z-("+num(r.c0.z)+"))"};
            const double a[]={r.a.x,r.a.y,r.a.z};const auto axial="("+y[0]+"*"+num(a[0])+"+"+y[1]+"*"+num(a[1])+"+"+y[2]+"*"+num(a[2])+")";
            QVector<QString> n;for(int j=0;j<3;++j){QString v=y[j];if(r.type!=SurfaceType::Sphere)v+="-("+axial+")*"+num(a[j]);if(r.type==SurfaceType::Cone)v+="-"+num(r.k*r.k*a[j])+"*("+axial+"-("+num(r.s0)+"))";n.append("("+v+")");}
            if (r.type == SurfaceType::Revolved && c.profile) {
                const QString slope = profileRadiusText(*c.profile, axial, &out.errors, true);
                const QString radius = radialText(r);
                for (int j = 0; j < 3; ++j)
                    n[j] = "((" + y[j] + "-(" + axial + ")*" + num(a[j]) + ")/" + radius + "-(" + slope + ")*" + num(a[j]) + ")";
            }
            const auto len="sqrt(("+n[0]+")^2+("+n[1]+")^2+("+n[2]+")^2)";for(const auto &v:n)w.normal.append((r.liquidOutside?"":"-")+v+"/"+len);
        }
        if(c.curved&&!c.offset.isEmpty()){const QStringList axes{"x","y","z"};const double dirs[]={c.offsetDirection.x,c.offsetDirection.y,c.offsetDirection.z};for(auto &component:w.normal)for(int j=0;j<3;++j)component.replace(QRegularExpression("\\b"+axes[j]+"\\b"),"("+axes[j]+"-("+num(dirs[j])+")*"+c.offset+")");}
        out.reportWalls.append(w);
    }
    auto on=[&](int v,const Contact &c){
        if(c.prism)return mesh.vertices[v].faces.contains(c.face);
        if(!c.curved)return std::fabs(dot(mesh.vertices[v].p-liquid->faces[c.face].surface.point,c.frame.n))<=tolerance;
        const auto y=mesh.vertices[v].p*(1/out.scales.L0)-c.revolution.c0;const auto &r=c.revolution;double residual=norm(y)-r.R;
        if (r.type == SurfaceType::Revolved && c.profile)
            return profileResidual(*c.profile, dot(y, r.a), norm(y - r.a * dot(y, r.a))) <= tolerance / out.scales.L0;
        if(r.type!=SurfaceType::Sphere){const double axial=dot(y,r.a);residual=norm(y-r.a*axial)-(r.type==SurfaceType::Cone?r.k*(axial-r.s0):r.R);}
        return std::fabs(residual)<=tolerance/out.scales.L0;
    };
    auto segmentAt=[&](int index,const Pin &p){const auto x=mesh.vertices[index].p*(1/out.scales.L0);for(int j=0;j<p.points.size();++j){auto a=p.points[j],v=p.points[(j+1)%p.points.size()]-a;double t=dot(x-a,v)/dot(v,v);if(t>=-1e-9&&t<=1+1e-9&&norm(x-a-v*t)<=tolerance/out.scales.L0)return j;}return -1;};
    auto onPin=[&](int index,const Pin &p){if(!p.points.isEmpty())return segmentAt(index,p)>=0;auto y=mesh.vertices[index].p*(1/out.scales.L0)-p.frame.origin;return std::fabs(dot(y,p.frame.n))<=tolerance/out.scales.L0&&std::fabs(norm(y)-p.radius)<=tolerance/out.scales.L0;};
    for(int i=0;i<mesh.vertices.size();++i){auto p=mesh.vertices[i].p*(1/out.scales.L0);Authoring::Vertex v;v.authorId=Authoring::newAuthorId();v.sourceLabel=QString::number(i+1);v.coordinates={num(p.x),num(p.y),num(p.z)};
        for (const auto &c : contacts) {
            if (on(i, c) && !c.boundaries.isEmpty()) {
                const auto y = p - c.revolution.c0;
                const double s = dot(y, c.revolution.a);
                const double phi = std::atan2(dot(y, c.revolution.e2), dot(y, c.revolution.e1));
                v.properties.boundary = c.boundaries[phi < 0 ? 0 : 1];
                v.properties.constraints.clear();
                v.coordinates = {num(closestProfileParameter(*c.profile, s, norm(y - c.revolution.a * s))), num(phi)};
                out.boundaryVertexPositions[v.authorId] = mesh.vertices[i].p;
                break;
            }
            const int corner = c.corners.isEmpty() || !on(i, c) ? -1 : prismCornerAt(*c.prism, mesh.vertices[i].p, tolerance);
            if (corner >= 0) {
                v.properties.constraints += c.corners.value(corner);
                continue;
            }
            const Id constraint = on(i, c) ? c.constraint : c.guard;
            if (!constraint.isEmpty())
                v.properties.constraints.append(constraint);
        }
        if(v.properties.boundary.isEmpty())v.properties.constraints+=tubeGuards;
        for(const auto &pin:pins)if(onPin(i,pin)){if(!v.properties.boundary.isEmpty()||v.properties.fixed){out.errors.append("contact vertex on multiple pinned curves");return out;}v.properties.constraints.clear();
            // FIX-488: a pinned line stays in place. Free along the curve, its vertices crowd together and facets collapse.
            v.properties.fixed=true;
            if(pin.points.isEmpty()){v.properties.boundary=pin.boundary;v.coordinates={num(std::atan2(dot(p-pin.frame.origin,pin.frame.ev),dot(p-pin.frame.origin,pin.frame.eu)))};}
            else {const int j=segmentAt(i,pin);const auto a=pin.points[j],delta=pin.points[(j+1)%pin.points.size()]-a;const double t=dot(p-a,delta)/dot(delta,delta);v.properties.boundary=pin.segments[j];v.coordinates={num(t)};}
        }
        if (!v.properties.boundary.isEmpty() && !freeFields.constraints.isEmpty()) {
            out.errors.append("film-separated constraints cannot be combined with parameter boundaries: " + feature->name);
            return out;
        }
        for (const auto &constraint : freeFields.constraints)
            if (!constraint.global)
                v.properties.constraints.append(constraint.authorId);
        out.model.vertices.append(v);
    }
    using Key=QPair<int,int>;QMap<Key,int> edges;QMap<Key,QVector<int>> adjacent;
    for(const auto &t:mesh.triangles)for(int j=0;j<3;++j){const int a=t.v[j],b=t.v[(j+1)%3];const auto key=qMakePair(qMin(a,b),qMax(a,b));adjacent[key].append(t.face);}
    for(const auto &t:mesh.triangles) {
        Authoring::Facet f;f.authorId=Authoring::newAuthorId();f.sourceLabel=QString::number(out.model.facets.size()+1);f.properties.quantities={grav,tensionUpdate};f.properties.quantities+=pinFacets;f.properties.density=tension;
        f.properties.quantities+=referenceGradient.value(t.face,grads);
        if(referenceDisks.contains(t.face))for(int k=0;k<fields.size();++k) {
            // A fan triangle maps to its circular sector by y -> lambda*y,
            // lambda=R*(sideNormal.y)/(sideDistance*|y|). Its planar
            // Jacobian is lambda^2. This integrates the disk, not its polygon.
            const auto disk=referenceDisks[t.face];const auto centre=disk.first;
            const auto a=mesh.vertices[t.v[1]].p*(1/out.scales.L0)-centre,b=mesh.vertices[t.v[2]].p*(1/out.scales.L0)-centre;
            const auto side=unit(a+b),normal=unit(cross(a,b));const double distance=dot(side,a);
            const double o[]{centre.x,centre.y,centre.z},q[]{side.x,side.y,side.z},n[]{normal.x,normal.y,normal.z};
            const QStringList xyz{"x","y","z"},cm{"gg_cx","gg_cy","gg_cz"},ga{"gg_ax","gg_ay","gg_az"},gn{"gg_nx","gg_ny","gg_nz"};
            QStringList y;QString r2="(0",along="(0";
            for(int j=0;j<3;++j){y.append("("+xyz[j]+"-("+num(o[j])+"))");r2+="+"+y[j]+"^2";along+="+("+num(q[j])+")*"+y[j];}r2+=")";along+=")";
            const auto scale="("+num(disk.second/distance)+"*"+along+"/sqrt("+r2+"))";
            QString S="(0",M="(0",An="(0",Nn="(0";
            for(int j=0;j<3;++j){const auto p="("+num(o[j])+"+"+scale+"*"+y[j]+"-"+cm[j]+")";
                S+="+"+ga[j]+"*"+p;M+="+"+gn[j]+"*"+p;An+="+"+ga[j]+"*("+num(n[j])+")";Nn+="+"+gn[j]+"*("+num(n[j])+")";}
            S+=")";M+=")";An+=")";Nn+=")";
            const auto flux=scale+"^2*(-gg_k*"+S+"^3*"+An+"+gg_t/6*"+M+"^3*"+Nn+")";
            QVector<QString> components;for(int j=0;j<3;++j)components.append(fields[k].text("("+num(n[j])+")*"+flux));
            f.properties.quantities.removeAll(grads[k]);
            f.properties.quantities.append(instance(fields[k].name+"_reference_disk_"+fluidName+"_"+f.sourceLabel,"facet_vector_integral",fields[k].bondName,components));
            out.model.settings.integralOrder2D="20";
        }
        for(const auto &c:contacts){if(options.closeWettedFaces&&t.face==c.face&&!c.user){f.properties.density="-"+tension+"*cos("+c.theta+"*pi/180)";f.properties.quantities.removeAll(tensionUpdate);}else if(!c.guard.isEmpty())f.properties.constraints.append(c.guard);}
        f.properties.constraints+=tubeGuards;
        for(int j=0;j<3;++j){int a=t.v[j],b=t.v[(j+1)%3];const Key key=qMakePair(qMin(a,b),qMax(a,b));
            if(!edges.contains(key)){Authoring::Edge edge;edge.authorId=Authoring::newAuthorId();edge.sourceLabel=QString::number(out.model.edges.size()+1);
                for(const auto &c:contacts) {
                    // A cap triangulation can join two rim vertices across
                    // its interior. Only its boundary edges lie on the prism.
                    const bool contact = on(a, c) && on(b, c) && (!c.prism || adjacent[key].size()==1);
                    const Id constraint = contact ? c.constraint : c.guard;
                    if (!constraint.isEmpty())
                        edge.properties.constraints.append(constraint);
                    if(contact&&!options.closeWettedFaces&&adjacent[key].size()==1){std::swap(a,b);edge.properties.quantities+=c.instances;}
                    if (contact && !c.boundaries.isEmpty()) {
                        // Split the angular chart membership at 0 and pi. A cross-chart
                        // edge belongs to one endpoint's chart, so modify.c extrapolates
                        // at its seam; its same-chart descendants safely interpolate.
                        edge.properties.boundary = out.model.vertices[a].properties.boundary;
                        edge.properties.constraints.clear();
                    }
                }
                if(edge.properties.boundary.isEmpty())edge.properties.constraints+=tubeGuards;
                for(const auto &pin:pins)if(onPin(a,pin)&&onPin(b,pin)) {
                    Id boundary=pin.boundary;if(!pin.points.isEmpty()){for(int j=0;j<pin.points.size();++j){auto start=pin.points[j],v=pin.points[(j+1)%pin.points.size()]-start;auto pa=mesh.vertices[a].p*(1/out.scales.L0),pb=mesh.vertices[b].p*(1/out.scales.L0);if(norm(cross(pa-start,v))/norm(v)<=tolerance/out.scales.L0&&norm(cross(pb-start,v))/norm(v)<=tolerance/out.scales.L0){boundary=pin.segments[j];break;}}if(boundary.isEmpty())continue;}
                    edge.properties.boundary=boundary;edge.properties.constraints.clear();edge.properties.fixed=true;   // FIX-488: refinement gives this to the new vertices
                    for(const auto &c:contacts)for(const auto &id:c.instances)edge.properties.quantities.removeAll(id);
                }
                edge.tail=out.model.vertices[a].authorId;edge.head=out.model.vertices[b].authorId;edges[key]=int(out.model.edges.size());out.model.edges.append(edge);
            }
            const auto &edge=out.model.edges[edges[key]];f.boundary.append({edge.authorId,edge.tail!=out.model.vertices[t.v[j]].authorId});
        }
        for (const auto &constraint : freeFields.constraints)
            if (!constraint.global)
                f.properties.constraints.append(constraint.authorId);
        out.model.facets.append(f);
    }
    for (auto &edge : out.model.edges)
        for (const auto &constraint : freeFields.constraints)
            if (!constraint.global)
                edge.properties.constraints.append(constraint.authorId);
    const double seedVolume=shapeSeed?shape.seedVolume/std::pow(out.scales.L0,3):liquid->volume/std::pow(out.scales.L0,3);
    double requestedVolume=liquid->volume/std::pow(out.scales.L0,3);QString volumeParameter;
    if(shapeSeed){
        if(feature->dims.value("shape")!="solid"&&feature->dims.contains("volume"))requestedVolume=toSI(Quantity::Volume,effectiveUnits(d.units).length,value(feature->dims.value("volume")))/std::pow(out.scales.L0,3);
        if(!(requestedVolume>0)||!std::isfinite(requestedVolume)){out.errors<<"volume must be positive and finite";return out;}
        volumeParameter=identifier("volume_"+fluidName);parameter(volumeParameter,num(requestedVolume));
    }
    Authoring::Body body;body.authorId=Authoring::newAuthorId();body.sourceLabel="1";body.volconst=num(volconst);body.targetVolume=num(seedVolume);for(const auto &f:out.model.facets)body.boundary.append({f.authorId,false});out.model.bodies={body};
    if(feature->role==Role::Gas&&feature->gasModel=="ideal_gas") {
        const double pressure=(feature->dims.contains("ambient_pressure")?toSI(Quantity::Pressure,d.units.pressure,value(feature->dims["ambient_pressure"])):d.units.system=="dimensionless"?1:101325)*out.scales.L0/out.scales.sigma0;
        if(!(pressure>0)||!std::isfinite(pressure)){out.errors.append("ambient pressure must be positive on "+feature->name);return out;}
        parameter("fluid_ambient_pressure",num(pressure));out.model.settings.physicalSettings["pressure"]="fluid_ambient_pressure";
        out.model.bodies[0].targetVolume.reset();out.model.bodies[0].pressure="fluid_ambient_pressure";
    }
    // FIX-335 and FIX-147: two loaded seeds have no bounded solve on their mesh. Refuse them
    // with the reason. The limits are measured, planning/gui/validation/fix-ledger/solve-stop.
    if(d.gravity.enabled&&feature->role==Role::Liquid&&initialBond>0&&!options.closeWettedFaces) {
        const double lengthScale=1/out.scales.L0,tensionRatio=sigma/out.scales.sigma0;
        // Wetted faces are not meshed, so the liquid depth comes from the solid as well.
        double bottom=INFINITY;for(const auto &v:mesh.vertices)bottom=std::min(bottom,-dot(g,v.p)*lengthScale);
        for(const auto &f:liquid->faces)for(const auto &l:f.loops)for(const auto &p:l.points)bottom=std::min(bottom,-dot(g,p)*lengthScale);
        for(const auto &c:contacts)if(c.wall->kind==FeatureKind::CylinderTank&&c.revolution.type==SurfaceType::Cylinder&&c.curved&&!c.wall->convex) {
            // Without gap energy the contact line winds up to gain area between its chords and
            // the round wall. Load times squared chord over radius decides how fast.
            double load=0;
            for(auto it=edges.cbegin();it!=edges.cend();++it)if(out.model.edges[it.value()].properties.constraints.contains(c.constraint)) {
                const auto a=mesh.vertices[it.key().first].p*lengthScale,b=mesh.vertices[it.key().second].p*lengthScale;
                const double depth=-dot(g,(a+b)*0.5)-bottom,chord=norm(b-a);
                load=std::max(load,initialBond/tensionRatio*depth*chord*chord/c.revolution.R);
            }
            if(load>0.5)out.errors.append(QString("the contact line on %1 is too coarse for this liquid load without CONVEX gap energy, so the solve would run away; turn on CONVEX gap energy or make the mesh length about %2 times smaller")
                .arg(c.wall->name,num(std::ceil(std::sqrt(load/0.5)*10)/10)));
        }
        if(contacts.size()==1&&!nested&&!loadProgram&&!gradient&&pins.isEmpty()&&out.containers.isEmpty()&&!contacts[0].curved&&!contacts[0].prism&&!contacts[0].user) {
            const auto &c=contacts[0];double low=0,high=0;
            for(const auto &v:mesh.vertices){const double t=dot(v.p*lengthScale-c.frame.origin,c.frame.n);low=std::min(low,t);high=std::max(high,t);}
            const double side=high>-low?1:-1,height=std::max(high,-low),press=-side*dot(g,c.frame.n)*initialBond/tensionRatio;
            double angle=90;for(const auto &p:out.model.parameters)if(p.name==c.theta)angle=p.value.toDouble();
            // A heavy drop flattens to this thickness, 2 sin(theta/2) capillary lengths.
            const double thickness=press>0?2*std::sin(angle*M_PI/360)/std::sqrt(press):INFINITY;
            if(thickness<height/20)out.errors.append(QString("gravity would flatten %1 to %2 of its seed height (Bond number %3), more than the seed mesh can follow; lower the Bond number or the liquid volume, or start from a flatter seed")
                .arg(feature->name,QString::number(thickness/height,'g',2),QString::number(press,'g',4)));
            // The descent scale is unbounded in units of the tension otherwise (doc/datafile.htm, scale limit).
            else if(press>0&&tensionRatio>1+1e-9)out.model.settings.scaleLimit=num(1/tensionRatio);
        }
        if(!out.errors.isEmpty())return out;
    }
    auto action=[&](const QString &id,const QMap<QString,QString> &args=QMap<QString,QString>{}){Authoring::Statement s;s.authorId=Authoring::newAuthorId();s.kind=Authoring::Statement::Kind::Action;s.actionId=id;s.arguments=args;return s;};
    Authoring::ProgramVariable solve;solve.authorId=Authoring::newAuthorId();solve.name="fluid_solve";solve.role="command";out.program.variables.append(solve);
    Authoring::Statement command;command.authorId=Authoring::newAuthorId();command.kind=Authoring::Statement::Kind::Command;command.variable=solve.authorId;
    QMap<QString,Authoring::AuthorId> windowVariables;
    auto windowAssign=[&](const QString &n,const QString &expression) {
        Authoring::Statement s;s.authorId=Authoring::newAuthorId();s.kind=Authoring::Statement::Kind::Assignment;
        s.variable=windowVariables.value(n);s.expression=expression;return s;
    };
    const bool newton=d.study.solver=="newton";
    if(newton) {
        newtonVariables(out.program);
        command.body.append(newtonReset(out.program));
    }
    if(d.study.fixedScaleWindow) {
        command.body.append(action("evolve.conjugate_gradient",{{"state","off"}}));
        QStringList names{"fluid_relax_converged","fluid_window_count","fluid_window_span","fluid_window_steps","fluid_window_min","fluid_window_max"};
        for(int i=0;i<11;++i)names.append("fluid_window_e"+QString::number(i));
        for(const auto &n:names) {
            Authoring::ProgramVariable v;v.authorId=Authoring::newAuthorId();v.name=n;out.program.variables.append(v);windowVariables[n]=v.authorId;
            out.program.statements.append(windowAssign(n,"0"));
            // Reset before any motion, including approach and repeated solves.
            command.body.append(windowAssign(n,"0"));
        }
    }
    // The FM4 tank gate reproduces an incorrect equilibrium with inherited
    // conjugate gradients. Keep the known-solution plain-gradient schedule
    // explicit in the editable Program, through the registered operation.
    if(d.study.conjugateGradient&&std::any_of(contacts.cbegin(),contacts.cend(),[](const Contact &c){return c.wall->kind==FeatureKind::CylinderTank||c.wall->kind==FeatureKind::BoxTank;})) {
        out.errors.append("conjugate_gradient is not available for cylinder or box tank contacts (D-165)");return out;
    }
    if(d.study.conjugateGradient&&!nested)
        command.body.append(action("evolve.conjugate_gradient",{{"state","on"}}));
    if(d.study.hessianInterleave)
        command.body.append(action("evolve.conjugate_gradient",{{"state","off"}}));
    if(std::any_of(contacts.cbegin(),contacts.cend(),[](const Contact &c){return c.wall->kind==FeatureKind::CylinderTank||c.wall->kind==FeatureKind::BoxTank;}))
        command.body.append(action("evolve.conjugate_gradient",{{"state","off"}}));
    for (const auto &c : contacts) {
        if (c.boundaries.isEmpty())
            command.body.append(action("mesh.refine_selected", {{"selector", "edge where on_constraint " + out.model.constraint(c.constraint)->sourceLabel}}));
        else {
            QStringList selectors;
            for (const auto &boundary : c.boundaries)
                selectors.append("on_boundary " + out.model.boundary(boundary)->sourceLabel);
            command.body.append(action("mesh.refine_selected", {{"selector", "edge where " + selectors.join(" or ")}}));
        }
    }
    if(d.study.refinements<0||d.study.refinements>8||d.study.iterations<=0||d.study.convergenceIterations<1||d.study.convergenceIterations>1000000){out.errors.append("invalid study refinements or iterations");return out;}
    // Seed card (2026-11-15): equiangulation, refinement and weeding flip edges into
    // chords between two contact vertices, leaving free facets that lie on the wall
    // with full tension (0.018 spurious energy on an AR 3.0 plug). Splitting each
    // chord puts a free vertex between its ends. Fluid shapes only. Each use
    // builds new statements: a program block's AuthorId must be unique.
    auto chordFix=[&]{
        QVector<Authoring::Statement> out2;
        if(shapeSeed&&!nested)for(const auto &c:contacts)if(c.boundaries.isEmpty()){
            const auto k=out.model.constraint(c.constraint)->sourceLabel;
            auto end=[&](const QString &vertex){QStringList on{"ee.vertex["+vertex+"].on_constraint "+k};
                for(const auto &planes:c.corners)on<<"ee.vertex["+vertex+"].on_constraint "+out.model.constraint(planes.first())->sourceLabel;
                return on.size()==1?on[0]:"("+on.join(" or ")+")";};
            out2.append(action("mesh.refine_selected",{{"selector","edge ee where not on_constraint "+k+" and "+end("1")+" and "+end("2")}}));
        }
        return out2;
    };
    // D-284: one relaxation of a level, by gradient steps or by solve.
    auto relax=[&]{return newton?newtonStage(d.study.iterations):QVector<Authoring::Statement>{action("evolve.go",{{"count",QString::number(d.study.iterations)}})};};
    for(int level=0;level<d.study.refinements;++level){command.body+=relax();command.body.append(action("mesh.equiangulate"));command.body+=chordFix();command.body.append(action("mesh.average"));command.body+=relax();command.body.append(action("mesh.refine"));command.body+=chordFix();}
    // Apply the requested CG approach on the final refinement before the
    // plain-gradient certificate for channel and construction-solid seeds.
    if(d.study.conjugateGradient&&!nested&&(feature->dims.value("shape")=="solid" ||
       std::any_of(contacts.cbegin(),contacts.cend(),[](const Contact &c){return bool(c.prism);})))
        command.body.append(action("evolve.go",{{"count",QString::number(d.study.iterations)}}));
    // D-232: bounded experimental approach; plain-gradient certification is
    // unchanged and never contains a Hessian step.
    if(d.study.hessianInterleave)for(int cycle=0;cycle<10;++cycle) {
        command.body.append(action("evolve.go",{{"count","4"}}));
        command.body.append(action("analysis.hessian_seek",{{"maxscale","1"}}));
    }
    // R-52: contact-wedge slivers stall the certificate at scale 1e-10 with
    // zero-area facets. Clear them first; thresholds scale with target h.
    if(shapeSeed&&!nested) {
        const double modelH=h/out.scales.L0;
        command.body+=QVector<Authoring::Statement>{action("mesh.weed",{{"minlength",num(5e-4*modelH)}}),action("mesh.areaweed",{{"minarea",num(2.5e-7*modelH*modelH)}}),action("mesh.equiangulate")};
        command.body+=chordFix();
    }
    if((d.study.conjugateGradient&&!nested)||d.study.hessianInterleave)
        command.body.append(action("evolve.conjugate_gradient",{{"state","off"}}));
    if(d.study.fixedScaleWindow) {
        command.body.append(action("evolve.scale",{{"value","0.001"}}));
        command.body.append(action("evolve.fix_scale"));
    }
    if(newton) {
        command.body+=newtonFinish(out.program,d.study,d.study.tolerance);
    } else command.body.append(action("evolve.go",{{"count","40"}}));
    if(d.study.fixedScaleWindow) {
        using Statement=Authoring::Statement;
        auto block=[](Statement::Kind kind,const QString &condition) {
            Statement s;s.authorId=Authoring::newAuthorId();s.kind=kind;s.condition=condition;return s;
        };
        auto initial=block(Statement::Kind::If,"abs(total_energy) < 1e300");
        initial.body={windowAssign("fluid_window_e0","total_energy"),windowAssign("fluid_window_count","1")};command.body.append(initial);
        auto loop=block(Statement::Kind::While,"fluid_window_count > 0 and fluid_window_steps < "+QString::number(d.study.convergenceIterations)+" and fluid_relax_converged == 0 and breakflag == 0 and abs(total_energy) < 1e300");
        loop.body={action("evolve.go",{{"count","1"}}),windowAssign("fluid_window_steps","fluid_window_steps + 1")};
        auto valid=block(Statement::Kind::If,"abs(total_energy) < 1e300");
        for(int i=10;i>0;--i)valid.body.append(windowAssign("fluid_window_e"+QString::number(i),"fluid_window_e"+QString::number(i-1)));
        valid.body.append(windowAssign("fluid_window_e0","total_energy"));
        auto count=block(Statement::Kind::If,"fluid_window_count < 11");count.body.append(windowAssign("fluid_window_count","fluid_window_count + 1"));valid.body.append(count);
        auto full=block(Statement::Kind::If,"fluid_window_count == 11");
        full.body={windowAssign("fluid_window_min","fluid_window_e0"),windowAssign("fluid_window_max","fluid_window_e0")};
        for(int i=1;i<11;++i) {
            const auto n="fluid_window_e"+QString::number(i);
            auto low=block(Statement::Kind::If,n+" < fluid_window_min");low.body.append(windowAssign("fluid_window_min",n));full.body.append(low);
            auto high=block(Statement::Kind::If,n+" > fluid_window_max");high.body.append(windowAssign("fluid_window_max",n));full.body.append(high);
        }
        full.body.append(windowAssign("fluid_window_span","fluid_window_max - fluid_window_min"));
        auto pass=block(Statement::Kind::If,"fluid_window_span <= ("+d.study.tolerance+") and breakflag == 0");pass.body.append(windowAssign("fluid_relax_converged","1"));full.body.append(pass);
        valid.body.append(full);valid.hasElse=true;
        auto stop=block(Statement::Kind::Break,{});valid.elseBody.append(stop);loop.body.append(valid);command.body.append(loop);
    } else if(!newton) { auto converge=action("evolve.converge",{{"tolerance",d.study.tolerance},{"limit",QString::number(d.study.convergenceIterations)}});converge.spelling="letter";command.body.append(converge); }
    out.gapConstant=gapConstant?*gapConstant:0;
    if(gapConstant&&*gapConstant!=0) {
        Authoring::Statement reset;reset.authorId=Authoring::newAuthorId();reset.kind=Authoring::Statement::Kind::Assignment;
        reset.internal="gap_constant";reset.expression=num(*gapConstant);command.body.append(reset);
        command.body.append(action("evolve.go",{{"count","5"}}));
        // Repeated solves must restore the evolution value after reporting.
        reset.authorId=Authoring::newAuthorId();reset.expression=num(*gapEvolve);command.body.prepend(reset);
    }
    out.program.statements.append(command);
    if(shapeSeed&&!nested&&out.model.bodies[0].targetVolume)shapeRamps(out,{{"1",volumeParameter,seedVolume,requestedVolume}},fixedPins);
    freeBodyBudget(out);
    for(const auto &diagnostic:out.model.validate())if(diagnostic.severity==Authoring::Diagnostic::Error)out.errors.append(diagnostic.message);
    out.bodyNames["1"]=feature->name;
    out.bodyFeatures["1"]=feature->id;
    out.bodyFeatureMembers["1"]={feature->id};
    for(const auto &id:liquid->joined)out.bodyFeatureMembers["1"].insert(id);
    return out;
}
static GeneratedStudy generateBodies(const FluidDesign &d,const GenerateOptions &options) {
    QStringList errors;auto evaluated=bodySolids(d,&errors);joinLiquids(d,evaluated);QVector<Solid> fluids;
    for(const auto &s:evaluated)if(s.role==Role::Liquid||s.role==Role::Gas)fluids.append(s);
    if(fluids.size()<2)return generateOne(d,options);
    GeneratedStudy out;out.errors=errors;if(!errors.isEmpty())return out;
    Evaluator evaluator(d);auto value=[&](QString text){QString why;auto v=evaluator.value(text,&why);if(!v)out.errors.append(why);return v.value_or(NAN);};
    QMap<Id,ShapeMesh> probes;for(const auto &solid:fluids){const auto f=d.feature(solid.feature);if(f->kind==FeatureKind::FluidShape){QString why;const auto h=evaluator.length(f->meshLength.isEmpty()?d.mesh.targetLength:f->meshLength,&why);if(!h){out.errors<<why;return out;}auto seed=fluidShapeMesh(d,*f,evaluator,*h);out.errors+=seed.errors;probes.insert(f->id,seed);}}if(!out.errors.isEmpty())return out;
    int reference=0;for(int i=0;i<fluids.size();++i)if(fluids[i].role==Role::Liquid){reference=i;break;}
    const auto first=d.fluid(d.feature(fluids[reference].feature)->fluid),ambient=d.ambient();
    if(!first||!ambient){out.errors.append("liquid and ambient fluids must be defined");return out;}
    QVector<int> parent(fluids.size(),-1);
    auto sphere=[](const Solid &s){return s.faces.size()==1&&s.faces[0].surface.type==SurfaceType::Sphere&&s.faces[0].loops.isEmpty();};
    auto extent=[&](const Solid &s,Vec3 axis){double lo=INFINITY,hi=-INFINITY;
        if(probes.contains(s.feature)){for(const auto &v:probes[s.feature].mesh.vertices){const double t=dot(v.p,axis);lo=std::min(lo,t);hi=std::max(hi,t);}return qMakePair(lo,hi);}
        if(sphere(s)){const auto &f=s.faces[0];return qMakePair(dot(f.surface.point,axis)-f.surface.radius,dot(f.surface.point,axis)+f.surface.radius);}
        for(const auto &f:s.faces){if(f.surface.type==SurfaceType::Sphere){const auto &surface=f.surface;double cosine=dot(surface.axis,axis),cut=-surface.radius;
                if(!f.loops.isEmpty()){Vec3 centre{};for(auto p:f.loops[0].points)centre=centre+p;centre=centre*(1.0/f.loops[0].points.size());cut=dot(centre-surface.point,surface.axis);}
                auto support=[&](double t){return surface.radius*t>=cut?surface.radius:cut*t+std::sqrt(qMax(0.0,surface.radius*surface.radius-cut*cut))*std::sqrt(qMax(0.0,1-t*t));};
                hi=qMax(hi,dot(surface.point,axis)+support(cosine));lo=qMin(lo,dot(surface.point,axis)-support(-cosine));}
            for(const auto &l:f.loops){bool circle=!l.curveKind.isEmpty()&&std::all_of(l.curveKind.cbegin(),l.curveKind.cend(),[](int k){return k==1;});
            if(circle){Vec3 c{};for(auto p:l.points)c=c+p;c=c*(1.0/l.points.size());auto n=unit(cross(l.points[1]-l.points[0],l.points[2]-l.points[0]));double radius=norm(l.points[0]-c)*norm(cross(n,axis));lo=qMin(lo,dot(c,axis)-radius);hi=qMax(hi,dot(c,axis)+radius);}
            else for(auto p:l.points){lo=qMin(lo,dot(p,axis));hi=qMax(hi,dot(p,axis));}}}
        return qMakePair(lo,hi);};
    // Conservative projected ball bounds also respect cylindrical holes.
    auto radialBounds=[&](const Solid &solid,const Surface &surface){
        auto project=[&](Vec3 p){auto delta=p-surface.point;return delta-surface.axis*dot(delta,surface.axis);};
        if(sphere(solid)){const auto &s=solid.faces[0].surface;double distance=norm(project(s.point));return qMakePair(qMax(0.0,distance-s.radius),distance+s.radius);}
        Vec3 centre{};int count=0;for(const auto &face:solid.faces)for(const auto &loop:face.loops)for(auto p:loop.points){centre=centre+project(p);++count;}
        if(!count)return qMakePair(0.0,double(INFINITY));
        centre=centre*(1.0/count);double radius=0;
        for(const auto &face:solid.faces){if(face.surface.type==SurfaceType::Sphere)radius=qMax(radius,norm(project(face.surface.point)-centre)+face.surface.radius);
            for(const auto &loop:face.loops){const bool circle=!loop.curveKind.isEmpty()&&std::all_of(loop.curveKind.cbegin(),loop.curveKind.cend(),[](int k){return k==1;});
                if(circle){Vec3 c{};for(auto p:loop.points)c=c+p;c=c*(1.0/loop.points.size());radius=qMax(radius,norm(project(c)-centre)+norm(loop.points[0]-c));}
                else for(auto p:loop.points)radius=qMax(radius,norm(project(p)-centre));}}
        return qMakePair(qMax(0.0,norm(centre)-radius),norm(centre)+radius);};
    auto exactCylinder=[&](const Face &face,double tolerance){for(const auto &loop:face.loops)for(auto p:loop.points)if(!onFaceSurface(p,face,tolerance))return false;return true;};
    auto contains=[&](const Solid &outer,const Solid &inner,double tolerance){
        if(sphere(outer)&&sphere(inner))return norm(outer.faces[0].surface.point-inner.faces[0].surface.point)+inner.faces[0].surface.radius<outer.faces[0].surface.radius-tolerance;
        if(sphere(outer)){const auto &f=outer.faces[0];bool found=false;for(const auto &face:inner.faces){
                if(face.surface.type==SurfaceType::Sphere&&norm(face.surface.point-f.surface.point)+face.surface.radius>=f.surface.radius-tolerance)return false;
                for(const auto &l:face.loops){const bool circle=!l.curveKind.isEmpty()&&std::all_of(l.curveKind.cbegin(),l.curveKind.cend(),[](int k){return k==1;});
                    if(circle){Vec3 c{};for(auto p:l.points)c=c+p;c=c*(1.0/l.points.size());const auto n=unit(cross(l.points[1]-l.points[0],l.points[2]-l.points[0])),delta=c-f.surface.point;const double axial=dot(delta,n),radial=norm(delta-n*axial)+norm(l.points[0]-c);if(std::hypot(axial,radial)>=f.surface.radius-tolerance)return false;found=true;}
                    else for(auto p:l.points){found=true;if(norm(p-f.surface.point)>=f.surface.radius-tolerance)return false;}
                }}return found;}
        for(const auto &f:outer.faces){if(f.surface.type==SurfaceType::Plane){if(extent(inner,f.outward).second>=dot(f.surface.point,f.outward)-tolerance)return false;}
            else if(f.surface.type==SurfaceType::Cylinder){if(!exactCylinder(f,tolerance))return false;const auto bounds=radialBounds(inner,f.surface);
                if(f.outwardAway?bounds.second>=f.surface.radius-tolerance:bounds.first<=f.surface.radius+tolerance)return false;
            }else if(f.surface.type==SurfaceType::Sphere&&f.outwardAway){const auto &s=f.surface;
                if(sphere(inner)){if(norm(inner.faces[0].surface.point-s.point)+inner.faces[0].surface.radius>=s.radius-tolerance)return false;}
                else return false;
            }else return false;
        }return true;};
    for(int a=0;a<fluids.size();++a)for(int b=a+1;b<fluids.size();++b){const auto &x=fluids[a],&y=fluids[b];const double tolerance=1e-9*std::cbrt(qMax(x.volume,y.volume));
        if(probes.contains(x.feature)&&probes.contains(y.feature))continue;
        bool separated=false;if(sphere(x)&&sphere(y))separated=norm(x.faces[0].surface.point-y.faces[0].surface.point)>=x.faces[0].surface.radius+y.faces[0].surface.radius-tolerance;
        for(auto axis:QVector<Vec3>{{1,0,0},{0,1,0},{0,0,1}}){auto u=extent(x,axis),v=extent(y,axis);separated|=u.second<=v.first+tolerance||v.second<=u.first+tolerance;}
        for(const auto &s:{x,y})for(const auto &f:s.faces)if(f.surface.type==SurfaceType::Plane){auto u=extent(x,f.outward),v=extent(y,f.outward);separated|=u.second<=v.first+tolerance||v.second<=u.first+tolerance;}
        for(int side=0;side<2;++side)for(const auto &f:(side?y:x).faces)if(f.surface.type==SurfaceType::Cylinder&&exactCylinder(f,tolerance)){
            const auto bounds=radialBounds(side?x:y,f.surface);separated|=f.outwardAway?bounds.first>=f.surface.radius-tolerance:bounds.second<=f.surface.radius+tolerance;}
        if(separated){
            for(const auto &f:x.faces)for(const auto &h:y.faces)if(f.surface.type==SurfaceType::Plane&&h.surface.type==SurfaceType::Plane&&dot(f.outward,h.outward)<-1+1e-9&&std::fabs(dot(f.surface.point-h.surface.point,f.outward))<tolerance){
                const auto basis=frame(f.surface.point,f.outward);auto bounds=[&](const Face &face,Vec3 axis){double lo=INFINITY,hi=-INFINITY;for(const auto &l:face.loops)for(auto p:l.points){lo=qMin(lo,dot(p,axis));hi=qMax(hi,dot(p,axis));}return qMakePair(lo,hi);};
                bool overlap=true;for(auto axis:{basis.eu,basis.ev}){auto u=bounds(f,axis),v=bounds(h,axis);overlap&=qMin(u.second,v.second)-qMax(u.first,v.first)>tolerance;}
                bool exact=f.loops.size()==h.loops.size();for(const auto &l:f.loops)for(auto p:l.points){bool found=false;for(const auto &m:h.loops)for(auto q:m.points)found|=norm(p-q)<tolerance;exact&=found;}for(const auto &l:h.loops)for(auto p:l.points){bool found=false;for(const auto &m:f.loops)for(auto q:m.points)found|=norm(p-q)<tolerance;exact&=found;}
                if(overlap&&!exact)out.errors.append("partially coincident faces between "+d.feature(x.feature)->name+" and "+d.feature(y.feature)->name+" require an intersection and are refused");
            }
            continue;
        }
        if(contains(x,y,tolerance)){if(parent[b]<0||fluids[a].volume<fluids[parent[b]].volume)parent[b]=a;}
        else if(contains(y,x,tolerance)){if(parent[a]<0||fluids[b].volume<fluids[parent[a]].volume)parent[a]=b;}
        else out.errors.append("overlap between "+d.feature(x.feature)->name+" and "+d.feature(y.feature)->name+" is neither nested nor an exactly coincident interface");
    }
    if(!out.errors.isEmpty())return out;
    double total=0;for(int i=0;i<fluids.size();++i)if(fluids[i].role==Role::Liquid){total+=fluids[i].volume;for(int j=0;j<fluids.size();++j)if(parent[j]==i)total-=fluids[j].volume;}
    if(total<=0)for(int i=0;i<fluids.size();++i)if(parent[i]<0)total+=fluids[i].volume;
    const double sigma=toSI(Quantity::Tension,d.units.tension,value(first->tension)),rho=toSI(Quantity::Density,d.units.density,value(first->density)),rhoA=toSI(Quantity::Density,d.units.density,value(ambient->density)),gravity=d.units.system!="dimensionless"||d.gravity.bond.isEmpty()?value(d.gravity.magnitude):std::fabs(value(d.gravity.bond));
    out.scales=designScales(d,sigma,rho,rhoA,gravity,total,value);
    if(!(sigma>0&&out.scales.L0>0)||!std::isfinite(out.scales.L0)){out.errors.append("invalid multiphase scales");return out;}
    out.model=Authoring::ModelDocument::linearSoapFilm();out.program=Authoring::ProgramDocument::empty();out.provenance="// evolver-fluid-design "+d.id+" sha256 "+d.sha256Hex();
    InterfaceMeshCache cache;QHash<QString,Id> vertexIds,edgeIds,facetIds;QHash<Id,int> facetOwner,vertexAt,edgeAt,facetAt;QMap<Id,Id> negated;QVector<Id> bodyGravity;QVector<QVector<Id>> bodyGradient;QVector<Authoring::ProgramDocument> programs;QVector<ShapeTarget> shapeTargets;
    QVector<bool> supported(fluids.size(),false);QVector<QSet<int>> neighbours(fluids.size());
    QVector<Authoring::Statement> prismGapTail;
    bool prismOrders=false;int integralOrder1D=0;
    auto twin=[&](const Id &id)->Id{if(negated.contains(id))return negated[id];int index=-1;for(int i=0;i<out.model.methodInstances.size();++i)if(out.model.methodInstances[i].authorId==id)index=i;if(index<0)return id;
        const auto original=out.model.methodInstances[index];if(original.method!="edge_vector_integral"&&original.method!="facet_vector_integral")return id;
        auto copy=original;copy.authorId=Authoring::newAuthorId();copy.name=methodName(original.name,"_negated");for(auto &component:copy.vectorIntegrand)component="-("+component+")";out.model.methodInstances.append(copy);
        for(auto &q:out.model.quantities)for(const auto &m:q.methods)if(m.reference==id){auto method=m;method.reference=copy.authorId;q.methods.append(method);break;}
        negated[id]=copy.authorId;return copy.authorId;};
    // FIX-087 (N3): a pair tension uses the same reference as body tensions, the study sigma0
    // (the first liquid in SI, 1 in dimensionless units, D-186), never the first liquid itself.
    auto interfaceTension=[&](int a,int b)->QString{const auto fa=d.feature(fluids[a].feature)->fluid,fb=d.feature(fluids[b].feature)->fluid;double tension=NAN;
        for(const auto &t:d.tensions)if((t.a==fa&&t.b==fb)||(t.a==fb&&t.b==fa))tension=toSI(Quantity::Tension,d.units.tension,value(t.tension));
        const QString n=identifier("tension_"+name(d.fluid(fa)->name)+"_"+name(d.fluid(fb)->name));
        if(!(tension>0)){const auto error="positive interface tension required between "+d.feature(fluids[a].feature)->name+" and "+d.feature(fluids[b].feature)->name;if(!out.errors.contains(error))out.errors.append(error);return n;}
        bool exists=false;for(const auto &p:out.model.parameters)exists|=p.name==n;if(!exists){Authoring::Parameter p;p.authorId=Authoring::newAuthorId();p.name=n;p.value=num(tension/out.scales.sigma0);out.model.parameters.append(p);}return n;};
    auto setInterface=[&](Authoring::Facet &f,int a,int b){const auto tension=interfaceTension(a,b);f.properties.density=tension;
        f.properties.quantities.removeIf([&](const Id &id){for(const auto &i:out.model.methodInstances)if(i.authorId==id)return i.name.startsWith("tension_update_");return false;});
        const QString instanceName=methodName("update_"+tension,"_instance");Id id;for(const auto &i:out.model.methodInstances)if(i.name==instanceName)id=i.authorId;
        if(id.isEmpty()){Authoring::MethodInstance i;i.authorId=Authoring::newAuthorId();i.name=instanceName;i.method="facet_scalar_integral";i.scalarIntegrand=tension+"-("+num(value(out.model.parameters[0].value))+ ")";
            for(const auto &p:out.model.parameters)if(p.name==tension)i.scalarIntegrand=tension+"-("+p.value+")";
            out.model.methodInstances.append(i);Authoring::Quantity q;q.authorId=Authoring::newAuthorId();q.name="update_"+tension;q.role="energy";Authoring::QuantityMethod m;m.inlineInstance=false;m.reference=i.authorId;q.methods={m};out.model.quantities.append(q);id=i.authorId;}
        if(!f.properties.quantities.contains(id))f.properties.quantities.append(id);
    };
    const double weld=out.scales.L0*1e-10;auto key=[&](Vec3 p){return QString::number(qRound64(p.x/weld))+","+QString::number(qRound64(p.y/weld))+","+QString::number(qRound64(p.z/weld));};
    double meshLength=INFINITY;for(const auto &s:fluids){const auto f=d.feature(s.feature);QString why;auto h=evaluator.length(f->meshLength.isEmpty()?d.mesh.targetLength:f->meshLength,&why);if(!h||!(*h>0))out.errors.append(why.isEmpty()?"target edge length must be positive":why);else meshLength=qMin(meshLength,*h);}
    if(!out.errors.isEmpty())return out;
    for(int bi=0;bi<fluids.size();++bi){auto one=d;one.features.removeIf([&](const Feature &f){return (f.role==Role::Liquid||f.role==Role::Gas)&&f.id!=fluids[bi].feature&&!fluids[bi].joined.contains(f.id);});
        for(auto &f:one.features)if(f.id==fluids[bi].feature)f.meshLength=num(fromSI(Quantity::Length,d.units.length,meshLength));
        auto s=generateOne(one,options,&out.scales,&cache,"_"+QString::number(bi+1),true,&d,&evaluated);out.errors+=s.errors;out.warnings+=s.warnings;if(!s.errors.isEmpty())return out;
        // N3 step 3: a direct dimensionless Bond gives each body its own base, Bo times its own
        // tension (bodyBond). The ramp has one fluid_bond, so refer every body to the first
        // liquid's base and fold the tension ratio into the body's load ratio. Then ratio*base
        // equals the requested load for every body, not only the last, and the ramp target is
        // continuous at the base. SI bases do not depend on tension and stay unchanged.
        if(s.bodyBondLoads.contains("1")) {
            auto load=s.bodyBondLoads.value("1");double base=s.requestedBaseBond;
            if(d.units.system=="dimensionless"&&!d.gravity.bond.isEmpty()) {
                const auto bodyFluid=d.fluid(d.feature(fluids[bi].feature)->fluid);
                const double ratio=toSI(Quantity::Tension,d.units.tension,value(bodyFluid->tension))/sigma;
                if(!(ratio>0)||!std::isfinite(ratio)){out.errors.append("load ramp tension ratios must be finite and positive");return out;}
                load.ratio*=ratio;base/=ratio;
            }
            if(!out.bodyBondLoads.isEmpty()&&std::fabs(base-out.requestedBaseBond)>1e-12*std::max(1.0,std::fabs(base))){out.errors.append("bodies disagree on the load ramp base Bond");return out;}
            if(out.bodyBondLoads.isEmpty())out.requestedBaseBond=base;
            out.bodyBondLoads[QString::number(bi+1)]=load;
        }
        // The combined study keeps the reporting gap constant, which the stability and critical
        // point probes read; the per-body program tails below already must agree on it.
        if(s.gapConstant!=0)out.gapConstant=s.gapConstant;
        out.runtimeParameters.unite(s.runtimeParameters);
        supported[bi]=!s.wallConstraintName.isEmpty()||!s.model.boundaries.isEmpty()||!s.containers.isEmpty();
        if(bi==0)out.model.settings=s.model.settings;
        if(s.model.settings.physicalSettings.contains("gap_constant")) {
            const auto evolve=s.model.settings.physicalSettings.value("gap_constant");
            if(!prismGapTail.isEmpty()&&out.model.settings.physicalSettings.value("gap_constant")!=evolve)
                out.errors.append("prism contacts must share gap_evolve");
            out.model.settings.physicalSettings["gap_constant"]=evolve;
            for(const auto &statement:s.program.statements)if(statement.kind==Authoring::Statement::Kind::Command) {
                const auto tail=statement.body.mid(statement.body.size()-2);
                if(!prismGapTail.isEmpty()&&prismGapTail.first().expression!=tail.first().expression)
                    out.errors.append("prism contacts must share gap_constant");
                prismGapTail=tail;
            }
        }
        prismOrders|=std::any_of(fluids[bi].faces.cbegin(),fluids[bi].faces.cend(),[](const Face &f){return f.surface.type==SurfaceType::Prism;});
        integralOrder1D=qMax(integralOrder1D,s.model.settings.integralOrder1D.toInt());
        out.model.settings.metricView.interpBdryParam |= s.model.settings.metricView.interpBdryParam;
        if(s.model.settings.physicalSettings.contains("pressure"))out.model.settings.physicalSettings["pressure"]=s.model.settings.physicalSettings["pressure"];
        for(const auto &p:s.model.parameters){bool exists=false;for(const auto &q:out.model.parameters)if(p.name==q.name){exists=true;if(p.name=="fluid_ambient_pressure"&&p.value!=q.value)out.errors.append("ideal-gas bodies must share the same ambient pressure");}if(!exists)out.model.parameters.append(p);}
        out.model.methodInstances+=s.model.methodInstances;out.model.quantities+=s.model.quantities;
        Id gravityId;for(const auto &i:s.model.methodInstances)if(i.name.startsWith("gravity_")&&i.method=="facet_vector_integral")gravityId=i.authorId;bodyGravity.append(gravityId);
        QVector<Id> gradientIds;for(const auto &i:s.model.methodInstances)for(const QString prefix:{"ggrad_","centrifugal_"})if(i.name.startsWith(prefix)&&!i.name.startsWith(prefix+"reference_")&&i.method=="facet_vector_integral")gradientIds.append(i.authorId);bodyGradient.append(gradientIds);
        if(bi==0) out.omega=s.omega;
        QMap<Id,Id> declarations;
        QMap<QString, QString> boundaryLabels;
        for(auto c:s.model.constraints){Id id;for(const auto &old:out.model.constraints)if(old.formula==c.formula&&old.global==c.global&&old.nonnegative==c.nonnegative&&old.nonpositive==c.nonpositive&&old.integrands.content==c.integrands.content&&old.integrands.energy==c.integrands.energy)id=old.authorId;
            if(id.isEmpty()){c.sourceLabel=QString::number(out.model.constraints.size()+1);out.model.constraints.append(c);id=c.authorId;}declarations[c.authorId]=id;}
        mergeFreeBodyGeometry(out, s, declarations);
        for (auto b : s.model.boundaries) {
            const QString oldLabel = b.sourceLabel;
            b.sourceLabel = QString::number(out.model.boundaries.size() + 1);
            boundaryLabels[oldLabel] = b.sourceLabel;
            out.model.boundaries.append(b);
        }
        for(auto i=s.wallConstraintName.cbegin();i!=s.wallConstraintName.cend();++i)for(const auto &c:s.model.constraints)if(c.sourceLabel==i.value())out.wallConstraintName[i.key()]=out.model.constraint(declarations[c.authorId])->sourceLabel;
        for (auto w : s.reportWalls) {
            const auto label = w.label;
            const auto guard = w.guard;
            const auto corners = w.corners;
            for (const auto &c : s.model.constraints) {
                for (int i = 0; i < corners.size(); ++i)
                    if (corners[i] == c.sourceLabel)
                        w.corners[i] = out.model.constraint(declarations[c.authorId])->sourceLabel;
                if (w.boundaries.isEmpty() && c.sourceLabel == label)
                    w.label = out.model.constraint(declarations[c.authorId])->sourceLabel;
                if (c.sourceLabel == guard)
                    w.guard = out.model.constraint(declarations[c.authorId])->sourceLabel;
            }
            for (auto &boundary : w.boundaries) {
                for (const auto &old : s.model.boundaries) {
                    if (old.sourceLabel != boundary)
                        continue;
                    boundary = out.model.boundary(old.authorId)->sourceLabel;
                    break;
                }
            }
            if (!w.boundaries.isEmpty())
                w.label = w.boundaries.first();
            w.body = QString::number(bi + 1);
            out.reportWalls.append(w);
        }
        out.bodyNames[QString::number(bi+1)]=d.feature(fluids[bi].feature)->name;
        out.bodyFeatures[QString::number(bi+1)]=fluids[bi].feature;
        out.bodyFeatureMembers[QString::number(bi+1)]=s.bodyFeatureMembers.value("1");
        auto remap=[&](auto &properties){for(auto &c:properties.constraints)c=declarations.value(c,c);};
        QHash<Id,Id> vertices,edges,facets;QHash<Id,bool> edgeReverse,facetReverse;
        for(auto v:s.model.vertices){remap(v.properties);Vec3 p{v.coordinates.value(0).toDouble()*out.scales.L0,v.coordinates.value(1).toDouble()*out.scales.L0,v.coordinates.value(2).toDouble()*out.scales.L0};
            if (s.boundaryVertexPositions.contains(v.authorId))
                p = s.boundaryVertexPositions.value(v.authorId);
            const auto k=key(p);
            const bool parameterWallVertex = s.boundaryVertexPositions.contains(v.authorId);
            if (vertexIds.contains(k) && (parameterWallVertex || out.boundaryVertexPositions.contains(vertexIds[k]))) {
                // An edge/vertex has only one boundary tuple. Welding would lose
                // the second body's membership and oriented boundary integrands.
                out.errors.append("Boundary walls cannot compose shared contact vertices; use Exact or Level-set walls");
                return out;
            }
            if (parameterWallVertex)
                out.boundaryVertexPositions[v.authorId] = p;
            if(!vertexIds.contains(k)){v.sourceLabel=QString::number(out.model.vertices.size()+1);vertexIds[k]=v.authorId;vertexAt[v.authorId]=int(out.model.vertices.size());out.model.vertices.append(v);}else{auto &old=out.model.vertices[vertexAt[vertexIds[k]]];for(auto c:v.properties.constraints)if(!old.properties.constraints.contains(c))old.properties.constraints.append(c);}
            vertices[v.authorId]=vertexIds[k];}
        for(auto e:s.model.edges){const auto original=e.authorId;e.tail=vertices[e.tail];e.head=vertices[e.head];remap(e.properties);QStringList ends{e.tail,e.head};ends.sort();const auto k=ends.join("/");
            if(!edgeIds.contains(k)){e.sourceLabel=QString::number(out.model.edges.size()+1);edgeIds[k]=e.authorId;edgeAt[e.authorId]=int(out.model.edges.size());out.model.edges.append(e);edgeReverse[original]=false;}
            else{auto &old=out.model.edges[edgeAt[edgeIds[k]]];const bool reverse=e.tail!=old.tail;edgeReverse[original]=reverse;for(auto c:e.properties.constraints)if(!old.properties.constraints.contains(c))old.properties.constraints.append(c);for(auto id:e.properties.quantities){if(reverse)id=twin(id);if(!old.properties.quantities.contains(id))old.properties.quantities.append(id);}}
            edges[original]=edgeIds[k];}
        for(auto f:s.model.facets){const auto original=f.authorId;remap(f.properties);QStringList boundary;
            for(auto &r:f.boundary){r.reversed^=edgeReverse[r.target];r.target=edges[r.target];boundary.append(r.target);}boundary.sort();const auto k=boundary.join("/");
            if(!facetIds.contains(k)){f.sourceLabel=QString::number(out.model.facets.size()+1);facetIds[k]=f.authorId;facetOwner[f.authorId]=bi;facetAt[f.authorId]=int(out.model.facets.size());out.model.facets.append(f);facetReverse[original]=false;}
            else{auto &old=out.model.facets[facetAt[facetIds[k]]];bool reverse=false;for(auto r:old.boundary)if(r.target==f.boundary[0].target)reverse=r.reversed!=f.boundary[0].reversed;
                if(!reverse)out.errors.append("coincident fluids have the same outward orientation");
                facetReverse[original]=reverse;
                for(auto id:f.properties.quantities)if(id==gravityId)old.properties.quantities.append(reverse?twin(id):id);
                for (const auto &id : f.properties.constraints)
                    if (!old.properties.constraints.contains(id))
                        old.properties.constraints.append(id);
                setInterface(old,facetOwner[old.authorId],bi);}
            if(facetIds.contains(k)&&facetOwner[facetIds[k]]!=bi){const int owner=facetOwner[facetIds[k]];neighbours[bi].insert(owner);neighbours[owner].insert(bi);}
            facets[original]=facetIds[k];}
        auto body=s.model.bodies[0];body.sourceLabel=QString::number(bi+1);for(auto &r:body.boundary){r.reversed^=facetReverse[r.target];r.target=facets[r.target];}out.model.bodies.append(body);
        if(probes.contains(fluids[bi].feature)&&body.targetVolume){const auto fluid=d.fluid(d.feature(fluids[bi].feature)->fluid);const auto parameter=identifier("volume_"+name(fluid->name)+"_"+QString::number(bi+1));for(const auto &p:s.model.parameters)if(p.name==parameter)shapeTargets<<ShapeTarget{body.sourceLabel,parameter,body.targetVolume->toDouble(),p.value.toDouble()};}
        out.energyConstant+=s.energyConstant;for(auto i=s.gravityConstants.cbegin();i!=s.gravityConstants.cend();++i)out.gravityConstants[i.key()]+=i.value();
        for(auto i=s.gradientConstants.cbegin();i!=s.gradientConstants.cend();++i)out.gradientConstants[i.key()]+=i.value();
        for(auto &statement:s.program.statements)for(auto &operation:statement.body)if(operation.actionId=="mesh.refine_selected"){
            const auto selector=operation.arguments.value("selector");for(const auto &c:s.model.constraints)if(selector=="edge where on_constraint "+c.sourceLabel)operation.arguments["selector"]="edge where on_constraint "+out.model.constraint(declarations[c.authorId])->sourceLabel;
            const QRegularExpression boundaryPattern("\\bon_boundary ([0-9]+)\\b");
            auto matches = boundaryPattern.globalMatch(selector);
            QString amended;
            int end = 0;
            while (matches.hasNext()) {
                const auto match = matches.next();
                amended += selector.mid(end, match.capturedStart() - end);
                amended += "on_boundary " + boundaryLabels.value(match.captured(1), match.captured(1));
                end = match.capturedEnd();
            }
            if (end > 0)
                operation.arguments["selector"] = amended + selector.mid(end);
        }
        programs.append(s.program);
    }
    const auto originalBodies=out.model.bodies;
    for(int inner=0;inner<fluids.size();++inner)if(parent[inner]>=0){const int outer=parent[inner];auto &body=out.model.bodies[outer];if(body.targetVolume)body.targetVolume=num(body.targetVolume->toDouble()-fluids[inner].volume/std::pow(out.scales.L0,3));
        neighbours[inner].insert(outer);neighbours[outer].insert(inner);
        body.volconst=num(body.volconst.toDouble()-out.model.bodies[inner].volconst.toDouble());
        for(auto r:originalBodies[inner].boundary){r.reversed=!r.reversed;body.boundary.append(r);if(facetAt.contains(r.target)){auto &f=out.model.facets[facetAt[r.target]];f.properties.quantities.append(r.reversed?twin(bodyGravity[outer]):bodyGravity[outer]);for(const auto &id:bodyGradient[outer])f.properties.quantities.append(r.reversed?twin(id):id);setInterface(f,outer,inner);}}
    }
    out.program=programs[0];
    if(prismOrders)out.model.settings.integralOrder1D=QString::number(integralOrder1D);
    if(d.gravity.enabled&&gravity>0){for(int pass=0;pass<fluids.size();++pass)for(int i=0;i<fluids.size();++i)for(int neighbour:neighbours[i])if(supported[neighbour])supported[i]=true;
        for(int i=0;i<fluids.size();++i)if(!supported[i])out.errors.append(noSupportMessage(d.feature(fluids[i].feature)->name));}
    QVector<Authoring::Statement> contactRefinements;QSet<QString> selectors;std::optional<Authoring::Statement> containerSolver;
    for(const auto &program:programs)for(const auto &statement:program.statements)for(const auto &operation:statement.body)if(operation.actionId=="evolve.conjugate_gradient"&&operation.arguments.value("state")=="off")containerSolver=operation;
    for(const auto &program:programs)for(const auto &statement:program.statements)for(const auto &operation:statement.body)if(operation.actionId=="mesh.refine_selected"&&!selectors.contains(operation.arguments.value("selector"))){selectors.insert(operation.arguments.value("selector"));contactRefinements.append(operation);}
    for(auto &statement:out.program.statements)if(statement.kind==Authoring::Statement::Kind::Command){statement.body.removeIf([](const Authoring::Statement &operation){return operation.actionId=="mesh.refine_selected";});statement.body=contactRefinements+statement.body;}
    if(containerSolver)for(auto &statement:out.program.statements)if(statement.kind==Authoring::Statement::Kind::Command){statement.body.removeIf([](const Authoring::Statement &operation){return operation.actionId=="evolve.conjugate_gradient";});statement.body.prepend(*containerSolver);}
    // Nested generators leave approach toggles to this merged schedule, so
    // the certification toggle cannot be mistaken for the D-165 container reset.
    if(d.study.conjugateGradient)for(auto &statement:out.program.statements)if(statement.kind==Authoring::Statement::Kind::Command) {
        auto toggle=[](const QString &state){Authoring::Statement op;op.authorId=Authoring::newAuthorId();op.kind=Authoring::Statement::Kind::Action;op.actionId="evolve.conjugate_gradient";op.arguments={{"state",state}};return op;};
        statement.body.prepend(toggle("on"));int plain=statement.body.size()-2;
        if(prismOrders)for(int i=1;i<statement.body.size();++i)if(statement.body[i].actionId=="evolve.converge") {
            plain=i-1;Authoring::Statement approach;approach.authorId=Authoring::newAuthorId();approach.kind=Authoring::Statement::Kind::Action;
            approach.actionId="evolve.go";approach.arguments={{"count",QString::number(d.study.iterations)}};statement.body.insert(plain++,approach);break;
        }
        statement.body.insert(plain,toggle("off"));
    }
    if(!prismGapTail.isEmpty())for(auto &statement:out.program.statements)if(statement.kind==Authoring::Statement::Kind::Command) {
        if(statement.body.size()>=2&&statement.body[statement.body.size()-2].internal=="gap_constant")statement.body.resize(statement.body.size()-2);
        statement.body.removeIf([](const Authoring::Statement &operation){return operation.internal=="gap_constant";});
        statement.body+=prismGapTail;
        auto evolve=prismGapTail.first();evolve.authorId=Authoring::newAuthorId();evolve.expression=out.model.settings.physicalSettings.value("gap_constant");statement.body.prepend(evolve);
    }
    shapeRamps(out,shapeTargets);
    freeBodyBudget(out);
    for(const auto &diagnostic:out.model.validate())if(diagnostic.severity==Authoring::Diagnostic::Error)out.errors.append(diagnostic.message);
    return out;
}
static GeneratedStudy generateEffective(const FluidDesign &d,const GenerateOptions &options) {
    if(d.study.solver!="gradient") {
        auto why=solverConflict(d.study);if(why.isEmpty())why=solverReservedParameter(d);
        if(!why.isEmpty()){GeneratedStudy refused;refused.errors.append(why);return refused;}
    }
    if(d.study.fixedScaleWindow&&(d.study.conjugateGradient||d.study.hessianInterleave)) {
        GeneratedStudy refused;refused.errors.append("study fixed_scale_window cannot be combined with conjugate_gradient or hessian_interleave");return refused;
    }
    if(d.study.hessianInterleave||d.study.fixedScaleWindow) {
        GeneratedStudy refused;
        if(d.study.fixedScaleWindow)for(const auto &p:d.parameters)if(p.name.startsWith("fluid_window_",Qt::CaseInsensitive)||p.name.compare("fluid_relax_converged",Qt::CaseInsensitive)==0) {
            refused.errors.append("fixed_scale_window reserves fluid_window_* and fluid_relax_converged parameters");return refused;
        }
        if(d.study.conjugateGradient) {
            refused.errors.append("study hessian_interleave cannot be combined with conjugate_gradient");return refused;
        }
        // Check the feature graph before joins or specialized generators can
        // silently ignore the option. Expressions use the same evaluator as
        // geometry; spherical support is exact, not a proximity tolerance.
        const Feature *gas=nullptr,*wall=nullptr;int active=0;
        for(const auto &f:d.features)if(!f.suppressed) {
            ++active;
            if(f.role==Role::Gas&&f.kind==FeatureKind::Sphere&&f.gasModel=="fixed_volume"&&f.dims.value("seed_mesh").isEmpty())gas=&f;
            if(f.role==Role::Wall&&f.kind==FeatureKind::DomedTank&&f.variableOffset.isEmpty())wall=&f;
        }
        Evaluator evaluator(d);
        const bool spherical=wall&&evaluator.length(wall->dims.value("length"),nullptr)==std::optional<double>(0)
            &&evaluator.value(wall->dims.value("low_aspect"),nullptr)==std::optional<double>(1)
            &&evaluator.value(wall->dims.value("high_aspect"),nullptr)==std::optional<double>(1);
        if(active!=2||!gas||!spherical||!d.sweep.body.isEmpty()) {
            refused.errors.append(QString(d.study.fixedScaleWindow?"fixed_scale_window":"hessian_interleave")+" requires one fixed-volume spherical gas body and one spherical zero-length DomedTank wall without a sweep or variable offset");return refused;
        }
    }
    if (zeroVaneDesign(d)) {
        if(d.study.conjugateGradient) {
            GeneratedStudy refused;refused.errors.append("conjugate_gradient is not available for Zero (vane) studies");return refused;
        }
        auto study = generateZeroVanes(d, options);
        // Measured on the W4 ring: solve crushes facets against the vanes (D-284).
        if(d.study.solver=="newton")study.warnings.append("Zero (vane) studies keep their gradient schedule; the Newton solver does not apply");
        study.warnings += experimentalWallWarnings(d);
        return study;
    }
    const auto unresolved = appliesToErrors(d) + seedMeshErrors(d);
    if (!unresolved.isEmpty()) {
        GeneratedStudy refused;
        refused.errors = unresolved;
        return refused;
    }
    bool films = false;
    bool volumes = false;
    for (const auto &feature : d.features) {
        if (feature.suppressed)
            continue;
        films |= feature.role == Role::Film;
        volumes |= feature.role == Role::Liquid || feature.role == Role::Gas;
    }
    // Task 62a (C1, I1): every Generate with an experimental wall says so.
    const auto experimental = experimentalWallWarnings(d);
    if (films) {
        auto filmStudy = generateFilms(d);
        filmStudy.warnings += experimental;
        return filmStudy;
    }
    if (std::any_of(d.features.cbegin(), d.features.cend(), [](const Feature &f) {
        return !f.suppressed && f.role == Role::BoundaryCurve;
    })) {
        GeneratedStudy refused;
        refused.errors.append(volumes ? "Boundary-curve role requires a film-only study" : "no film to generate");
        return refused;
    }
    auto s=generateBodies(d,options);
    canonicalFreeBodyGeometry(s,d);
    addBodyMoments(s);
    obstacleSolveHooks(s);
    integrateSweepProcedures(s,d);
    s.warnings += experimental;
    if(s.errors.isEmpty()) {
        // Reports use one numeric wall identity across the engine's separate
        // constraint and boundary namespaces. Preserve old constraint labels.
        int nextLabel = 1;
        for (const auto &wall : s.reportWalls) {
            if (wall.boundaries.isEmpty())
                nextLabel = std::max(nextLabel, wall.label.toInt() + 1);
        }
        for (auto &wall : s.reportWalls) {
            if (!wall.boundaries.isEmpty())
                wall.label = QString::number(nextLabel++);
        }
        // R-53: existing designs keep their report bytes.
        s.reportFreeArea=!d.reportScales.isDefault()||std::any_of(d.features.cbegin(),d.features.cend(),[](const Feature &f){return !f.suppressed&&f.kind==FeatureKind::FluidShape;});
        if(!d.reportScales.isDefault()) {
            QString why;const auto length=reportScaleLength(d,&why);
            if(length){s.reportLength=*length;s.reportLabel=d.reportScales.label;}else s.errors.append("report scale: "+why);
        }
        auto imported=Authoring::importProgramText(reportProcedureText(s).toUtf8());
        if(imported.valid) {
            // The report is imported separately from the generated obstacle
            // procedures. Bind its calls to the existing Program identities.
            std::function<void(Authoring::Statement &)> bindCalls = [&](auto &statement) {
                if (statement.kind == Authoring::Statement::Kind::Call && !statement.callee.isEmpty()) {
                    const auto callable = s.program.variableNamed(statement.callee);
                    if (callable && callable->role == "procedure") {
                        statement.variable = callable->authorId;
                        statement.callee.clear();
                    }
                }
                for (auto list : {&statement.body, &statement.elseBody, &statement.init, &statement.step})
                    for (auto &child : *list)
                        bindCalls(child);
            };
            for (auto &statement : imported.program.statements)
                bindCalls(statement);
            s.program.variables+=imported.program.variables;
            s.program.statements+=imported.program.statements;
        }
        else for(const auto &diagnostic:imported.diagnostics)s.errors.append("fluid report import: "+diagnostic.message);
    }
    return s;
}
GeneratedStudy generate(const FluidDesign &stored,const GenerateOptions &options) {
    // D-224: GUI graphics and headless callers can have different x87 modes.
    // Generate in one arithmetic environment and leave the caller untouched.
    struct ArithmeticScope {
        std::fenv_t previous;bool saved;
        ArithmeticScope():saved(std::fegetenv(&previous)==0) {
            if(!saved)return;
            std::fesetround(FE_TONEAREST);
#if defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
            unsigned short word;asm volatile("fnstcw %0":"=m"(word));
            word=(word&~0x0300u)|0x0300u; // full long-double significand
            asm volatile("fldcw %0"::"m"(word));
#endif
        }
        ~ArithmeticScope(){if(saved)std::fesetenv(&previous);}
    } arithmetic;
    const auto health=designChecks(stored);GeneratedStudy blocked;QStringList healthWarnings;
    for(const auto &check:health){if(check.severity==DesignCheck::Error)blocked.errors<<check.message;else if(check.severity==DesignCheck::Warning&&!healthWarnings.contains(check.message))healthWarnings<<check.message;}
    if(!blocked.errors.isEmpty()){blocked.warnings=healthWarnings;return blocked;}
    Authoring::ScopedGeneratedAuthorIds authorIds("fluid-generator-v1:"+stored.sha256Hex().toLatin1()+(options.closeWettedFaces?":closed":":open"));
    auto design = stored;
    design.units = effectiveUnits(stored.units);
    const auto model=stored.acceleration.model.isEmpty()?(stored.gravity.enabled?QString("uniform"):QString("off")):stored.acceleration.model;
    if(!stored.acceleration.model.isEmpty()) {
        design.gravity.enabled=model=="uniform" || model=="both";
        if(!design.gravity.enabled) { design.gravity.magnitude="0"; design.gravity.direction={"0","0","-1"}; design.gravity.bond.clear(); }
    }
    const bool gradient=model=="gradient" || model=="both";
    if(gradient && std::any_of(design.features.cbegin(),design.features.cend(),[](const Feature &f) { return !f.suppressed && f.role==Role::Film; })) {
        GeneratedStudy refused; refused.errors.append("gravity gradient requires a volumetric fluid body"); return refused;
    }
    const auto spin=spinField(stored);
    if(stored.acceleration.spin.enabled) {
        GeneratedStudy refused;
        if(!spin.error.isEmpty())refused.errors.append(spin.error);
        else if(spin.active&&!SpinQualified&&!options.unqualifiedSpin)refused.errors.append("Steady spin: "+spinNotice());
        else if(spin.active&&zeroVaneDesign(design))refused.errors.append("Steady spin is not available for Zero (vane) studies");
        else if(spin.active&&std::any_of(design.features.cbegin(),design.features.cend(),[](const Feature &f){return !f.suppressed&&f.role==Role::Film;}))
            refused.errors.append("Steady spin requires a volumetric fluid body");
        if(!refused.errors.isEmpty())return refused;
    }
    auto study = generateEffective(design, options);
    for(const auto &warning:healthWarnings)if(!study.warnings.contains(warning))study.warnings<<warning;
    study.accelerationModel=model; study.coefficient=stored.acceleration.coefficient; study.tidal=stored.acceleration.tidal;
    study.provenance = "// evolver-fluid-design " + stored.id + " sha256 " + stored.sha256Hex();
    if(spin.active)study.provenance+=QString("\n// steady spin: omega %1 rad/s about axis (%2, %3, %4) through (%5, %6, %7) m, energy density -(1/2)*rho*omega^2*r^2%8")
        .arg(num(spin.omega),num(spin.axis.x),num(spin.axis.y),num(spin.axis.z),num(spin.origin.x),num(spin.origin.y),num(spin.origin.z))
        .arg(SpinQualified?"":"\n// UNQUALIFIED: "+spinNotice());
    if (std::any_of(stored.features.cbegin(), stored.features.cend(), [](const Feature &feature) {
        return !feature.suppressed && !feature.dims.value("seed_mesh").isEmpty();
    }))
        study.provenance += "\n// explicit volume-matched cube/box/ring seed; Sphere is the initial-shape proxy";
    return study;
}
QByteArray emitDatafile(const GeneratedStudy &s) {
    if(!s.errors.isEmpty())return {};
    Authoring::ProgramEmission emission;return s.provenance.toUtf8()+"\n"+s.program.emitDatafile(s.model,&emission);
}
}
