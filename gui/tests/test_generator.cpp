#include "unit.h"
#include "fluid/generator.h"
#include "fluid/geometry.h"
#include "fluidfixture.h"
using namespace Fluid;
UNIT_SUITE(fluidGas) {
    auto d=FluidDesign::empty();d.gravity.enabled=false;d.mesh.targetLength="0.1";
    auto gas=d.fluids[1];gas.id=Authoring::newAuthorId();gas.name="Gas";gas.density="1";d.fluids.append(gas);
    Feature bubble;bubble.id=Authoring::newAuthorId();bubble.name="Bubble";bubble.role=Role::Gas;bubble.fluid=gas.id;bubble.kind=FeatureKind::Sphere;bubble.dims={{"radius","0.3"},{"ambient_pressure","101325"}};d.features={bubble};
    auto fixed=generate(d);u.check(fixed.errors.isEmpty()&&fixed.model.bodies.size()==1&&fixed.model.bodies[0].targetVolume.has_value(),"fixed-volume bubble generates and validates");
    d.features[0].gasModel="ideal_gas";auto ideal=generate(d);
    u.check(ideal.errors.isEmpty(),"ideal gas generates: "+ideal.errors.join("; "));
    u.check(ideal.model.bodies.size()==1&&!ideal.model.bodies[0].targetVolume&& !ideal.model.bodies[0].pressure.isEmpty(),"ideal gas prescribed ambient pressure, no target");
    u.check(emitDatafile(ideal).toUpper().contains("PRESSURE "),"ideal gas PRESSURE header emitted");
    d.features[0].gasModel="unknown";u.check(!generate(d).errors.isEmpty(),"unknown gas model refused");
    d.features[0].gasModel="fixed_volume";d.features[0].origin.z="0.5";d.features[0].dims["radius"]="0.1";d.mesh.targetLength="0.04";d.gravity.enabled=true;
    Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.kind=FeatureKind::CylinderTank;tank.role=Role::Wall;tank.dims={{"radius","1"},{"height","3"},{"wall","0.1"}};d.features.prepend(tank);
    const auto fill=tankFill(d,tank.id,d.fluids[1].id,"1",false,nullptr);if(fill)d.features.insert(1,*fill);
    d.tensions={{d.fluids[1].id,gas.id,"72.75"}};
    const auto buoyant=generate(d);u.check(buoyant.errors.isEmpty(),"nested gas supported by filled tank: "+buoyant.errors.join("; "));
    bool negative=false;for(const auto &p:buoyant.model.parameters)if(p.name.startsWith("bond_Gas"))negative=p.value.toDouble()<0;
    u.check(negative,"gas owns negative Bond parameter for buoyancy");
}
UNIT_SUITE(fluidMultiphase) {
    auto d=FluidDesign::empty();d.gravity.enabled=false;d.mesh.targetLength="0.2";
    auto fluid=d.fluids[1];fluid.id=Authoring::newAuthorId();fluid.name="Oil";d.fluids.append(fluid);
    Feature a;a.id=Authoring::newAuthorId();a.name="Left";a.fluid=d.fluids[1].id;a.dims={{"width","1"},{"depth","1"},{"height","1"}};
    auto b=a;b.id=Authoring::newAuthorId();b.name="Right";b.fluid=fluid.id;b.origin.x="1";
    d.features={a,b};d.tensions={{a.fluid,b.fluid,"30"}};auto s=generate(d);
    u.check(s.errors.isEmpty(),"coincident boxes: "+s.errors.join("; "));
    u.check(s.model.bodies.size()==2,"two bodies");
    int shared=0;bool reversed=true,tension=true;
    if(s.model.bodies.size()==2)for(auto x:s.model.bodies[0].boundary)for(auto y:s.model.bodies[1].boundary)if(x.target==y.target){++shared;reversed&=x.reversed!=y.reversed;for(const auto &f:s.model.facets)if(f.authorId==x.target)tension&=f.properties.density=="tension_Water_Oil";}
    u.check(shared>0&&reversed&&tension,"one shared interface with opposite body orientation and pair tension");
    bool twin=false;for(const auto &i:s.model.methodInstances)twin|=i.name.contains("negated")&&i.method=="facet_vector_integral";
    u.check(twin,"opposite body gravity uses a negated twin");
    a.kind=b.kind=FeatureKind::Sphere;a.dims={{"radius","1"}};b.dims={{"radius","0.3"}};b.origin={};d.features={a,b};d.mesh.targetLength="0.1";s=generate(d);
    u.check(s.errors.isEmpty()&&s.model.bodies.size()==2,"nested spheres: "+s.errors.join("; "));
    if(s.model.bodies.size()==2){int count=0;for(auto x:s.model.bodies[0].boundary)for(auto y:s.model.bodies[1].boundary)if(x.target==y.target&&x.reversed!=y.reversed)++count;u.check(count==s.model.bodies[1].boundary.size(),"whole inner sphere bounds both bodies");
        u.near(s.model.bodies[0].targetVolume->toDouble()+s.model.bodies[1].targetVolume->toDouble(),4*M_PI*1e-9/3/std::pow(s.scales.L0,3),1e-12,"nested targets partition outer volume");}
    d.features[1].origin.x="0.9";s=generate(d);u.check(s.errors.join(" ").contains("Left")&&s.errors.join(" ").contains("Right"),"intersecting spheres refused naming both features");
}
UNIT_SUITE(fluidContainers) {
    auto d=FluidDesign::empty();d.gravity.enabled=false;d.units.length="m";d.mesh.targetLength="0.2";
    Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.kind=FeatureKind::CylinderTank;tank.role=Role::Wall;tank.dims={{"radius","1"},{"height","3"},{"wall","0.1"}};
    Feature fill;fill.id=Authoring::newAuthorId();fill.name="Fill";fill.kind=FeatureKind::Cylinder;fill.fluid=d.fluids[1].id;fill.dims={{"radius","1"},{"height","1"}};
    d.features={tank,fill};d.angles={{fill.fluid,tank.id,"60"}};
    QString why;const auto fraction=tankFill(d,tank.id,fill.fluid,"1/3",true,&why);
    u.check(fraction&&fraction->kind==FeatureKind::Cylinder&&fraction->origin.z==tank.origin.z,"fill fraction preserves tank interior and placement");
    u.check(!tankFill(d,tank.id,fill.fluid,"1",true,&why)&&why.contains("rim"),"rim fill refused");
    u.check(tankFill(d,tank.id,fill.fluid,"1",false,&why).has_value(),"fill height accepted");
    const auto s=generate(d);u.check(s.errors.isEmpty(),"tank generation: "+s.errors.join("; "));
    if(!s.errors.isEmpty())return;
    const auto floor=s.wallConstraintName.value(tank.id+"/0"),side=s.wallConstraintName.value(tank.id+"/1");
    int floorEdges=0,sideEdges=0;for(const auto &e:s.model.edges)for(const auto &id:e.properties.constraints){const auto c=s.model.constraint(id);if(c&&!c->nonnegative&&!c->nonpositive){floorEdges+=c->sourceLabel==floor;sideEdges+=c->sourceLabel==side;}}
    u.check(floorEdges==0&&sideEdges>0,"fully wetted floor, one side contact loop");
    u.near(s.model.bodies[0].volconst.toDouble(),0,1e-12,"floor corner content independently zero at z=0");
    u.near(s.energyConstant,-0.5*M_PI/std::pow(s.scales.L0,2),1e-12,"floor wetting constant");
    d.features[0].origin.z="2";d.features[1].origin.z="2";const auto shifted=generate(d);
    u.check(shifted.errors.isEmpty(),"translated tank generates");
    if(shifted.errors.isEmpty())u.near(shifted.model.bodies[0].volconst.toDouble(),0,1e-12,"translated corner: floor -2pi/3 plus side +2pi/3 cancel");
    auto corner=sessileDesign(60,false);auto wall=corner.features[0];wall.id=Authoring::newAuthorId();wall.name="Side";wall.rotationAxis={"0","1","0"};wall.rotationDegrees="90";wall.origin.x="-0.5";corner.features.append(wall);
    u.check(generate(corner).errors.join(" ").contains("corner"),"free contact line meeting perpendicular walls refused");
}
UNIT_SUITE(fluidGenerator) {
    auto d=sessileDesign();auto s=generate(d);
    u.check(s.errors.isEmpty(),"sessile generation: "+s.errors.join("; "));
    QStringList validation;for(const auto &v:s.model.validate())if(v.severity==Authoring::Diagnostic::Error)validation.append(v.message);
    u.check(validation.isEmpty(),"author model validates: "+validation.join("; "));
    u.check(s.model.constraints.size()==2,"contact and guard constraints");
    if(s.model.constraints.size()==2){u.check(s.model.constraints[0].integrands.content.size()==3&&!s.model.constraints[0].nonnegative,"two-sided contact has content");u.check(s.model.constraints[1].nonpositive||s.model.constraints[1].nonnegative,"guard one-sided without content");}
    QMap<Id,double> zs;for(const auto &v:s.model.vertices)zs[v.authorId]=v.coordinates[2].toDouble();
    QMap<Id,Authoring::Edge> es;for(const auto &e:s.model.edges)es[e.authorId]=e;
    bool bottom=false;for(const auto &f:s.model.facets){bool all=true;for(const auto &r:f.boundary){auto e=es[r.target];all&=std::fabs(zs[e.tail])<1e-12&&std::fabs(zs[e.head])<1e-12;}bottom|=all;}
    u.check(!bottom,"wetted facets omitted");bool contact=false,instances=true;
    for(const auto &e:s.model.edges)if(!s.model.constraints.isEmpty()&&e.properties.constraints.contains(s.model.constraints[0].authorId)){contact=true;instances&=e.properties.quantities.size()==4;}
    u.check(contact&&instances,"contact edges have four instances");
    if(!s.model.bodies.isEmpty())u.near(s.model.bodies[0].targetVolume->toDouble(),1e-9/std::pow(s.scales.L0,3),1e-12,"target volume scaled");
    s=generate(d,{true});bool wet=false;for(const auto &f:s.model.facets)wet|=f.properties.density=="-tension_Water*cos(theta_Water_Plate*pi/180)";
    u.check(wet,"closed variant has wet facets");bool namedWet=false;for(const auto &i:s.model.methodInstances)namedWet|=i.name.startsWith("wetting_");u.check(!namedWet,"closed variant has no wetting instance");
    auto unsupported=d;unsupported.features.removeFirst();u.check(generate(unsupported).errors.join(" ").contains("no support under gravity"),"unsupported liquid refused");
    for(double theta:{0,180}){d.angles[0].degrees=QString::number(theta);u.check(generate(d).errors.join(" ").contains("strictly between"),"contact angle limits");}
    for(double theta:{5,175}){d.angles[0].degrees=QString::number(theta);auto g=generate(d);u.check(g.errors.isEmpty()&&!g.warnings.isEmpty(),"near-limit contact angle warning");}
    d=sessileDesign();d.features[0].kind=FeatureKind::Sphere;d.features[0].dims={{"radius","10"}};
    u.check(!generate(d).errors.isEmpty(),"unsupported floating drop still refused");
}

