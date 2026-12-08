// D-259 Task 21: whole-body classification and profile extraction.
#include "unit.h"
#include "cad/bodyconvert.h"
#include "cad/meshreaders.h"
#include "cad/recognise.h"
#include "fluid/vecmath.h"
#include <cmath>
using namespace Fluid;
using namespace Cad;

namespace {
QString num(double x) { return QString::number(x, 'g', 9); }
RefData vesselData()
{
    RefData d;
    QString format, error;
    auto m = readMesh(":/cad/vessel-binary.stl", {}, &format, &error);
    if (!m)
        return d;
    heal(*m, 1e-6, true);
    for (auto &p : m->v)
        p = p * 1e-3;
    d.mesh = *m;
    d.report = inspect(d.mesh);
    d.faces = recognise(d.mesh, {});
    return d;
}
// An open rectangular channel 100 x 20 x 10 mm along x, normals outward.
RefData channelData()
{
    RefData d;
    const double y = 0.01, z = 0.005;
    const Vec3 c[4] = {{0, -y, -z}, {0, y, -z}, {0, y, z}, {0, -y, z}};
    for (int end = 0; end < 2; ++end)
        for (const auto &p : c)
            d.mesh.v << p + Vec3{end * 0.1, 0, 0};
    for (int k = 0; k < 4; ++k) {
        const int a = k, b = (k + 1) % 4;
        d.mesh.t.append({a, a + 4, b + 4});
        d.mesh.t.append({a, b + 4, b});
    }
    heal(d.mesh, 1e-9, true);
    d.report = inspect(d.mesh);
    d.faces = recognise(d.mesh, {});
    return d;
}
}

UNIT_SUITE(bodyConvertVessel)
{
    const auto d = vesselData();
    u.check(d.faces.size() >= 4, "the vessel's faces are recognised: " + QString::number(d.faces.size()));
    const auto c = classify(d, {});
    u.check(c.kind == BodyClass::Axisymmetric && std::fabs(std::fabs(c.axis.z) - 1) < 1e-6 && c.fraction >= 0.98,
            "the vessel is axisymmetric about z: fraction " + num(c.fraction));
    u.check(std::hypot(c.point.x, c.point.y) < 1e-6, "the axis passes through x = y = 0");
    u.check(c.offAxis.isEmpty() || c.fraction < 1, "faces off the axis are listed");
    FitOptions options;
    options.tolerance = 0.05;
    QString why;
    const auto sketch = meridianProfile(d, c, options, &why, 1e-3);
    u.check(sketch.has_value(), "a meridian profile: " + why);
    if (!sketch)
        return;
    int lines = 0, arcs = 0, construction = 0;
    QVector<double> radii;
    for (const auto &e : sketch->entities) {
        construction += e.construction;
        if (e.construction)
            continue;
        lines += e.kind == EntityKind::Line;
        if (e.kind == EntityKind::Arc) {
            ++arcs;
            radii << e.radius;
        }
    }
    std::sort(radii.begin(), radii.end());
    u.check(sketch->plane == SketchPlane::XZ && construction == 1, "the profile lies on XZ with a construction line on the axis");
    u.check(lines == 2 && arcs == 2, QString("lid and shell lines, knuckle and dish arcs: %1 lines, %2 arcs (%3)").arg(lines).arg(arcs).arg(why));
    if (radii.size() == 2)
        u.check(std::fabs(radii[0] - 12) < 0.1 && std::fabs(radii[1] - 120) < 0.5, "arc radii 12 and 120 mm: " + num(radii[0]) + ", " + num(radii[1]));
    // Both ends of the profile are on the axis (x = 0), at the pole and the lid.
    int onAxis = 0;
    for (const auto &p : sketch->points)
        onAxis += std::fabs(p.x) < 1e-12;
    u.check(onAxis >= 4, "the profile's ends and the axis line are on x = 0: " + QString::number(onAxis));
    QString refused;
    BodyClass prism;
    prism.kind = BodyClass::Prismatic;
    u.check(!meridianProfile(d, prism, options, &refused) && refused.contains("not axisymmetric"), "a prism has no meridian: " + refused);
}

