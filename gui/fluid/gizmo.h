#pragma once
#include "designscene.h"
#include <QMatrix4x4>
#include <QSize>
#include <QPointF>
namespace Fluid {
struct DesignPick {bool hit=false;Id feature;int face=-1;Vec3 point;Vec3 normal;};
DesignPick pickDesign(const DesignScene &,const QMatrix4x4 &clip,const QSize &pixels,const QPointF &pixel, bool facesOnly = false);
struct Placement {Vec3 origin;Vec3 axis;double degrees;};
Placement placeOnFace(const Feature &,const Face &moving,const Face &target,const Vec3 &targetPoint);
double axisDragDistance(const QMatrix4x4 &,const QSize &,const Vec3 &anchor,const Vec3 &axis,QPointF from,QPointF to);
}
