#include "unit.h"
#include "fluid/tankvolume.h"
#include <limits>
using namespace Fluid;
UNIT_SUITE(fluidContainmentMoments)
{
    for(const auto &spec:QVector<QVector<double>>{{1,1.2,.5,.5},{2,1,1,.5},{1,0,1,1},{1,1.2,.5,0},{1,1e7,.5,1}}) {
        const Vec3 origin{3,-4,5}, axis{.6,0,.8};
        const auto c=domedTank(origin,axis,spec[0],spec[1],spec[2],spec[3]);
        const auto actual=containmentMoments(c);
        const auto expected=domedTankMoments(spec[0],spec[1],spec[2],spec[3],origin,axis);
        u.check(actual && expected,"placed symmetric/asymmetric/long domed moments exist");
        if(actual && expected) {
            u.near(actual->volume,expected->volume,1e-14*expected->volume,"piece volume matches closed form");
            u.near(actual->moment.x/actual->volume,expected->moment.x/expected->volume,1e-12,"placed dome centroid x");
            u.near(actual->moment.y/actual->volume,expected->moment.y/expected->volume,1e-12,"placed dome centroid y");
            u.near(actual->moment.z/actual->volume,expected->moment.z/expected->volume,1e-12,"placed dome centroid z");
        }
    }
    Containment c;
    c.c0={1,2,3};
    c.axis={1,0,0};
    c.R=2;
    c.pieces={{-1,3,{4}}};
    auto actual=containmentMoments(c);
    u.check(actual.has_value(),"constant cylinder descriptor moments");
    if(actual) {
        u.near(actual->volume,16*M_PI,1e-13,"cylinder volume");
        u.near(actual->moment.x/actual->volume,2,1e-14,"cylinder axial midpoint and placement");
    }
    c.c0={};
    c.axis={0,0,1};
    c.R=1;
    c.pieces={{0,2,{0,0,1}}};
    actual=containmentMoments(c);
    u.check(actual.has_value(),"zero-origin cone polynomial");
    if(actual) {
        u.near(actual->volume,8*M_PI/3,1e-14,"cone exact volume");
        u.near(actual->moment.z/actual->volume,1.5,1e-14,"cone centroid");
    }
    c.pieces={{-1,0,{1,0,-1}},{0,1,{1,0,-1}}};
    actual=containmentMoments(c);
    u.check(actual.has_value(),"on-axis sphere split pieces");
    if(actual) {
        u.near(actual->volume,4*M_PI/3,1e-14,"sphere exact volume");
        u.near(actual->moment.z,0,1e-14,"sphere exact symmetry");
    }
    // A cubic Bezier radius with affine axial coordinate has degree-six r^2.
    // Here radius=(1+q)^3 and the actual interval is q in [0,1].
    c.pieces={{1e7,1e7+1,{1,6,15,20,15,6,1},1e7}};
    actual=containmentMoments(c);
    const double polynomialVolume=M_PI*127/7;
    const double localCentroid=(769.0/56)/(127.0/7);
    u.check(actual.has_value(),"distant local degree-six affine-s piece");
    if(actual) {
        u.near(actual->volume,polynomialVolume,1e-13,"degree-six exact volume without distant expansion");
        u.near(actual->moment.z/actual->volume,1e7+localCentroid,2e-9,"degree-six distant centroid");
    }
    c.pieces={{0,1,{1,6,15,20,15,6,1}}};
    actual=containmentMoments(c);
    u.check(actual.has_value(),"default polynomial origin remains zero");
    if(actual)
        u.near(actual->moment.z/actual->volume,localCentroid,1e-14,"default-origin first moment");
    auto invalid=c;
    invalid.axis={0,0,2};
    u.check(!containmentMoments(invalid),"nonunit containment frame refused");
    invalid=c;
    invalid.c0.x=INFINITY;
    u.check(!containmentMoments(invalid),"nonfinite frame refused");
    invalid=c;
    invalid.pieces[0].r2[0]=NAN;
    u.check(!containmentMoments(invalid),"nonfinite coefficient refused");
    invalid=c;
    invalid.pieces[0].sTo=-1;
    u.check(!containmentMoments(invalid),"backward interval refused");
    invalid=c;
    invalid.pieces.append({2,3,{1}});
    u.check(!containmentMoments(invalid),"noncontiguous intervals refused");
    invalid=c;
    invalid.pieces={{0,1,{-1}}};
    u.check(!containmentMoments(invalid),"negative volume refused");
    invalid=c;
    invalid.pieces={{0,0,{1}}};
    u.check(!containmentMoments(invalid),"zero total volume refused");
    invalid=c;
    invalid.pieces={{0,1,{1e308}}};
    u.check(!containmentMoments(invalid),"overflowed moments refused");
}
