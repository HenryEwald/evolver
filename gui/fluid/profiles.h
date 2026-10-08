#pragma once
#include "sketch.h"
#include "geometry.h"
#include "evaluator.h"
#include <QPointF>
namespace Fluid {
struct ProfileSegment {
    EntityKind kind;
    QPointF a, b, centre;
    double radius = 0;
    bool ccw = true;
    QVector<QPointF> ctrl;   // Spline: Bezier points, four per piece, in segment direction (R4)
};
struct Profile {QVector<ProfileSegment> outer;QVector<QVector<ProfileSegment>> holes;};
QVector<Profile> profiles(const Sketch &,QStringList *errors);
QPointF profilePoint(const ProfileSegment &,double t);
std::optional<PlaneFrame> sketchPlaneFrame(const FluidDesign &,const Sketch &,QString *error);
double profileSweep(const ProfileSegment &);
QPointF profileDerivative(const ProfileSegment &, double t);   // d/dt of profilePoint
double segmentLength(const ProfileSegment &);
void flipSegment(ProfileSegment &);                           // reverse its direction
std::optional<Solid> sketchSolid(const FluidDesign &,const Feature &,const Evaluator &,QStringList *errors);
}
