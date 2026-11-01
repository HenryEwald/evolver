#include "unit.h"
#include "fluid/meniscus.h"
#include <cmath>
using namespace Fluid;
namespace {
MeniscusSolution closest(const QVector<MeniscusSolution> &all,double rho){
    MeniscusSolution best;double gap=INFINITY;
    for(const auto &s:all)if(std::fabs(s.rho0-rho)<gap){gap=std::fabs(s.rho0-rho);best=s;}
    return best;
}
}
UNIT_SUITE(meniscus){
    const double rho=0.8,H=1;const auto cylinder=plateBridge(H,M_PI*rho*rho*H,90);
    u.check(!cylinder.isEmpty(),"cylinder bridge root");if(cylinder.isEmpty())return;
    const auto c=closest(cylinder,rho);
    u.near(c.rho0,rho,1e-8,"cylinder neck radius");u.near(c.curvature,1/rho,1e-8,"cylinder curvature");
    u.near(c.energy,2*M_PI*rho*H,1e-8,"cylinder energy");
    const double V=1;const auto bridge=plateBridge(H,V,60);u.check(!bridge.isEmpty(),"bridge root");
    if(!bridge.isEmpty()){
        const auto mid=bridge[0];const double dV=1e-4*V;
        const auto up=closest(plateBridge(H,V+dV,60),mid.rho0),down=closest(plateBridge(H,V-dV,60),mid.rho0);
        u.near((up.energy-down.energy)/(2*dV)/mid.curvature,1,1e-5,"bridge dE/dV = +K (R-54)");
    }
    const auto sleeves=tubeSleeve(1,3,10);u.check(!sleeves.isEmpty(),"sleeve root in tube");
    bool inside=!sleeves.isEmpty();for(const auto &s:sleeves)inside&=s.rho0>0&&s.rho0<1;
    u.check(inside,"sleeve neck inside tube");
    if(!sleeves.isEmpty()){
        const auto mid=sleeves[0];const double dV=3e-4;
        const auto up=closest(tubeSleeve(1,3+dV,10),mid.rho0),down=closest(tubeSleeve(1,3-dV,10),mid.rho0);
        u.near((up.energy-down.energy)/(2*dV)/mid.curvature,-1,1e-5,"sleeve dE/dV = -K");
    }
    // Task 19 quadrature of the collar first integral, derived independently.
    const auto collar=closest(tubeSleeve(1,1,60),0.71245);
    u.near(collar.rho0,0.71245,1e-4,"collar neck agrees with first integral");
    u.near(collar.energy,2.9026609881121965,2.9026609881121965*1e-6,"collar energy agrees with first integral");
}
