#include "renderrules.h"
#include <cmath>
RenderRules::Style RenderRules::rules(ViewPresentation::Style s, bool hidden)
{
    using S = ViewPresentation::Style;
    switch (s) {
    case S::Engine: return {hidden, false, false, true};
    case S::Shaded: return {true, false, false, false};
    case S::ShadedEdges: return {true, false, true, false};
    case S::Wireframe: return {false, false, true, false};
    case S::HiddenLine: return {true, true, true, false};
    }
    return {hidden, false, false, true};
}
RenderRules::EdgeClass RenderRules::edgeClass(qint32 t)
{
    // src/extern.h EBITS and the screen backend's priority order.
    t &= 0xFF;
    if (t & 0x40) return EdgeClass::Bare;
    if (t & 0x10) return EdgeClass::Fixed;
    if (t & 0x20) return EdgeClass::Constraint;
    if (t & 0x08) return EdgeClass::Boundary;
    if (t & 0x04) return EdgeClass::Single;
    if (t & 0x02) return EdgeClass::Triple;
    return EdgeClass::Regular;
}
QColor RenderRules::edgeClassColor(EdgeClass c, const Theme::Tokens &t)
{
    switch (c) {
    case EdgeClass::Bare: return t.edgeBare;
    case EdgeClass::Fixed: return t.edgeFixed;
    case EdgeClass::Constraint: return t.edgeConstraint;
    case EdgeClass::Boundary: return t.edgeBoundary;
    case EdgeClass::Single: return t.edgeSingle;
    case EdgeClass::Triple: return t.edgeTriple;
    case EdgeClass::Regular: return t.text;
    }
    return t.text;
}
QString RenderRules::edgeClassName(EdgeClass c)
{
    switch (c) {
    case EdgeClass::Bare: return "bare";
    case EdgeClass::Fixed: return "fixed";
    case EdgeClass::Constraint: return "constraint";
    case EdgeClass::Boundary: return "boundary";
    case EdgeClass::Single: return "single";
    case EdgeClass::Triple: return "triple";
    case EdgeClass::Regular: return "regular";
    }
    return "regular";
}
double RenderRules::gridSpacing(double extent)
{
    if (!(extent > 0) || !std::isfinite(extent)) return 0;
    const double target = extent / 10;
    if (!(target > 0)) return 0;
    const double power = std::pow(10.0, std::floor(std::log10(target)));
    for (double m : {5.0, 2.0, 1.0}) if (m * power <= target * (1 + 1e-12)) return m * power;
    return power;
}
void RenderRules::shrinkToward(const double c[3], double f, double p[3])
{
    for (int k = 0; k < 3; ++k) p[k] = c[k] + (1 - f) * (p[k] - c[k]);
}
