#pragma once
#include "../authoring/modeldocument.h"
#include <QPointF>
#include <optional>
namespace Fluid {
enum class SketchPlane { XY, XZ, YZ, Face };
struct SketchPoint { int id; double x, y; };
enum class EntityKind { Line, Arc, Circle, Spline, Ellipse };
struct SketchEntity {
    int id;
    EntityKind kind;
    int a = -1;
    int b = -1;
    int centre = -1;
    double radius = 0;
    bool construction = false;
    // R4 (RD-9): a spline passes through its fit points in order, with
    // a == fit.first() and b == fit.last(); a closed spline has a == b.
    // handles[i] is the tangent handle point of fit[i], or -1 (automatic).
    QVector<int> fit;
    QVector<int> handles;
    bool projected = false;              // fixed copy of design face edges (Project)
};
enum class ConstraintKind { Coincident, Horizontal, Vertical, Parallel, Perpendicular, Tangent, Equal, Symmetric, Fixed,
    PointOnEntity, Distance, HorizontalDistance, VerticalDistance, Radius, Diameter, Angle,
    Midpoint, Concentric, Collinear, Curvature };
struct SketchConstraint {
    int id;
    ConstraintKind kind;
    QVector<int> refs;
    QString expression;
    bool driven = false;                 // RD-7: shown, not solved
    std::optional<QPointF> label;        // dimension label position, sketch units
};
// True when reference `index` of a constraint of this kind is a point id
// (otherwise it is an entity id).
bool constraintRefIsPoint(ConstraintKind, int index);
// D-259: where a sketch came from (a reference section, profile or DXF).
// JSON "source" only when set.
struct SketchSource { Authoring::AuthorId reference; QString kind, plane; bool isEmpty() const { return reference.isEmpty() && kind.isEmpty() && plane.isEmpty(); } };
struct Sketch {
    Authoring::AuthorId id; QString name; SketchPlane plane=SketchPlane::XY; QString offset="0";
    Authoring::AuthorId faceFeature; int faceIndex=-1;
    Authoring::AuthorId planeRef;        // R5: a FluidDesign construction plane id; empty when none
    SketchSource source;                 // D-259: kind section | profile | dxf
    QVector<SketchPoint> points; QVector<SketchEntity> entities; QVector<SketchConstraint> constraints;
    QJsonObject toJson() const;
    static std::optional<Sketch> fromJson(const QJsonObject &,QString *error);
};
QString constraintName(ConstraintKind);
}
