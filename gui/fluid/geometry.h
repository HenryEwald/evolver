#pragma once
#include "fluiddesign.h"
#include "wallfields.h"
#include <array>
#include <functional>
#include <memory>
namespace Fluid {
class RevolvedProfile;
struct PrismProfile;
struct Surface {
    SurfaceType type = SurfaceType::Plane;
    Vec3 point, axis;            // plane: point + normal (axis); cylinder/cone/sphere/torus: centre c0 + axis
    double radius = 0, k = 0, s0 = 0, minor = 0;   // cylinder R; cone rho = k (s - s0); torus major R + minor r
    std::shared_ptr<const RevolvedProfile> profile;   // this face's (s, rho) in SI, about point + axis
    std::shared_ptr<const PrismProfile> prism;        // CC-2: one lateral tube face, SI frame
};
struct Loop { QVector<Vec3> points; QVector<int> curveKind; bool sampled=false; };   // polyline samples + 0 line / 1 circular arc per segment
// D-259 Task 18: a hole a Cut made in a face. loop indexes Face::loops; lateral
// is the tool's side surface along the rim when it is one surface.
struct HoleRim { Id tool; QString role = "seal"; Surface lateral; bool singleSurface = true; int loop = -1; QString boreDegrees = "90"; };
struct Face {
    Id feature; int index=0; Surface surface; QVector<Loop> loops; Vec3 outward; bool outwardAway=true;
    QVector<HoleRim> rims;   // D-259 Task 18: holes cut into this face (seal, pinned or bore)
    Id boreOf;               // D-259 Task 18: a bore face: the target body's feature (feature is the tool)
    bool splitFace = false;  // D-259 Task 25: the cut face of a Split (a symmetry plane for a study)
    // GUI-owned parametric sweep, u/v in [0,1]. Analytic surface stays exact.
    std::function<Vec3(double,double)> patch;
    bool patchForward = true;   // Revolved: grid orientation, independent of the physical radial normal
    int patchCols=0,patchRows=0; double patchWidth=0,patchHeight=0;
    // CC-6: a FluidShape seed's free face has no patch; its seed mesh is drawn instead (display only).
    QVector<std::array<Vec3,3>> displayTriangles;
};
struct Solid { Id feature; Role role; QVector<Face> faces; double volume = 0; QVector<Id> joined; };   // volume in SI (m^3); joined: features merged into this body
QVector<Solid> evaluate(const FluidDesign &, QStringList *diagnostics);            // suppressed features skipped
// A wall Fill tank accepts: an unsuppressed Cylinder, Box or Domed tank, or
// (FIX-012) a 360 degree Revolve wall of an open profile, such as a
// converted CAD vessel.
bool fillableWall(const Feature &);
// The origin of a feature with the same rotation, `offset` along f's axis.
Vec3Expr axialPoint(const Feature &f, const QString &offset);
std::optional<Feature> tankFill(const FluidDesign &, const Id &tank, const Id &fluid,
                               const QString &height, bool fraction, QString *error);
}
