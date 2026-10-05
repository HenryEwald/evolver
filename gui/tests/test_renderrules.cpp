#include "unit.h"
#include "renderrules.h"
using namespace RenderRules;
UNIT_SUITE(renderRules)
{
    using S = ViewPresentation::Style;
    u.check(rules(S::Engine, false).fills == false && rules(S::Engine, true).fills, "Engine follows hidden-surface flag");
    u.check(rules(S::Engine, true).engineEdges && !rules(S::Engine, true).allEdges, "Engine keeps engine edge rules");
    u.check(rules(S::Shaded, false).fills && !rules(S::Shaded, false).allEdges, "Shaded: fills only");
    u.check(rules(S::ShadedEdges, false).fills && rules(S::ShadedEdges, false).allEdges, "Shaded with edges");
    u.check(!rules(S::Wireframe, true).fills && rules(S::Wireframe, true).allEdges, "Wireframe");
    u.check(rules(S::HiddenLine, false).fillsAsBackground && rules(S::HiddenLine, false).allEdges, "Hidden line");
    u.check(edgeClass(0x40 | 0x10) == EdgeClass::Bare, "BARE wins over FIXED");
    u.check(edgeClass(0x10 | 0x20) == EdgeClass::Fixed, "FIXED wins over CONSTRAINT");
    u.check(edgeClass(0x20 | 0x08) == EdgeClass::Constraint, "CONSTRAINT wins over BOUNDARY");
    u.check(edgeClass(0x08 | 0x04) == EdgeClass::Boundary, "BOUNDARY wins over SINGLE");
    u.check(edgeClass(0x04 | 0x02) == EdgeClass::Single, "SINGLE wins over TRIPLE");
    u.check(edgeClass(0x02) == EdgeClass::Triple && edgeClass(0x01) == EdgeClass::Regular, "TRIPLE, REGULAR");
    u.check(edgeClass(0x100 | 0x01) == EdgeClass::Regular, "label bits ignored");
    u.near(gridSpacing(1), 0.1, 1e-15, "grid 1 -> 0.1"); u.near(gridSpacing(3), 0.2, 1e-15, "grid 3 -> 0.2");
    u.near(gridSpacing(7), 0.5, 1e-15, "grid 7 -> 0.5"); u.near(gridSpacing(0.03), 0.002, 1e-18, "grid 0.03 -> 0.002");
    u.near(gridSpacing(0), 0, 0, "grid 0 -> 0");
    u.near(gridSpacing(-1), 0, 0, "negative extent");
    u.near(gridSpacing(INFINITY), 0, 0, "infinite extent");
    u.near(gridSpacing(NAN), 0, 0, "NaN extent");
    for (auto c : {EdgeClass::Bare, EdgeClass::Fixed, EdgeClass::Constraint, EdgeClass::Boundary,
                   EdgeClass::Single, EdgeClass::Triple, EdgeClass::Regular}) {
        u.check(!edgeClassName(c).isEmpty(), "class has a name");
        u.check(edgeClassColor(c, Theme::tokens(Theme::Scheme::Dark)).isValid(), "class has a colour");
    }
    u.check(edgeClassName(EdgeClass::Constraint)=="constraint", "constraint label is explicit");
    for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}) {
        const auto &t=Theme::tokens(scheme);
        u.check(edgeClassColor(EdgeClass::Constraint,t)==t.edgeConstraint,"constraint uses its theme token");
    }
    double p[3] = {1, 0, 0}; const double c[3] = {0, 0, 0}; shrinkToward(c, 0.2, p);
    u.near(p[0], 0.8, 1e-15, "shrink by 0.2");
}
