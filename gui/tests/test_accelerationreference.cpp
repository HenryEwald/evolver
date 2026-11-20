#include "unit.h"
#include "fluid/accelerationpanel.h"
#include "fluid/orbit.h"
#include "sidesignfixture.h"
UNIT_SUITE(accelerationReference)
{
    using namespace Fluid;auto d=siDesignFixture();d.units.length="m";d.units.tension="N/m";
    Feature tank;tank.id="tank";tank.kind=FeatureKind::CylinderTank;tank.role=Role::Wall;tank.dims={{"radius","1"},{"height","2"},{"wall","0.1"}};d.features={tank};d.acceleration.cm.z="1";d.acceleration.omega="0.01";
    const auto r=accelerationReference(d);
    u.check(r.error.isEmpty(),"valid tank reference: "+r.error);
    u.near(r.extremity,1,1e-12,"radial tank extremity relative to vehicle CM");
    u.near(r.acceleration,gradientAcceleration(.01,1),1e-14,"acceleration uses shared orbit helper");
    u.near(r.bond,gradientBond(998.21-1.204,1,72.75,.01),1e-14,"Bond reference uses selected fluid SI inputs");
    d.acceleration.omega.clear();const auto earth=accelerationReference(d);const auto body=orbitBodies()[0];
    u.near(earth.omega,orbitOmega(body.mu,body.radius,320e3),1e-15,"Earth preset and altitude");
    d.fluids[1].density="-1";u.check(!accelerationReference(d).error.isEmpty(),"negative physical density is not shown as a valid reference");d.fluids[1].density="998.21";
    d.features[0].kind=FeatureKind::DomedTank;d.features[0].dims={{"radius","1"},{"length","2"},{"low_aspect","0.5"},{"high_aspect","1"},{"wall","0.1"}};d.acceleration.cm.z="0";
    u.near(accelerationReference(d).extremity,2,1e-12,"asymmetric domed tank samples both domes and cylinder");
    d.acceleration.axis={"0","0","0"};u.check(!accelerationReference(d).error.isEmpty(),"zero radial axis refused");
    d.features.clear();d.acceleration.axis={"0","0","1"};u.check(!accelerationReference(d).error.isEmpty(),"no fabricated tank reference without tank");
}
