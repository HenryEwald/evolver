#pragma once
#include <QPointF>
#include <cmath>

namespace WheelGeometry {
constexpr int hub = 8;
constexpr int diameter = 348;

// Both the painter and pointer use logical pixels. Top is 0, then clockwise.
inline int sector(QPointF point, int side)
{
    if (side<=0) return -1;
    const auto v=(point-QPointF(side/2.0,side/2.0))*(double(diameter)/side);
    const double radius=std::hypot(v.x(),v.y());
    if (radius>171) return -1;
    if (radius<67) return hub;
    const double angle=std::atan2(v.x(),-v.y())*180/3.141592653589793;
    return int(std::floor((angle+360+22.5)/45))%8;
}
}
