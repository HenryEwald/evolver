#pragma once
#include "prismwall.h"
namespace Fluid {
// CC-9: the axis pin is always fixed; flat and turn stay info_only until the
// stability probe fixes them. Ellipse sides are curved, so their drift shows (U-8).
QStringList rigidPins(const PrismProfile &, const QVector<int> &patches);   // subset of axis, flat, turn
Vec3 flatDirection(const PrismProfile &, int patch);                        // unit direction of a flat patch; otherwise the first flat
bool hasFlatDirection(const PrismProfile &);
}