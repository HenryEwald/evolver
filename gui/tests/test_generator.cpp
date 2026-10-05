#include "unit.h"
#include "fluid/generator.h"
#include "fluidfixture.h"
using namespace Fluid;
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
    u.check(generate(d).errors.join(" ").contains("sphere walls arrive in FM3"),"curved walls report FM3");
}
