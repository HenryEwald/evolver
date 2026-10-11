// gui/tests/test_savereview.cpp
#include "unit.h"
#include "fluid/savereview.h"
using namespace Fluid;

UNIT_SUITE(saveReview)
{
    const auto issues = saveIssues({"liquid Extrude 1 has no support under gravity", "liquid Extrude 1 has no support under gravity"},
                                   {"target edge length 0.25 is too large for the smallest face; 0.075 was used", "something new"});
    u.check(issues.size() == 3, "repeated messages are listed once");
    if (issues.size() == 3) {
        u.check(issues[0].error && issues[0].title == "Liquid has nothing to rest on" && issues[0].hint.contains("Plate"), "unsupported liquid explains how to support it");
        u.check(issues[0].detail.contains("Extrude 1"), "the generator message is kept as detail");
        u.check(!issues[1].error && issues[1].title == "Mesh length reduced", "the mesh fallback is a warning");
        u.check(!issues[2].error && issues[2].title == "Warning" && issues[2].hint.isEmpty(), "an unknown warning keeps its own text");
    }
    u.check(saveIssues({}, {}).isEmpty(), "nothing to review");
    u.check(saveIssues({"partially coincident faces between A and B require an intersection and are refused"}, {})[0].hint.contains("strictly inside"), "partial overlap advice");
}
