// Plan 2026-12-05 step 4 (audit handoff R9, section 8): coaxial
// three-interface Young-Laplace seed for a stacked two-liquid floor design.
#include "unit.h"
#include "fluid/generator.h"
#include "fluid/junctionchecks.h"
#include "fluid/lensseed.h"
#include "fluid/templates.h"
#include <cmath>
using namespace Fluid;
namespace {
// Template 10 in its generated model units (lens_drop_ref.py's constants).
LensProblem templateTen()
{
    LensProblem p;
    p.sWA = 1; p.sOA = 0.41237113402061859; p.sWO = 0.68728522336769771;
    p.bLower = 1; p.bUpper = 0.85134492671057138;
    p.theta = 60 * M_PI / 180;
    p.vLower = p.vUpper = 0.34826558916938311;
    return p;
}
bool near(double a, double b, double relative) { return std::fabs(a - b) <= relative * std::max(1.0, std::fabs(b)); }
}
UNIT_SUITE(fluidLensSolve)
{
    // lens_drop_ref.py 0.34826558916938311 0.34826558916938311 (handoff section 15).
    const auto lens = solveLens(templateTen());
    u.check(lens.ok, "template 10 lens solves: " + lens.why);
    u.check(lens.residual < 1e-11, "residual " + QString::number(lens.residual, 'g', 3));
    u.check(near(lens.energy, 1.98932801033, 1e-10), QString("energy %1 against 1.98932801033").arg(lens.energy, 0, 'g', 13));
    u.check(near(lens.pLower, 2.54610047561, 1e-9) && near(lens.pUpper, 1.53653314307, 1e-9), QString("pressures %1 %2").arg(lens.pLower, 0, 'g', 12).arg(lens.pUpper, 0, 'g', 12));
    u.check(near(lens.floorR, 0.783196389554, 1e-9) && near(lens.apexWO, 0.301218168068, 1e-9) && near(lens.apexOA, 0.631301014568, 1e-9),
            QString("floor r %1, apexes %2 %3").arg(lens.floorR, 0, 'g', 12).arg(lens.apexWO, 0, 'g', 12).arg(lens.apexOA, 0, 'g', 12));
    u.check(near(lens.ringR, 0.699383172117, 1e-9) && near(lens.ringZ, 0.116202762274, 1e-9), QString("ring %1 %2").arg(lens.ringR, 0, 'g', 12).arg(lens.ringZ, 0, 'g', 12));
    u.check(std::fabs(lens.angle[0] - 161.339533) < 1e-5 && std::fabs(lens.angle[1] - 50.886830) < 1e-5 && std::fabs(lens.angle[2] - 147.773636) < 1e-5,
            QString("ring angles %1/%2/%3").arg(lens.angle[0], 0, 'f', 6).arg(lens.angle[1], 0, 'f', 6).arg(lens.angle[2], 0, 'f', 6));
    u.check(std::fabs(lens.wa.rAt(0) - lens.floorR) < 1e-15 && std::fabs(lens.wo.rAt(lens.wo.length) - lens.ringR) < 1e-12 && std::fabs(lens.oa.zAt(lens.oa.length) - lens.ringZ) < 1e-12,
            "the stored meridians end at the floor contact and the ring");
    // Zero gravity, equal tensions: a symmetric triple ring at 120 degrees.
    auto equal = templateTen();
    equal.sWA = equal.sWO = equal.sOA = 1; equal.bLower = equal.bUpper = 0;
    for (double degrees : {30.0, 45.0, 60.0, 90.0}) {
        equal.theta = degrees * M_PI / 180;
        const auto symmetric = solveLens(equal);
        // Every root meets at 120 degrees. From 60 degrees on, the upper cap
        // overhangs its ring, which the seed map refuses (the root check).
        const bool angles = std::fabs(symmetric.angle[0] - 120) < 1e-6 && std::fabs(symmetric.angle[1] - 120) < 1e-6 && std::fabs(symmetric.angle[2] - 120) < 1e-6;
        u.check(angles && symmetric.ok == (degrees < 50) && (symmetric.ok || symmetric.why == "a lens interface folds back over the axis"),
                QString("equal tensions, zero gravity, %1 deg: 120 degrees, %2").arg(degrees).arg(symmetric.ok ? QString("accepted") : symmetric.why));
    }
    // A spreading oil (oil/air + water/oil < water/air) has no lens.
    auto spread = templateTen();
    spread.sOA = 0.2; spread.sWO = 0.2;
    const auto none = solveLens(spread);
    u.check(!none.ok && !none.why.isEmpty(), "no lens when the upper liquid spreads: " + none.why);
}
UNIT_SUITE(fluidLensSeed)
{
    QString why;
    const auto layers = loadTemplate(":/fluid/templates/10-two-layer.fe", &why);
    u.check(layers.has_value(), "two-layer template loads " + why);
    if (!layers) return;
    const auto study = generate(*layers);
    u.check(study.errors.isEmpty() && study.lensSeed.applied, "template 10 is seeded on its lens: " + study.lensSeed.why);
    u.check(study.provenance.endsWith("\n// coaxial three-interface Young-Laplace lens seed"), "provenance names the lens seed");
    u.check(near(study.lensSeed.energy, 1.98932801033, 1e-10), "the lens energy is the reference");
    // Topology is the stacked seed's: 1544 vertices, 38 triple edges.
    const auto seed = seedJunctionSectors(*layers, study);
    u.check(study.model.vertices.size() == 1544 && seed.junctions.size() == 1 && seed.junctions[0].edges == 38,
            QString("same mesh: %1 vertices").arg(study.model.vertices.size()));
    if (seed.junctions.size() == 1) {
        const auto &j = seed.junctions[0];
        auto mean = [&](const QString &n) { for (int i = 0; i < 3; ++i) if (j.name[i] == n) return j.mean[i]; return double(NAN); };
        u.check(std::fabs(mean("Water layer") - 161.34) < 10 && std::fabs(mean("Oil layer") - 50.89) < 10 && std::fabs(mean("Air") - 147.77) < 10,
                QString("seed sectors %1/%2/%3 near the Neumann angles").arg(mean("Water layer"), 0, 'f', 2).arg(mean("Oil layer"), 0, 'f', 2).arg(mean("Air"), 0, 'f', 2));
        u.check(j.imbalance < 0.1, "imbalance " + QString::number(j.imbalance, 'f', 4));
    }
    bool warned = false;
    for (const auto &w : study.warnings) warned |= w.startsWith("Seed junction");
    u.check(!warned, "no seed-junction warning on the lens seed");
    // Contact vertices stay on the floor and sit on the solved contact radius.
    double low = INFINITY, high = -INFINITY, ringZ = NAN;
    for (const auto &v : study.model.vertices) {
        const double x = v.coordinates[0].toDouble(), y = v.coordinates[1].toDouble(), z = v.coordinates[2].toDouble();
        if (z == 0) { low = std::min(low, std::hypot(x, y)); high = std::max(high, std::hypot(x, y)); }
        if (std::fabs(std::hypot(x, y) - study.lensSeed.ringR) < 1e-12) ringZ = z;
    }
    u.check(near(low, study.lensSeed.floorR, 1e-12) && near(high, study.lensSeed.floorR, 1e-12), QString("floor contact radius %1..%2").arg(low, 0, 'g', 12).arg(high, 0, 'g', 12));
    u.check(near(ringZ, study.lensSeed.ringZ, 1e-12), "ring vertices at the solved ring height");
    // Fallbacks keep the stacked cylinders byte for byte.
    auto stackedBytes = [](FluidDesign d) {
        const auto s = generate(d);
        return QPair<QByteArray, QString>(emitDatafile(s), s.lensSeed.applied ? QString() : s.lensSeed.why);
    };
    {
        auto rotated = *layers;
        for (auto &f : rotated.features) if (f.role == Role::Liquid) f.rotationDegrees = "15";
        const auto r = stackedBytes(rotated);
        u.check(r.second == "rotated cylinder", "rotated cylinders keep their seed: " + r.second);
    }
    {
        auto spreading = *layers;
        for (auto &f : spreading.fluids) if (f.name == "Light oil") f.tension = "20";
        spreading.tensions[0].tension = "20";
        const auto r = stackedBytes(spreading);
        u.check(r.second == "no strict tension triangle", "a spreading oil keeps the seed: " + r.second);
        u.check(!r.first.contains("Young-Laplace lens seed"), "and its bytes name no lens");
    }
    {
        auto sideways = *layers;
        sideways.gravity.direction = {"1", "0", "-1"};
        const auto r = stackedBytes(sideways);
        u.check(r.second == "gravity is not along -z", "oblique gravity keeps the seed: " + r.second);
    }
    {
        auto narrow = *layers;
        for (auto &f : narrow.features) if (f.name == "Oil layer") f.dims["radius"] = "1.4";
        const auto s = generate(narrow);
        u.check(!s.lensSeed.applied, "unequal radii keep the seed: " + (s.errors.isEmpty() ? s.lensSeed.why : s.errors.join("; ")));
    }
    {
        auto swapped = *layers;
        std::swap(swapped.tensions[0].a, swapped.tensions[0].b);
        const auto s = generate(swapped);
        u.check(s.lensSeed.applied && near(s.lensSeed.energy, study.lensSeed.energy, 1e-12), "the tension entry's order does not matter");
    }
    // The single-body, double-bubble and bubble-in-drop templates are untouched.
    for (const auto &t : {"01-sessile-drop", "11-bubble-in-drop", "12-double-bubble"}) {
        const auto d = loadTemplate(QString(":/fluid/templates/") + t + ".fe", &why);
        if (!d) { u.check(false, QString("load ") + t); continue; }
        const auto s = generate(*d);
        u.check(!s.lensSeed.applied, QString(t) + " keeps its seed: " + (s.lensSeed.why.isEmpty() ? QString("not considered") : s.lensSeed.why));
    }
}
