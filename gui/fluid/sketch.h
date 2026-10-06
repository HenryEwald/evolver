#pragma once
#include "../authoring/modeldocument.h"
namespace Fluid {
enum class SketchPlane { XY, XZ, YZ, Face };
struct SketchPoint { int id; double x, y; };
enum class EntityKind { Line, Arc, Circle };
struct SketchEntity { int id; EntityKind kind; int a=-1,b=-1,centre=-1; double radius=0; bool construction=false; };
enum class ConstraintKind { Coincident, Horizontal, Vertical, Parallel, Perpendicular, Tangent, Equal, Symmetric, Fixed,
    PointOnEntity, Distance, HorizontalDistance, VerticalDistance, Radius, Diameter, Angle };
struct SketchConstraint { int id; ConstraintKind kind; QVector<int> refs; QString expression; };
struct Sketch {
    Authoring::AuthorId id; QString name; SketchPlane plane=SketchPlane::XY; QString offset="0";
    Authoring::AuthorId faceFeature; int faceIndex=-1;
    QVector<SketchPoint> points; QVector<SketchEntity> entities; QVector<SketchConstraint> constraints;
    QJsonObject toJson() const;
    static std::optional<Sketch> fromJson(const QJsonObject &,QString *error);
};
QString constraintName(ConstraintKind);
}