UNIT_SUITE(bodyConvertChannel)
{
    const auto d = channelData();
    u.check(d.faces.size() == 4, "four channel walls: " + QString::number(d.faces.size()));
    const auto c = classify(d, {});
    u.check(c.kind == BodyClass::Prismatic && std::fabs(std::fabs(c.axis.x) - 1) < 1e-9 && c.fraction > 0.99 && std::fabs(c.length - 0.1) < 1e-12,
            "the channel is a prism along x, 100 mm long: fraction " + num(c.fraction));
    FitOptions options;
    options.tolerance = 0.05;
    QString why;
    const auto sketch = prismSection(d, c, options, &why, 1e-3);
    u.check(sketch.has_value() && sketch->plane == SketchPlane::YZ && std::fabs(sketch->offset.toDouble() - 50) < 1e-9,
            "the section lies on YZ at mid-length 50 mm: " + why);
    if (!sketch)
        return;
    int lines = 0;
    double lo = 1e9, hi = -1e9;
    for (const auto &e : sketch->entities)
        lines += e.kind == EntityKind::Line;
    for (const auto &p : sketch->points) {
        lo = std::min(lo, p.x);
        hi = std::max(hi, p.x);
    }
    u.check(lines == 4 && std::fabs(hi - lo - 20) < 1e-6, "a 20 x 10 rectangle of four lines: " + QString::number(lines));
    QString refused;
    u.check(!prismSection(d, BodyClass{}, options, &refused), "a faces-only body has no section: " + refused);
}

// D-259 Task 22: the vessel converts into one Revolve wall in one design edit.
UNIT_SUITE(bodyConvertApply)
{
    const auto data = vesselData();
    auto d = FluidDesign::empty();
    ReferenceBody r;
    r.id = Authoring::newAuthorId();
    r.name = "vessel";
    r.source.units = "mm";
    d.references = {r};
    QString why;
    QStringList report;
    const auto after = convertBody(d, r, data, {}, &why, &report);
    u.check(after.has_value(), "the vessel converts: " + why);
    if (!after)
        return;
    u.check(after->sketches.size() == 1 && after->features.size() == 1, "one profile sketch and one feature");
    const auto &wall = after->features.last();
    u.check(wall.kind == FeatureKind::Revolve && wall.role == Role::Wall && wall.profileOpen && wall.link.reference == r.id,
            "a Revolve wall of the open profile, linked to the reference");
    u.check(after->sketches[0].source.kind == "profile" && after->sketches[0].source.reference == r.id, "the sketch records its source");
    QStringList errors;
    const auto solids = evaluate(*after, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "the wall evaluates: " + errors.join("; "));
    u.check(report.value(0).startsWith("Axisymmetric") && report.join(' ').contains("Single skin"), "report: " + report.join(" | "));
    u.check(!convertBody(d, r, data, {{"classify", "Prismatic"}}, &why) && why.contains("not prismatic"), "forcing Prismatic is refused: " + why);
    u.check(!convertBody(d, r, data, {{"tolerance", "-1"}}, &why), "a negative tolerance is refused");
    u.check(d.sketches.isEmpty() && d.features.isEmpty(), "a refused conversion changes nothing");
}

// D-259 Task 23: deviation of the vessel STL from its converted wall.
UNIT_SUITE(bodyConvertDeviation)
{
    const auto data = vesselData();
    auto d = FluidDesign::empty();
    ReferenceBody r;
    r.id = Authoring::newAuthorId();
    r.name = "vessel";
    d.references = {r};
    QString why;
    const auto none = deviation(d, r, data);
    u.check(!none.ok && none.why.contains("Convert body"), "no deviation before Convert body: " + none.why);
    const auto after = convertBody(d, r, data, {}, &why);
    if (!after)
        return u.check(false, "convert: " + why);
    const auto dev = deviation(*after, r, data);
    const double rel = (dev.convertedVolume - dev.sourceVolume) / dev.sourceVolume;
    // The STL's 72-gon rings sit on the true circles: vertices deviate by
    // round-off; its chords hold 0.127 % less volume than the true part.
    u.check(dev.ok && dev.perVertex.size() == data.mesh.v.size() && dev.max < 5e-5,
            QString("vertex deviation %1 mm max, %2 mm RMS (limit 0.05)").arg(dev.max * 1e3, 0, 'g', 3).arg(dev.rms * 1e3, 0, 'g', 3));
    const double chords = 1 - 72 / (2 * M_PI) * std::sin(2 * M_PI / 72);
    u.check(rel > 0 && std::fabs(rel - chords) < 3e-4, QString("converted volume exceeds the STL's by its chord deficit: %1 vs %2").arg(rel, 0, 'g', 4).arg(chords, 0, 'g', 4));
}

// The GUI's default units (mm): the profile must still meet the axis exactly.
UNIT_SUITE(bodyConvertMillimetres)
{
    const auto data = vesselData();
    auto d = FluidDesign::empty();
    d.units = Units{};
    ReferenceBody r;
    r.id = Authoring::newAuthorId();
    r.name = "vessel";
    r.source.units = "mm";
    d.references = {r};
    QString why;
    const auto after = convertBody(d, r, data, {}, &why);
    u.check(after.has_value(), "the vessel converts in a millimetre design: " + why);
}
