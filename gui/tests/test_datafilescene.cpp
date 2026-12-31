// gui/tests/test_datafilescene.cpp
#include "unit.h"
#include "fluid/datafilescene.h"
#include "fluid/datafiledoc.h"
#include "fluid/vanefield.h"
UNIT_SUITE(vaneFieldHandoff)
{
    using namespace Fluid;
    auto d=FluidDesign::empty();
    d.userText="// vanetank-zero-thickness.fe -- Phase A CLI hand reference\n"
        "parameter BO = 0\nparameter AX = 0\nparameter AY = 1\nparameter AZ = 0\n"
        "quantity accel energy method facet_vector_integral global\nvector_integrand:\n"
        "q1: -BO*(AX*x+AY*y+AZ*z)^2/2*AX\nq2: -BO*(AX*x+AY*y+AZ*z)^2/2*AY\n"
        "q3: -BO*(AX*x+AY*y+AZ*z)^2/2*AZ\nvertices\n1 0 0 0\nread\n";
    importVaneField(d);
    QStringList errors;
    u.check(d.gravity.direction.y=="-1"&&composeDatafile(d,{},&errors)==d.userText,
            "untouched hand reference keeps the original bytes");
    d.gravity.bond="0.25";d.gravity.direction={"1","0","0"};
    const auto first=composeDatafile(d,{},&errors);
    u.check(errors.isEmpty()&&first.contains("BO := 0.25; AX := -1;")&&!first.contains("ggbond_gas"),
            "uniform editing updates the gas load with opposite sign");
    auto decoded=readDesignFile(first);
    u.check(decoded.userText==d.userText&&decoded.design&&decoded.design->gravity.bond=="0.25","round trip keeps hand source and settings");
    d.acceleration.model="gradient";d.gravity.enabled=false;d.acceleration.omega="0.5";
    const auto gradient=composeDatafile(d,{},&errors);
    u.check(errors.isEmpty()&&gradient.contains("BO := 0;")&&gradient.contains("ggbond_gas = -0.25"),
            "gradient-only removes uniform load");
    d.userText.replace("quantity accel","quantity other");
    composeDatafile(d,{},&errors);
    u.check(!errors.isEmpty(),"unrecognised equations cannot silently ignore field changes");
    auto plain=FluidDesign::empty();plain.userText="vertices\n1 0 0 0\nread\n";
    errors.clear();
    u.check(composeDatafile(plain,{},&errors)==plain.userText,"plain file gains no metadata without edits");
    plain.mesh.targetLength="0.123";plain.study.iterations=35;
    const auto settings=readDesignFile(composeDatafile(plain,{},&errors));
    u.check(settings.design&&settings.design->mesh.targetLength=="0.123"&&settings.design->study.iterations==35&&
            settings.userText==plain.userText&&errors.isEmpty(),"source-only mesh and study settings survive as metadata");
}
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
    // Counts describe the text that was drawn.
    const Fluid::DatafileScene noFacets = Fluid::datafileScene("vertices\n1 0 0 0\n2 1 0 0\nedges\n1 1 2\n", Theme::tokens(Theme::Scheme::Dark));
    u.check(noFacets.summary.contains("2 vertices") && noFacets.summary.contains("1 edge") && noFacets.summary.contains("0 facets"), "counts follow the text");
    // Length unit scaling.
    u.near(Fluid::datafileUnitScale("m"), 1.0, 1e-15, "metre scale");
    u.near(Fluid::datafileUnitScale("mm"), 0.001, 1e-15, "millimetre scale");
    u.near(Fluid::datafileUnitScale("no-such-unit"), 1.0, 1e-15, "unknown unit scale is 1");
    Fluid::DatafileScene scaled = Fluid::datafileScene(text, Theme::tokens(Theme::Scheme::Dark));
    Fluid::scaleDatafileScene(scaled, 0.001);
    u.near(scaled.scene.lines.value(0)[3], 0.001, 1e-9, "line coordinates scale");
    u.near(scaled.scene.triangles.value(0).p[1][0], 0.001, 1e-9, "triangle coordinates scale");
    u.near(scaled.scene.high[0], 0.001, 1e-12, "bounds scale");
}

UNIT_SUITE(generatedCache)
{
    Fluid::GeneratedCache cache;
    int calls = 0;
    const auto generate = [&calls] {
        ++calls;
        Fluid::GeneratedText text;
        text.text = "generated";
        text.l0 = 2.0;
        return text;
    };
    u.check(cache.find("a") == nullptr, "an empty cache has nothing");
    const auto first = cache.get("a", generate).text;
    cache.get("a", generate);
    cache.get("a", generate);
    u.check(first == "generated" && calls == 1 && cache.runs() == 1, "one generator run for the same design hash");
    cache.get("b", generate);
    u.check(calls == 2, "a new design hash generates again");
    Fluid::GeneratedText worker;
    worker.text = "from the worker";
    cache.store("c", worker);
    u.check(cache.get("c", generate).text == "from the worker" && calls == 2, "a stored worker result is reused without a run");
    u.check(cache.find("b") == nullptr, "the cache holds the current design only");
}
