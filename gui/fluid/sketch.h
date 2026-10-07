#pragma once
#include "../authoring/modeldocument.h"
#include <QPointF>
#include <optional>
namespace Fluid {
enum class SketchPlane { XY, XZ, YZ, Face };
struct SketchPoint { int id; double x, y; };
enum class EntityKind { Line, Arc, Circle };
struct SketchEntity { int id; EntityKind kind; int a=-1,b=-1,centre=-1; double radius=0; bool construction=false; };
enum class ConstraintKind { Coincident, Horizontal, Vertical, Parallel, Perpendicular, Tangent, Equal, Symmetric, Fixed,
    PointOnEntity, Distance, HorizontalDistance, VerticalDistance, Radius, Diameter, Angle,
    Midpoint, Concentric, Collinear };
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
struct Sketch {
    Authoring::AuthorId id; QString name; SketchPlane plane=SketchPlane::XY; QString offset="0";
    Authoring::AuthorId faceFeature; int faceIndex=-1;
    QVector<SketchPoint> points; QVector<SketchEntity> entities; QVector<SketchConstraint> constraints;
    QJsonObject toJson() const;
    static std::optional<Sketch> fromJson(const QJsonObject &,QString *error);
};
QString constraintName(ConstraintKind);
}