UNIT_SUITE(fluidCurvedGenerator) {
    auto d=sphereDropDesign();auto sphere=generate(d);u.check(sphere.errors.isEmpty(),"sphere drop: "+sphere.errors.join("; "));
    bool curved=false;for(const auto &c:sphere.model.constraints)curved|=c.formula.contains("^2")&&!c.nonnegative&&!c.nonpositive;u.check(curved,"sphere constraint generated");
    if(!sphere.model.constraints.isEmpty())for(const auto &v:sphere.model.vertices)if(v.properties.constraints.contains(sphere.model.constraints[0].authorId)) {
        const double x=v.coordinates[0].toDouble(),y=v.coordinates[1].toDouble(),z=v.coordinates[2].toDouble()+std::sqrt(3)*0.001/sphere.scales.L0,R=0.002/sphere.scales.L0;
        u.near(x*x+y*y+z*z-R*R,0,1e-12,"initial sphere contact residual");
    }
    auto wide=d;wide.features[1].dims["support_radius"]="1";u.check(generate(wide).errors.join(" ").contains("hemisphere"),"hemisphere-wide wetted support refused");
    auto convex=d;convex.features[0].convex=true;auto c=generate(convex);u.check(!c.model.constraints.isEmpty()&&c.model.constraints[0].convex&&!c.model.constraints[1].convex,"convex on contact only");
    for(const auto &order:QStringList{"quadratic","lagrange"}){auto high=sessileDesign();high.mesh.order=order;auto s=generate(high);u.check(s.errors.isEmpty(),"higher order "+order+": "+s.errors.join("; "));}
    auto bridge=generate(bridgeDesign());u.check(bridge.errors.isEmpty(),"bridge: "+bridge.errors.join("; "));u.check(bridge.wallConstraintName.size()==2,"two bridge contact loops");
    auto corner=sessileDesign();corner.features[0].dims["width"]="1";
    u.check(generate(corner).errors.join(" ").contains("contact line on Plate meets the corner with Plate"),"contact reaching another face of the same wall refused");
    auto pinned=generate(bridgeDesign(true));u.check(pinned.errors.isEmpty(),"pinned column: "+pinned.errors.join("; "));u.check(pinned.model.boundaries.size()==2&&pinned.model.constraints.isEmpty(),"two boundaries, no constraints");
    if(!pinned.model.bodies.isEmpty())u.near(pinned.model.bodies[0].volconst.toDouble(),2.5132741228718345*M_PI*1e-9/3/std::pow(pinned.scales.L0,3),1e-12,"top disk symmetric content constant");
    auto gravityColumn=bridgeDesign(true);gravityColumn.gravity.enabled=true;auto g=generate(gravityColumn);
    const double r=0.001/g.scales.L0,h=0.0025132741228718345/g.scales.L0;
    u.near(g.gravityConstants.value("bond_Water"),M_PI*r*r*h*h/2,1e-12,"top disk gravity constant independently integrated");
    auto pinnedPlate=sessileDesign(60,false);pinnedPlate.features[1].kind=FeatureKind::SphericalCap;pinnedPlate.features[1].dims={{"base_radius","1"},{"height","1"}};
    Feature rim;rim.id=Authoring::newAuthorId();rim.name="Rim";rim.kind=FeatureKind::Ring;rim.role=Role::PinnedEdge;rim.dims={{"radius","1"}};pinnedPlate.features.append(rim);
    const auto p=generate(pinnedPlate);bool exclusive=true;for(const auto &v:p.model.vertices)if(!v.properties.boundary.isEmpty())exclusive&=v.properties.constraints.isEmpty();for(const auto &e:p.model.edges)if(!e.properties.boundary.isEmpty())exclusive&=e.properties.constraints.isEmpty()&&e.properties.quantities.isEmpty();
    u.check(p.errors.isEmpty()&&exclusive,"pinned contact has exclusive boundary membership and no duplicate wall integrals");
    const auto lines=generate(polygonPinDesign());u.check(lines.errors.isEmpty(),"pinned sketch lines generate: "+lines.errors.join("; "));
    u.check(lines.model.boundaries.size()==8&&lines.model.constraints.isEmpty(),"eight straight boundaries, no wall constraints");
    int fixed=0,sliding=0;for(const auto &v:lines.model.vertices)if(!v.properties.boundary.isEmpty()){if(v.properties.fixed)++fixed;else ++sliding;}
    u.check(fixed==8&&sliding>0,"polygon corners fixed and line interiors slide");
    if(!lines.model.bodies.isEmpty())u.near(lines.model.bodies[0].volconst.toDouble(),1e-9/3/std::pow(lines.scales.L0,3),1e-12,"pinned polygon content constant");
    u.near(lines.gravityConstants.value("bond_Water"),1e-12/2/std::pow(lines.scales.L0,4),1e-12,"pinned polygon gravity constant");
    auto invalid=polygonPinDesign();invalid.sketches[0].raw["constraints"]=QJsonArray{QJsonObject{{"kind","distance"}}};
    u.check(generate(invalid).errors.join(" ").contains("FM5 solver"),"unsolved sketch constraints refused");
    auto roundTrip=FluidDesign::fromJson(polygonPinDesign().toJson(),nullptr);u.check(roundTrip&&generate(*roundTrip).errors.isEmpty(),"pinned line design JSON round trip generates");
}
