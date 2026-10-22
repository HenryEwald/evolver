#include "accelerationpanel.h"
#include "evaluator.h"
#include "geometry.h"
#include "orbit.h"
#include "units.h"
#include "vecmath.h"
#include <limits>
namespace Fluid {
AccelerationReference accelerationReference(const FluidDesign &d)
{
    AccelerationReference r; Evaluator e(d); QString why;
    auto value=[&](const QString &s) { return e.value(s,&why).value_or(std::numeric_limits<double>::quiet_NaN()); };
    const auto &a=d.acceleration; double mu=0,bodyRadius=0;
    for(const auto &b:orbitBodies()) if(b.name==a.body) { mu=b.mu; bodyRadius=b.radius; }
    if(!a.mu.isEmpty()) mu=value(a.mu);
    if(!a.bodyRadius.isEmpty()) bodyRadius=value(a.bodyRadius);
    r.omega=a.omega.isEmpty()?orbitOmega(mu,bodyRadius,value(a.altitude)):value(a.omega);
    const Vec3 axis{value(a.axis.x),value(a.axis.y),value(a.axis.z)};
    const Vec3 cm{e.length(a.cm.x,&why).value_or(NAN),e.length(a.cm.y,&why).value_or(NAN),e.length(a.cm.z,&why).value_or(NAN)};
    const double axisLength=norm(axis);
    if(!std::isfinite(r.omega) || r.omega<0 || !std::isfinite(axisLength) || axisLength==0 || !std::isfinite(norm(cm))) { r.error="Invalid orbit, radial axis or vehicle CM"; return r; }
    QStringList diagnostics; const auto solids=evaluate(d,&diagnostics); bool found=false;
    for(const auto &s:solids) {
        const auto *f=d.feature(s.feature);
        if(!f || (f->kind!=FeatureKind::BoxTank && f->kind!=FeatureKind::CylinderTank && f->kind!=FeatureKind::DomedTank)) continue;
        const int count=f->kind==FeatureKind::BoxTank?5:f->kind==FeatureKind::CylinderTank?2:3;
        auto sample=[&](Vec3 p){r.extremity=qMax(r.extremity,std::abs(dot(p-cm,axis*(1/axisLength))));};
        for(int i=0;i<qMin(count,s.faces.size());++i) {
            const auto &face=s.faces[i];for(const auto &loop:face.loops)for(const auto &p:loop.points)sample(p);
            if(face.patch)for(int u=0;u<=16;++u)for(int v=0;v<=16;++v)sample(face.patch(u/16.,v/16.));
            if(face.surface.type==SurfaceType::Sphere) {
                const auto normal=unit(face.surface.axis);sample(face.surface.point+normal*face.surface.radius);
                for(double sign:{-1.,1.}) { const auto direction=axis*(sign/axisLength);if(dot(direction,normal)>=0)sample(face.surface.point+direction*face.surface.radius); }
            }
        }
        found=true; break;
    }
    const FluidSpec *liquid=nullptr; for(const auto &f:d.fluids) if(!f.ambient) { liquid=&f; break; }
    if(!found || r.extremity<=0 || !liquid || !d.ambient() || !diagnostics.isEmpty()) { r.error=diagnostics.isEmpty()?QString("A valid tank and fluid pair are needed for reference readouts"):diagnostics.join("; "); return r; }
    const auto units=effectiveUnits(d.units);
    const double rhoLiquid=toSI(Quantity::Density,units.density,value(liquid->density)),rhoAmbient=toSI(Quantity::Density,units.density,value(d.ambient()->density));
    if(!std::isfinite(rhoLiquid)||!std::isfinite(rhoAmbient)||rhoLiquid<0||rhoAmbient<0){r.error="Invalid fluid density";return r;}
    const double rho=std::abs(rhoLiquid-rhoAmbient);
    const double sigma=toSI(Quantity::Tension,units.tension,value(liquid->tension));
    r.acceleration=gradientAcceleration(r.omega,r.extremity); r.bond=gradientBond(rho,r.extremity,sigma,r.omega);
    if(!std::isfinite(r.bond)) { r.error="Invalid fluid density or surface tension"; return r; }
    r.regime=r.bond<1?"capillary dominated":r.bond>1?"gradient dominated":"comparable";
    return r;
}
}
