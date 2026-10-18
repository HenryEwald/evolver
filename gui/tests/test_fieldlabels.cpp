// gui/tests/test_fieldlabels.cpp
#include "unit.h"
#include "fluid/fieldlabels.h"

UNIT_SUITE(fieldLabels)
{
    using Fluid::fieldLabel;
    u.check(fieldLabel("origin_x") == "Origin X", "origin");
    u.check(fieldLabel("high_aspect") == "Top dome aspect", "dome aspect");
    u.check(fieldLabel("profile_index") == "Profile", "profile index");
    u.check(fieldLabel("tip_radius") == "Tip radius", "fallback capitalizes the first word");
    u.check(fieldLabel("copy_axis_x") == "Copy axis X", "fallback upper-cases a one-letter axis");
    u.check(fieldLabel("radius") == "Radius", "single word");
    u.check(fieldLabel("") == "", "empty key");
    u.check(Fluid::fieldTooltip("origin_x") == "Key: origin_x", "tooltip keeps the exact key");
}
