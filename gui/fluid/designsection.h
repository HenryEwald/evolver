// gui/fluid/designsection.h
// Pure rules for the Design scene's local section plane (R5, INSPECT Section).
// Presentation only: the plane lives in the viewport, sends no engine command
// and is not part of the FluidDesign document. It reuses the engine
// viewport's SectionPlane shape (keep n.p <= offset, discard the rest) so the
// same fragment discard draws it, but none of that tool's engine commands.
#pragma once
#include "../sectiontool.h"
namespace Fluid {
struct DesignSection {
    bool on = false;
    int axis = 2;           // 0 X, 1 Y, 2 Z
    double offset = 0;      // position along the axis, in scene units
    bool flipped = false;   // false discards the side above the offset
};
struct PlaneTravel { double low = 0; double high = 0; };
// The plane the shader discards against; flipping keeps the position and swaps the discarded side.
SectionPlane sectionPlane(const DesignSection &);
// The slider's travel along an axis: the scene bounds, with a little margin.
PlaneTravel planeTravel(int axis, const double low[3], const double high[3]);
double clampOffset(double offset, const PlaneTravel &);
// A section on `axis` through the middle of the scene bounds.
DesignSection centredSection(int axis, const double low[3], const double high[3]);
// True when the point lies on the discarded side.
bool sectionDiscards(const DesignSection &, const double point[3]);
}
