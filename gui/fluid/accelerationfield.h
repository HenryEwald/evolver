#pragma once
#include "vecmath.h"
#include <QString>

namespace Fluid {
// Display approximation of the uniform and cubic potentials in generator.cpp.
// In an applied model these are signed loads for one fluid, in engine units.
struct AccelerationField {
    Vec3 uniform,axis,normal,cm;
    double radial=0,tidal=0;
    double metresPerCoordinate=1;
    QString source,units,error;
    Vec3 change(Vec3 delta) const {
        return axis*(radial*dot(axis,delta))-normal*(tidal*dot(normal,delta));
    }
    Vec3 at(Vec3 point,int mode) const {
        if(mode==0)return uniform;
        const auto gradient=change(point-cm);
        return mode==1?gradient:uniform+gradient;
    }
};
}
