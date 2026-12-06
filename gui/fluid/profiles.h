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
    double minor = 0;
    QPointF axis{1, 0};      // Ellipse: unit major-axis direction; radius is the major radius
};
struct Profile {QVector<ProfileSegment> outer;QVector<QVector<ProfileSegment>> holes;};
QVector<Profile> profiles(const Sketch &,QStringList *errors);
// R5: the open chains of the non-construction entities, each a path with two
// free ends, oriented from its first free end. Closed loops belong to
// profiles(); a branching point is reported in `errors` and skips that chain.
QVector<QVector<ProfileSegment>> openChains(const Sketch &,QStringList *errors);
// R5: an open profile makes a surface, so only these roles accept one.
bool openProfileRole(Role);
QPointF profilePoint(const ProfileSegment &,double t);
std::optional<PlaneFrame> sketchPlaneFrame(const FluidDesign &,const Sketch &,QString *error);
const QVector<ConstructionAxis> &globalRevolveAxes();
const ConstructionAxis *revolveAxis(const FluidDesign &, const Id &);
double profileSweep(const ProfileSegment &);
QPointF profileDerivative(const ProfileSegment &, double t);   // d/dt of profilePoint
double segmentLength(const ProfileSegment &);
void flipSegment(ProfileSegment &);                           // reverse its direction
// areaSI includes outer loop minus holes; result is full extrusion length in SI.
std::optional<double> extrudeExtentLength(const FluidDesign &, const Feature &,
    const Evaluator &, double areaSI, QString *error);
std::optional<Solid> sketchSolid(const FluidDesign &,const Feature &,const Evaluator &,QStringList *errors);
}
