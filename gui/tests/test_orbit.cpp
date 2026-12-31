#include "unit.h"
#include "fluid/orbit.h"
#include "fluid/accelerationfield.h"
#include "fluid/fluiddesign.h"
#include <QJsonDocument>
#include <QJsonArray>
UNIT_SUITE(orbit)
{
    using namespace Fluid; const auto &b=orbitBodies(); u.check(b.size()==3 && b[2].radius==3389.5e3,"fixed body presets");
    const double earth=orbitOmega(b[0].mu,b[0].radius,320e3);
    u.near(earth,1.153539e-3,1.153539e-9,"Earth320km omega relative1e-6");
    u.near(orbitOmega(b[0].mu,b[0].radius,80e3),1.218507e-3,1.218507e-9,"Earth80km omega relative1e-6");
    u.near(orbitOmega(b[1].mu,b[1].radius,50e3),9.26790e-4,9.26790e-10,"Moon50km omega relative1e-6");
    u.near(orbitOmega(b[2].mu,3390e3,125e3),9.93066e-4,9.93066e-10,"Mars125km thesis radius relative1e-6");
    u.near(gradientBond(1141,4.5,0.0132,earth),7.86,7.86e-2,"LOX Bond relative1e-2");
    u.near(gradientAcceleration(2,3),36,0,"radial gradient acceleration");
    {
    AccelerationField field;
    field.axis={1,0,0};field.normal={0,0,1};field.uniform={0,0,-1.5};
    field.radial=3;field.tidal=1;
    const Vec3 a{.65,0,.35},b{-.7,0,-.25};
    u.near(norm(field.at(a,1)),std::hypot(1.95,.35),1e-14,"proposal A gradient magnitude");
    u.near(norm(field.at(a,2)),std::hypot(1.95,1.85),1e-14,"proposal A combined magnitude");
    u.near(norm(field.at(b,2)-field.at(a,2)),std::hypot(4.05,.60),1e-14,"uniform cancels in difference");
    field.cm=b;field.axis={0,1,0};field.tidal=0;
    u.near(norm(field.at(b,1)),0,0,"zero at translated CM");
    u.near(field.at(b+Vec3{0,-2,1},1).y,-6,1e-14,"radial only on Y");
    }
    u.check(!std::isfinite(orbitOmega(0,1,1)) && !std::isfinite(orbitOmega(1,1,-1)) && !std::isfinite(gradientBond(1,1,0,1)),"invalid physical inputs unavailable");
}
UNIT_SUITE(fluidDesignAcceleration)
{
    using namespace Fluid; auto d=FluidDesign::empty(); const auto original=d.serialize(); QString why;
    const auto back=FluidDesign::fromJson(d.toJson(),&why);
    u.check(d.acceleration.isDefault() && !d.toJson().contains("acceleration") && back && back->serialize()==original,"default round trip byte identical and no new key");
    d.acceleration.model="both"; d.acceleration.body="custom"; d.acceleration.mu="mu_param"; d.acceleration.bodyRadius="3390e3"; d.acceleration.omega="sqrt(2)";
    d.acceleration.axis={"1","0","0"}; d.acceleration.cm={"x0","0","0"}; d.acceleration.coefficient="published"; d.acceleration.tidal="full";
    const auto nondefault=FluidDesign::fromJson(d.toJson(),&why);
    u.check(nondefault && nondefault->serialize()==d.serialize(),"nondefault expression block round trips");
    for(const auto &key:{"model","body","coefficient","tidal"}) { auto json=d.toJson(); auto a=json["acceleration"].toObject(); a[key]="bad"; json["acceleration"]=a; u.check(!FluidDesign::fromJson(json,&why) && why.contains("enum"),"unknown acceleration enum refused"); }
    auto json=d.toJson(); json["acceleration"]=true; u.check(!FluidDesign::fromJson(json,&why),"malformed block refused");
    for(const auto &entry:QVector<QPair<QString,QJsonValue>>{{"altitude",12},{"axis",QJsonObject{{"x","1"}}},{"mu",QJsonArray{1,2}}}) {
        auto bad=d.toJson(); auto a=bad["acceleration"].toObject(); a[entry.first]=entry.second; bad["acceleration"]=a;
        u.check(!FluidDesign::fromJson(bad,&why),"malformed acceleration expression or vector refused");
    }
    d.acceleration=Acceleration{}; u.check(d.serialize()==original,"reset restores original bytes");
}
