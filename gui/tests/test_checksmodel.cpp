#include "unit.h"
#include "fluid/checksmodel.h"
#include <QElapsedTimer>
using namespace Fluid;
namespace {
FluidDesign channel()
{
    auto d = FluidDesign::empty(); d.gravity.enabled = false; d.mesh.targetLength = "0.1";
    Sketch s; s.id = Authoring::newAuthorId(); s.name = "Profile"; s.points = {{0, 0, 0}};
    SketchEntity e; e.id = 0; e.centre = 0; e.radius = 1; e.kind = EntityKind::Circle; s.entities = {e}; d.sketches = {s};
    Feature wall; wall.id = Authoring::newAuthorId(); wall.name = "Wall"; wall.kind = FeatureKind::Extrude; wall.role = Role::Wall; wall.sketch = s.id; wall.distance = "20"; wall.dims = {{"tube", "inside"}};
    Feature seed; seed.id = Authoring::newAuthorId(); seed.name = "Seed"; seed.kind = FeatureKind::FluidShape; seed.fluid = d.fluids[1].id;
    seed.dims = {{"host", wall.id}, {"shape", "plug"}, {"volume", "2"}, {"anchor_w", "10"}};
    d.features = {wall, seed}; d.angles = {{seed.fluid, wall.id, "60"}};
    return d;
}
}
UNIT_SUITE(checksmodel)
{
    const auto good = channel();
    auto rows = checkRows(good);
    u.check(rows.isEmpty() && generateBlock(rows).isEmpty() && checkChipText(checkCounts(rows)) == "No issues", "a valid channel has no rows and may generate");
    auto bad = good;
    bad.features[1].dims["host"] = "missing";       // error with a fix
    bad.angles[0].degrees = "95";                    // info: nonwetting outside the validated range
    rows = checkRows(bad);
    bool ordered = true;
    for (int i = 1; i < rows.size(); ++i) ordered &= int(rows[i - 1].check.severity) >= int(rows[i].check.severity);
    u.check(!rows.isEmpty() && rows.first().check.severity == DesignCheck::Error && ordered, "errors sort first, then warnings, then info");
    const auto counts = checkCounts(rows);
    u.check(counts.errors >= 1 && checkChipText(counts).startsWith(QString::number(counts.errors) + " error"), "chip counts errors: " + checkChipText(counts));
    u.check(!generateBlock(rows).isEmpty() && generateBlock(rows) == rows.first().check.message, "Generate is blocked by the first error");
    bool hostRow = false;
    for (const auto &r : rows) if (r.check.code == "host_missing") hostRow = r.featureName == "Seed" && !r.check.fix.isEmpty();
    u.check(hostRow, "rows name their feature");
    // pick_host needs a choice, so it is not an automatic edit: only fixes that apply are enabled.
    for (const auto &r : rows) if (!r.check.fix.isEmpty() && r.check.fix != "fillet_corners") u.check(r.fixEnabled == applyRowFix(bad, r.check).has_value(), "fix enablement follows the fix for " + r.check.code);
    bool picked = false;
    for (const auto &r : rows) if (r.check.code == "host_missing") { const auto fixed = applyRowFix(bad, r.check); picked = fixed && fixed->features[1].dims.value("host") == good.features[0].id; }
    u.check(picked, "pick_host chooses the only Tube wall");
    auto blob = good; blob.features[1].dims = {{"host", good.features[0].id}, {"shape", "blob"}, {"centre", "3,0,10"}, {"radius", "0.1"}};
    const auto blobBytes = blob.serialize();
    rows = checkRows(blob);
    for (const auto &r : rows) applyRowFix(blob, r.check);
    u.check(blob.serialize() == blobBytes, "checkRows and applyRowFix never change the source design");
    bool outside = false;
    for (const auto &r : rows) if (r.check.code == "seed_outside") outside = r.fixEnabled;
    u.check(outside, "seed_outside offers an applicable fix");
    for (const auto &r : rows) if (r.check.code == "seed_outside") {
        const auto fixed = applyRowFix(blob, r.check);
        bool cleared = fixed.has_value();
        if (fixed) for (const auto &c : designChecks(*fixed)) cleared &= c.code != "seed_outside";
        u.check(cleared, "move_anchor puts the blob centre back inside the wall: " + (fixed ? fixed->features[1].dims.value("centre") : QString()));
    }
    // Budget: 50 features under 20 ms (pure call, plan 5.2).
    auto many = good;
    for (int i = 0; i < 48; ++i) { auto extra = good.features[1]; extra.id = Authoring::newAuthorId(); extra.name = QString("Shape %1").arg(i); extra.suppressed = true; many.features << extra; }
    QElapsedTimer clock; clock.start(); checkRows(many); const double ms = clock.nsecsElapsed() / 1e6;
    u.check(ms < 20, QString("50 features check in %1 ms (under 20)").arg(ms));
}
