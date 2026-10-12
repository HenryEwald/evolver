#pragma once
#include "obstacle.h"
namespace Fluid {
// PT-6/D-189: crossing geometry for each physical coplanar connected union.
// Results retain input order/count and each input's h; distances still use inputs.
// Frames/pieces use the first member's basis, with CCW restored after reflection.
// Touching unequal h and overlapping interiors are unsupported and return empty.
QVector<PlateObstacle> obstacleCrossingGroups(const QVector<PlateObstacle> &,
                                             QStringList *errors = nullptr);
}
