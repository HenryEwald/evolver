#pragma once
// D-259 (CAD import, Task 21, plan 4.7): whole-body conversion. classify()
// looks for a common axis among the cylinder, cone, torus and sphere faces
// (planes perpendicular to it with circular loops count too) and for a prism
// direction (planes and cylinders running along it, caps across it), and
// reports the share of the (wetted) area each explains. meridianProfile()
// cuts the body with a plane through the axis and fits one side, from the
// axis back to the axis, into a sketch with a construction line on the axis;
// prismSection() cuts the body across the prism direction at mid-length.
// The axis or direction must be parallel to x, y or z (the sketch planes);
// the reference placement turns a part to that first. Lengths: the RefData's
// (SI); the sketch is in units of metresPerUnit.
#include "curvefit.h"
#include "refcache.h"
#include "refplacement.h"
#include <QMap>
#include <optional>
namespace Cad {
struct BodyClass {
    enum Kind { Axisymmetric, Prismatic, FacesOnly } kind = FacesOnly;
    Fluid::Vec3 point, axis;                 // a point on the axis (or the prism's start) and its direction
    double fraction = 0;                     // share of the (wetted) area the class explains
    QVector<int> onAxis, offAxis;            // faces explained by the class, and the rest
    double length = 0;                       // prism: extent along the direction
    double axisFraction = 0, prismFraction = 0;   // the share each class would explain
};
// wetted: the faces to judge by (empty: every face). A class is detected when
// it explains at least minimum of the area; prefer (Axisymmetric or
// Prismatic) is tried first, so a class the user chose wins over the other.
BodyClass classify(const RefData &, const QVector<int> &wetted, double minimum = 0.9, BodyClass::Kind prefer = BodyClass::FacesOnly);
std::optional<Fluid::Sketch> meridianProfile(const RefData &, const BodyClass &, const FitOptions &, QString *why,
                                             double metresPerUnit = 1);
// skin: the faces of the chosen surface; when the section has more than one
// curve, only the closed curve lying most on them is kept (empty: keep all).
std::optional<Fluid::Sketch> prismSection(const RefData &, const BodyClass &, const FitOptions &, QString *why,
                                          double metresPerUnit = 1, const QVector<int> &skin = {});
// D-259 Task 22: the reference converted into one wall: an axisymmetric body
// becomes a profile sketch and a Revolve wall about its construction axis, a
// prismatic one a section sketch and an Extrude Tube wall of two sides. values
// are the ConvertBody command's (classify, surface, tolerance in design
// units, name). report lists the class, its share of the area, the fit, the
// wall thickness and the faces left for Convert face.
std::optional<Fluid::FluidDesign> convertBody(const Fluid::FluidDesign &, const Fluid::ReferenceBody &, const RefData &,
                                              const QMap<QString, QString> &values, QString *why, QStringList *report = nullptr);
// D-259 Task 23: Inspect > Deviation. The reference's vertices (placed)
// against the wall converted from it (the feature linked to the reference):
// for a Revolve wall the distance in the meridian plane to the profile, for an
// Extrude Tube wall the distance across the direction to the section; and the
// cavity volumes: the source mesh's enclosed volume against the profile's
// (Pappus) or the section's area times the length. Lengths in SI.
struct Deviation {
    bool ok = false;
    QString why, feature;
    double max = 0, rms = 0;                 // m
    double sourceVolume = 0, convertedVolume = 0;   // m^3
    QVector<double> perVertex;               // m, per reference vertex
};
Deviation deviation(const Fluid::FluidDesign &, const Fluid::ReferenceBody &, const RefData &);
// The volume a closed mesh encloses (divergence theorem), always positive.
double enclosedVolume(const TriMesh &);
// The RefData placed in the design frame (SI): mesh, box, surfaces and loops.
RefData placedData(const RefData &, const Placement &);
// The sketch plane whose (u, v) frame holds the direction: XZ for z (axis
// along v), XY for x (along u), YZ for y (along u); nothing otherwise.
std::optional<Fluid::PlaneFrame> axisPlane(const Fluid::Vec3 &point, const Fluid::Vec3 &axis, Fluid::SketchPlane *plane, double *offset);
}
