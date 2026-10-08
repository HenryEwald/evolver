#include "unit.h"
#include "fluid/designsection.h"
using namespace Fluid;
UNIT_SUITE(designSection)
{
    const double low[3] = {-1, 0, 2};
    const double high[3] = {3, 4, 10};
    auto section = centredSection(2, low, high);
    u.check(section.on && section.axis == 2, "centred section is on, on the chosen axis");
    u.near(section.offset, 6, 0, "centred through the middle of the bounds");
    auto plane = sectionPlane(section);
    u.near(plane.normal[2], 1, 0, "Z normal");
    u.near(plane.normal[0], 0, 0, "no X component");
    u.near(plane.offset, 6, 0, "plane offset is the position");
    const double below[3] = {0, 0, 5};
    const double above[3] = {0, 0, 7};
    const double on[3] = {0, 0, 6};
    u.check(!sectionDiscards(section, below), "below the plane is kept");
    u.check(sectionDiscards(section, above), "above the plane is discarded");
    u.check(!sectionDiscards(section, on), "a point on the plane is kept");
    section.flipped = true;
    u.check(sectionDiscards(section, below), "flip discards the other side");
    u.check(!sectionDiscards(section, above), "flip keeps the upper side");
    u.check(!sectionDiscards(section, on), "flip keeps points on the plane");
    u.near(sectionPlane(section).normal[2], -1, 0, "flipped normal");
    u.near(sectionPlane(section).offset, -6, 0, "flipped offset keeps the position");
    auto x = centredSection(0, low, high);
    x.offset = 1;
    const double left[3] = {0, 9, 9};
    const double right[3] = {2, 9, 9};
    u.check(!sectionDiscards(x, left) && sectionDiscards(x, right), "X axis tests the first coordinate only");
    auto y = centredSection(1, low, high);
    u.near(y.offset, 2, 0, "Y centre");
    u.near(sectionPlane(y).normal[1], 1, 0, "Y normal");
    const auto span = planeTravel(2, low, high);
    u.near(span.low, 1.6, 1e-12, "span low carries a 5 percent margin");
    u.near(span.high, 10.4, 1e-12, "span high carries a 5 percent margin");
    u.near(clampOffset(99, span), 10.4, 0, "offset clamps high");
    u.near(clampOffset(-99, span), 1.6, 0, "offset clamps low");
    u.near(clampOffset(5, span), 5, 0, "offset inside is kept");
    u.near(clampOffset(NAN, span), 6, 1e-12, "a non-finite offset falls back to the middle");
    const double flat[3] = {1, 1, 1};
    const auto degenerate = planeTravel(0, flat, flat);
    u.check(degenerate.high > degenerate.low, "a flat scene still has slider travel");
    u.check(centredSection(7, low, high).axis == 2, "an axis out of range is clamped");
}
