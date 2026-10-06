#pragma once
#include "sketch.h"
#include "geometry.h"
#include "evaluator.h"
#include <QPointF>
namespace Fluid {
struct ProfileSegment {EntityKind kind;QPointF a,b,centre;double radius=0;bool ccw=true;};
struct Profile {QVector<ProfileSegment> outer;QVector<QVector<ProfileSegment>> holes;};
QVector<Profile> profiles(const Sketch &,QStringList *errors);
QPointF profilePoint(const ProfileSegment &,double t);
std::optional<PlaneFrame> sketchPlaneFrame(const FluidDesign &,const Sketch &,QString *error);
double profileSweep(const ProfileSegment &);
std::optional<Solid> sketchSolid(const FluidDesign &,const Feature &,const Evaluator &,QStringList *errors);
}
