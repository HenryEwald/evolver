#pragma once
#include "containment.h"
#include "obstacle.h"
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>
namespace Fluid {
// D-206/D-207: radial zero-thickness vanes, in model units. A vane lies in
// a half-plane through the copy axis; copy k is copy 0 turned by
// 2*pi*k/count about the axis. (s, t) are the radial and axial coordinates
// of one half-plane: x = point + direction(k)*s + axis*t.
struct VaneWindow {
    double s0 = 0;   // inner radial edge of the opening
    double s1 = 0;   // outer radial edge: the wall, or a frame vane's outer strip
    double t0 = 0;   // lower axial edge
    double t1 = 0;   // upper axial edge
    double wall = 0; // the container's largest radius
};
struct VaneSet {
    Vec3 point;
    Vec3 axis{0, 0, 1};
    Vec3 e1{1, 0, 0};                    // radial direction of copy 0
    Vec3 e2{0, 1, 0};                    // axis x e1
    int count = 0;
    QVector<QVector<QPointF>> pieces;   // convex vane pieces in (s, t), counter-clockwise
    VaneWindow window;
    // D-225: optional distinct CCW convex partitions, one per radial copy.
    // Empty retains the original rectangular-window generation byte for byte.
    QVector<QVector<QVector<QPointF>>> profiles;
    QStringList profileFeatures;
};
struct VaneConstraint {
    QString name;
    QString expression;                 // the constraint is expression = 0, or expression >= 0
    bool nonnegative = false;
};
struct VaneConstraints {
    QVector<VaneConstraint> list;       // distinct, in emission order
    QVector<QStringList> sectorLocks;   // per sector k, between copies k and k+1
    QVector<QStringList> seam;          // per copy k: plane, radial window, axial window
    QStringList planes;                 // per copy k
    QStringList radial;                 // per copy k
    QString axial;
};
QString shortest(double);
QString linearText(Vec3 coefficients, double constant);
Vec3 vaneDirection(const VaneSet &, int copy);
Vec3 vaneNormal(const VaneSet &, int copy);
QString vaneLabel(const VaneSet &, int copy);
std::optional<VaneSet> radialVanes(const PlateObstacle &, Vec3 axisPoint, Vec3 axisDirection, int count, QString *error);
// The convex half-section {s >= 0, inside} of a container coaxial with the vanes, counter-clockwise in (s, t).
std::optional<QVector<QPointF>> sectionPolygon(const VaneSet &, const Containment &, int samples, QString *error);
// The opening must be the section clipped by one rectangle [s0, s1] x [t0, t1];
// s1 is below the wall when the vane is a frame around its opening.
std::optional<VaneWindow> vaneWindow(const VaneSet &, const Containment &, QString *error);
VaneConstraints vaneConstraints(const VaneSet &);
QVector<QPointF> clipConvex(const QVector<QPointF> &subject, const QVector<QPointF> &clip);
// One half-plane's vane and opening, clipped by the section (needs set.window).
QVector<QVector<QPointF>> vaneRegion(const VaneSet &, const QVector<QPointF> &section, int copy = 0);
QVector<QPointF> windowRegion(const VaneSet &, const QVector<QPointF> &section);
}
