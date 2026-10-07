// gui/fluid/originplanes.h
#pragma once
#include "wallfields.h"
#include <QMatrix4x4>
#include <QPointF>
#include <QSize>
namespace Fluid {
// The three origin planes offered for a new sketch, in SketchPlane order.
enum class OriginPlane { None = -1, XY = 0, XZ = 1, YZ = 2 };
// The origin plane a ray hits first: the nearest positive ray parameter whose
// hit lies inside the plane's square of half-size `halfSize` centred on the
// origin. `t`, when given, receives that parameter.
OriginPlane hitOriginPlane(const Vec3 &origin, const Vec3 &direction, double halfSize, double *t = nullptr);
// The same test for a widget pixel, through a clip matrix (projection times
// model-view), the way pickDesign turns a pixel into a ray. `point`, when
// given, receives the model point hit.
OriginPlane originPlaneAt(const QMatrix4x4 &clip, const QSize &pixels, const QPointF &pixel, double halfSize, Vec3 *point = nullptr);
}
