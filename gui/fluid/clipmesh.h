#pragma once
#include "mesher.h"
#include <functional>
namespace Fluid {
struct ClipInput {
    SurfaceMesh primitive;
    std::function<double(const Vec3 &)> f; // > 0 inside
    std::function<Vec3(const Vec3 &)> gradient;
    double h = 0; // SI
    std::function<bool(const Vec3 &)> keep; // optional: contact points that must survive, such as those on a sharp corner
};
struct ClipResult { SurfaceMesh mesh; QVector<QVector<int>> loops; double minAngleDegrees = 0; QStringList errors; };
ClipResult clipToLevelSet(const ClipInput &);
SurfaceMesh icosphere(Vec3 centre, double radius, double h);
SurfaceMesh openCylinder(Vec3 a, Vec3 b, double radius, double h);
}
