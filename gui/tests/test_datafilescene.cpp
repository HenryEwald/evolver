// gui/tests/test_datafilescene.cpp
#include "unit.h"
#include "fluid/datafilescene.h"
UNIT_SUITE(datafileScene)
{
    const QByteArray text =
        "vertices\n1 0 0 0\n2 1 0 0\n3 0 1 0\n"
        "edges\n1 1 2\n2 2 3\n3 3 1\n"
        "faces\n1 1 2 3\n";
    const Fluid::DatafileScene d = Fluid::datafileScene(text, Theme::tokens(Theme::Scheme::Dark));
    u.check(d.problems.isEmpty(), "imports without problems");
    u.check(d.scene.triangles.size() == 1 && d.scene.lines.size() == 3, "one facet and three edges");
    u.check(d.triangleOwner.value(0) == "facet 1", "triangle owner");
    u.check(d.ownerLines.value("facet 1") == qMakePair(9, 9), "facet 1 is on line 9");
    u.check(ownerAtLine(d, 5) == "edge 1", "line 5 belongs to edge 1");
    u.check(d.summary.contains("3 vertices"), "summary counts");
    const Fluid::DatafileScene broken = Fluid::datafileScene("vertices\n1 0 0\nedges\n1 1 7\n", Theme::tokens(Theme::Scheme::Dark));
    u.check(!broken.problems.isEmpty() && broken.scene.triangles.isEmpty(), "an import failure reports problems and draws nothing");
}
