#include "unit.h"
#include "fluid/evaluator.h"
using namespace Fluid;
UNIT_SUITE(fluidEvaluator)
{
    FluidDesign d = FluidDesign::empty();
    d.parameters = {{Authoring::newAuthorId(), "r", "3", false}, {Authoring::newAuthorId(), "h", "2*r+1", false}};
    Evaluator e(d); QString why;
    u.near(e.value("h", &why).value_or(NAN), 7, 0, "parameter defined from another parameter");
    u.near(e.value("sqrt(r^2+16)", &why).value_or(NAN), 5, 1e-15, "functions and powers");
    u.near(e.length("h", &why).value_or(NAN), 0.007, 1e-18, "length in metres (mm design)");
    u.check(!e.value("q+1", &why) && why.contains("q"), "undefined name refused and named");
    d.parameters = {{Authoring::newAuthorId(), "a", "b+1", false}, {Authoring::newAuthorId(), "b", "a+1", false}};
    Evaluator c(d);
    u.check(!c.value("a", &why) && c.diagnostics().join(" ").contains("circular"), "circular parameter");
}
