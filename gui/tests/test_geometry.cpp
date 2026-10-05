#include "unit.h"
#include "fluid/geometry.h"
#include "fluid/vecmath.h"
using namespace Fluid;
UNIT_SUITE(fluidGeometry) {
    FluidDesign d=FluidDesign::empty();Feature f;f.id=Authoring::newAuthorId();f.name="primitive";
    auto run=[&](){d.features={f};QStringList errors;auto r=evaluate(d,&errors);u.check(errors.isEmpty(),"primitive evaluates");return r.value(0);};
    f.dims={{"width","2"},{"depth","3"},{"height","4"}};auto box=run();
    u.check(box.faces.size()==6,"box has six faces");u.near(box.volume,24e-9,1e-23,"box SI volume");
    for(const auto &a:box.faces)u.near(norm(a.outward),1,1e-15,"box unit outward normal");
    f.kind=FeatureKind::Cylinder;f.dims={{"radius","1"},{"height","2"}};auto cylinder=run();
    u.check(cylinder.faces.size()==3&&cylinder.faces[2].surface.type==SurfaceType::Cylinder,"cylinder side and caps");
    u.near(cylinder.faces[2].surface.radius,0.001,0,"cylinder exact radius");
    f.rotationAxis={"1","0","0"};f.rotationDegrees="90";auto rotated=run();
    u.near(rotated.faces[2].surface.axis.y,-1,1e-15,"rotation sends +Z to -Y");
    f.rotationDegrees="0";f.kind=FeatureKind::SphericalCap;f.dims={{"base_radius","1"},{"height","1"}};auto cap=run();
    u.near(cap.volume,2*M_PI/3*1e-9,1e-23,"hemisphere volume");
    u.near(cap.faces[1].surface.radius,0.001,1e-18,"hemisphere radius");
    u.near(cap.faces[0].outward.z,-1,0,"cap disk outward down");
    f.kind=FeatureKind::Plate;f.role=Role::Wall;f.dims={{"width","3"},{"depth","3"},{"thickness","1"}};auto plate=run();
    u.near(plate.faces[1].surface.point.z,0,0,"plate top at origin");u.near(plate.faces[1].outward.z,1,0,"plate top outward up");
    f.kind=FeatureKind::CylinderTank;f.dims={{"radius","1"},{"height","2"},{"wall","0.2"}};auto tank=run();
    u.near(tank.faces[0].outward.z,1,0,"tank floor into cavity");
    u.check(tank.faces[1].surface.type==SurfaceType::Cylinder&&!tank.faces[1].outwardAway,"tank side points to axis");
}
