// gui/fluid/sketchsnap.h
#pragma once
#include "sketch.h"
#include <QPointF>
#include <optional>
namespace Fluid {
enum class SnapKind { None, Endpoint, Centre, Midpoint, Intersection, Tangent, OnCurve, Grid };
struct Snap {
    SnapKind kind = SnapKind::None;
    QPointF point;           // sketch units
    int pointId = -1;        // Endpoint, Centre
    int entityId = -1;       // Midpoint, Tangent, OnCurve; Intersection: first curve
    int otherEntityId = -1;  // Intersection: second curve
};
struct SnapSettings {
    bool enabled = true;
    bool endpoint = true;
    bool centre = true;
    bool midpoint = true;
    bool intersection = true;
    bool tangent = true;
    bool nearest = true;
    bool grid = true;
    double radiusPixels = 10;    // logical pixels (RD-5)
};
struct SnapQuery {
    QPointF cursor;
    double pixelsPerUnit = 1;
    std::optional<QPointF> from;     // pending entity start, for Tangent
    int ignoreEntity = -1;
    int ignorePoint = -1;
};
double adaptiveGridStep(double pixelsPerUnit);
Snap findSnap(const Sketch &, const SnapQuery &, const SnapSettings &);
double distanceToEntity(const Sketch &, int entityId, QPointF p);
QPointF pointPosition(const Sketch &, int pointId);
QString snapName(SnapKind);
}
