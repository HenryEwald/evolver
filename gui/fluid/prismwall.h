#pragma once
#include "profiles.h"
#include <array>
#include <memory>
namespace Fluid {
// CC-2/CC-3: lateral wall, liquid inside; lengths and frame origin are SI.
struct PrismProfile {
    Id host;
    enum class Shape { Circle, Slot, Ellipse, RoundedRect, Sectors };
    Shape shape = Shape::Circle;
    Vec3 c, eu{1,0,0}, ev{0,1,0}, a{0,0,1};
    QPointF m;
    QPointF delta{1,0};
    double r = 0;
    double halfLength = 0;
    double A = 0, B = 0;
    QVector<ProfileSegment> segments;
    QVector<double> sectorAngles;
    QStringList patchNames;
    QVector<int> patchKinds;
    QVector<int> sharpCorners;
    bool infinite = true; double w0 = 0, w1 = 0;
    double inradius = 0;
    bool closeCircularRim = false;  // Finite circular drop with a lifted rim closure.
};
enum PatchKind { PatchFlat = 0, PatchCap = 1, PatchEnd = 2, PatchSide = 3 };
std::optional<PrismProfile> prismProfile(const Profile &, const PlaneFrame &, double unitLength, QStringList *errors);
PrismProfile scaledPrism(const PrismProfile &, double scale);
double prismValue(const PrismProfile &, const Vec3 &x);
// Every point is inside the lateral wall, and a finite wall is beside some of them. The generator gives the
// wall to a liquid that does not touch it on this condition, and Checks reports the wall otherwise.
bool prismHolds(const PrismProfile &, const QVector<Vec3> &points);
Vec3 prismNormal(const PrismProfile &, const Vec3 &x);
QString prismFormula(const PrismProfile &, double scale);
std::array<QString,3> prismNormalText(const PrismProfile &, double scale);
QString prismAxialText(const PrismProfile &, double scale);
int prismPatch(const PrismProfile &, const Vec3 &x);
bool prismOppositePatches(const PrismProfile &, int i, int j);
Vec3 prismPoint(const PrismProfile &, double sFraction, double w);
double prismArea(const PrismProfile &);
double prismPerimeter(const PrismProfile &);
double prismCurvature(const PrismProfile &, double sFraction); // inverse SI length
Vec3 prismCorner(const PrismProfile &, int segment); // start of a segment; on a sharp corner for the members of sharpCorners
bool prismFlatWalls(const PrismProfile &); // straight segments only
// The sharp corner (a segment index) whose line passes within the tolerance, or -1.
int prismCornerAt(const PrismProfile &, const Vec3 &x, double tolerance);
}
