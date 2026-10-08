#include "designsection.h"
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
int safeAxis(int axis)
{
    return std::clamp(axis, 0, 2);
}
}

SectionPlane sectionPlane(const DesignSection &section)
{
    SectionPlane plane;
    for (double &v : plane.normal)
        v = 0;
    plane.normal[safeAxis(section.axis)] = 1;
    plane.offset = section.offset;
    return section.flipped ? Section::flipped(plane) : plane;
}

PlaneTravel planeTravel(int axis, const double low[3], const double high[3])
{
    const int k = safeAxis(axis);
    const double lo = std::min(low[k], high[k]);
    const double hi = std::max(low[k], high[k]);
    const double margin = std::max((hi - lo) * 0.05, 1e-9);
    return {lo - margin, hi + margin};
}

double clampOffset(double offset, const PlaneTravel &span)
{
    if (!std::isfinite(offset))
        return (span.low + span.high) / 2;
    return std::clamp(offset, span.low, span.high);
}

DesignSection centredSection(int axis, const double low[3], const double high[3])
{
    DesignSection section;
    section.on = true;
    section.axis = safeAxis(axis);
    section.offset = (low[section.axis] + high[section.axis]) / 2;
    return section;
}

bool sectionDiscards(const DesignSection &section, const double point[3])
{
    return !Section::kept(sectionPlane(section), point);
}
}
