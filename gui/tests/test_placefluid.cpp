#include "unit.h"
#include "fluidfixture.h"
#include "fluid/generator.h"
#include "fluid/placefluid.h"
#include "fluid/fluidshape.h"
#include "fluid/vecmath.h"
#include <cmath>
using namespace Fluid;
namespace {
FluidDesign channel(bool ellipse)
{
    auto d = FluidDesign::empty(); d.gravity.enabled = false; d.mesh.targetLength = "0.3";
    Sketch s; s.id = Authoring::newAuthorId(); s.name = "Profile"; s.points = {{0, 0, 0}, {1, 2, 0}};
    SketchEntity e; e.id = 0; e.centre = 0; e.radius = 1; e.kind = ellipse ? EntityKind::Ellipse : EntityKind::Circle; e.a = ellipse ? 1 : -1; s.entities = {e}; d.sketches = {s};
    Feature wall; wall.id = Authoring::newAuthorId(); wall.name = "Tube"; wall.kind = FeatureKind::Extrude; wall.role = Role::Wall; wall.sketch = s.id;
    wall.distance = "20"; wall.dims = {{"tube", "inside"}, {"extent", "infinite"}};
    d.features = {wall}; d.angles = {{d.fluids[1].id, wall.id, "60"}};
    return d;
}
}
UNIT_SUITE(placefluid)
{
    const auto d = channel(true);
    const Id tube = d.features[0].id;
    u.check(tubeWallHosts(d) == QVector<Id>{tube}, "the Tube wall is the only host");
    Feature probe; probe.dims["host"] = tube; QString why;
    const auto host = fluidShapeHost(d, probe, &why);
    u.check(host.has_value(), "ellipse host: " + why);
    if (host) {
        for (double s : {0.0, 0.1, 0.37, 0.5, 0.93}) {
            const double w = 0.004;
            const Vec3 onWall = prismPoint(*host, s, w);
            const Vec3 nearby = onWall - prismNormal(*host, onWall) * 1e-4;
            const auto a = nearestWallAnchor(*host, nearby);
            const Vec3 back = a ? prismPoint(*host, a->first, a->second) : Vec3{NAN, NAN, NAN};
            u.check(a && norm(back - onWall) < 1e-6 && std::fabs(a->second - w) < 1e-12, QString("anchor search recovers the wall point at s=%1").arg(s));
        }
        u.check(!nearestWallAnchor(*host, {NAN, 0, 0}), "a non-finite point has no anchor");
    }
    PlaceRequest r; r.host = tube; r.shape = "drop"; r.volume = "0.3";
    if (host) {
        const Vec3 click = prismPoint(*host, 0.25, 0);
        u.check(anchorFromPoint(d, r, click, &why) && std::fabs(r.anchorS.toDouble() - 0.25) < 1e-6, "a click on the wall sets anchor_s: " + why);
    }
    auto c = placeCandidate(d, r, &why);
    const Feature *made = c ? c->design.feature(c->feature) : nullptr;
    u.check(made && made->kind == FeatureKind::FluidShape && made->name == "Drop 1" && made->dims.value("shape") == "drop" && made->dims.value("host") == tube
            && made->dims.value("anchor_s") == r.anchorS && made->fluid == d.fluids[1].id, "candidate drop with its anchor and the liquid: " + why);
    u.check(c && c->suppressed.isEmpty() && d.features.size() == 1, "the source design is not changed");
    auto two = c ? c->design : d;
    PlaceRequest plug; plug.host = tube; plug.volume = "4";
    c = placeCandidate(two, plug, &why);
    u.check(c && c->suppressed == QStringList{"Drop 1"} && c->design.feature(two.features.last().id)->suppressed, "placing on the same host suppresses and names the other shape (CC-20)");
    PlaceRequest bad = plug; bad.host = "missing";
    u.check(!placeCandidate(d, bad, &why), "unknown host refused");
    bad = plug; bad.volumeMode = "normalized";
    u.check(!placeCandidate(d, bad, &why) && why.contains("report scales"), "V* needs report scales");
    bad = plug; bad.shape = "blob";
    u.check(!placeCandidate(d, bad, &why), "a blob needs its click and radius");
    bad = plug; bad.name = "Tube";
    u.check(!placeCandidate(d, bad, &why), "a taken name refused");

    int commits = 0; QString what; FluidDesign committed;
    PlaceFluidController ok(d, [&](const FluidDesign &after, const QString &text) { ++commits; what = text; committed = after; });
    ok.request = plug;
    u.check(ok.accept(&why) && commits == 1 && what == "Place plug" && committed.features.size() == 2 && ok.finished(), "OK commits once as Place plug: " + why);
    u.check(!ok.accept(&why) && commits == 1, "a closed controller does not commit again");
    PlaceFluidController cancel(d, [&](const FluidDesign &, const QString &) { ++commits; });
    cancel.request = plug; cancel.cancel();
    u.check(commits == 1 && cancel.finished() && !cancel.accept(&why), "Cancel commits nothing");
    PlaceFluidController big(d, [&](const FluidDesign &, const QString &) { ++commits; });
    big.request = r; big.request.volume = "50";
    u.check(!big.accept(&why) && commits == 1 && !why.isEmpty(), "an error check blocks OK: " + why);
    const auto blocked = placeCandidate(d, big.request, &why);
    u.check(blocked && placeBlocked(placeChecks(*blocked)), "the oversize drop's checks contain an error");

    {
        auto finite = channel(false);
        finite.mesh.targetLength = "0.14";
        finite.features[0].dims.remove("extent");
        finite.features[0].distance = "4";
        finite.features[0].symmetric = true;
        finite.sketches[0].entities[0].radius = 2;
        const Id source = addScaleneSeedSource(finite);
        PlaceRequest solid;
        solid.shape = "solid";
        solid.host = finite.features[0].id;
        solid.source = source;
        solid.volume = "1";
        auto candidate = placeCandidate(finite, solid, &why);
        u.check(candidate.has_value(), "closed construction candidate: " + why);
        if (candidate) {
            const auto *seed = candidate->design.feature(candidate->feature);
            const Evaluator evaluator(candidate->design);
            const auto mesh = fluidShapeMesh(candidate->design, *seed, evaluator, 0.14);
            u.check(mesh.errors.isEmpty() && mesh.loops.isEmpty() && !mesh.mesh.triangles.isEmpty(),
                    "closed scalene free seed: " + mesh.errors.join(", "));
            u.near(mesh.seedVolume, 1, 1e-8, "constructed volume");
            auto study = generate(candidate->design);
            u.check(study.errors.isEmpty() && study.model.bodies.size() == 1,
                    "source creates exactly one emitted liquid body: " + study.errors.join(", "));

            for (const auto &position : {Vec3Expr{"0.25","0.3","2"}, Vec3Expr{"2","0.3","0"}}) {
                auto bad = *candidate;
                for (auto &feature : bad.design.features)
                    if (feature.id == source) feature.origin = position;
                u.check(placeBlocked(placeChecks(bad)), "edited source intersects a Tube end or wall");
            }
            auto missing = *candidate;
            missing.design.features.removeIf([&](const Feature &feature) { return feature.id == source; });
            u.check(placeBlocked(placeChecks(missing)), "deleted source ID blocks placement");
        }
    }

    // Task 39: Browser grouping and the activation edit.
    {
        auto g = d;
        PlaceRequest a; a.host = tube; a.volume = "4";
        auto first = placeCandidate(g, a, &why); if (first) g = first->design;
        PlaceRequest b; b.host = tube; b.shape = "sleeve"; b.volume = "3";
        auto second = placeCandidate(g, b, &why); if (second) g = second->design;
        const auto groups = startingShapeGroups(g);
        u.check(groups.size() == 1 && groups[0].host == tube && groups[0].shapes.size() == 2 && !groups[0].shapes[0].active && groups[0].shapes[1].active,
                "one group under the Tube wall; the latest shape is the active one");
        const auto activated = groups.isEmpty() ? std::nullopt : activateShape(g, groups[0].shapes[0].id);
        const auto after = activated ? startingShapeGroups(*activated) : QVector<ShapeGroup>{};
        u.check(after.size() == 1 && after[0].shapes[0].active && !after[0].shapes[1].active, "activation unsuppresses one shape and suppresses the others");
        u.check(!groups.isEmpty() && !activateShape(g, groups[0].shapes[1].id), "activating the active shape changes nothing");
        u.check(!activateShape(g, tube), "a wall is not a starting shape");
    }
}
