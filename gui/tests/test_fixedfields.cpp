// Plan 2026-12-05 step 6 (audit handoff R3, D-257): fixed gravity and tension
// emit specialized energy integrands; sweeps, pushes, load ramps, gradient
// models and runtime parameters keep the general D-144 form. The CLI
// comparisons on identical meshes are in
// planning/fluid/validation/2026-12-05-step-6/README.md.
#include "unit.h"
#include "fluidfixture.h"
#include "fluid/generator.h"
#include "fluid/templates.h"
#include "fluid/datafiledoc.h"
#include <QRegularExpression>
#include <QSet>
using namespace Fluid;
namespace {
const QRegularExpression direction("\\bg[xyz]\\b");
QVector<Authoring::MethodInstance> instances(const GeneratedStudy &g, const QString &prefix)
{
    QVector<Authoring::MethodInstance> out;
    for (const auto &m : g.model.methodInstances)
        if (m.name.startsWith(prefix)) out.append(m);
    return out;
}
// A facet gravity instance, not a wall correction or a negated twin.
QVector<Authoring::MethodInstance> facetGravity(const GeneratedStudy &g)
{
    QVector<Authoring::MethodInstance> out;
    for (const auto &m : instances(g, "gravity_"))
        if (m.method == "facet_vector_integral" && !m.name.contains("_negated")) out.append(m);
    return out;
}
bool live(const QVector<Authoring::MethodInstance> &list)
{
    for (const auto &m : list)
        for (const auto &c : m.vectorIntegrand)
            if (c.contains(direction)) return true;
    return false;
}
int tensionUpdates(const GeneratedStudy &g)
{
    int n = 0;
    for (const auto &m : g.model.methodInstances)
        n += m.method == "facet_scalar_integral" && (m.name.startsWith("tension_update_") || m.name.startsWith("update_tension_"));
    return n;
}
bool hasParameter(const GeneratedStudy &g, const QString &name)
{
    for (const auto &p : g.model.parameters)
        if (p.name == name) return true;
    return false;
}
// Every element and quantity names a method instance that exists.
bool resolved(const GeneratedStudy &g)
{
    QSet<Id> ids;
    for (const auto &m : g.model.methodInstances) ids.insert(m.authorId);
    for (const auto &f : g.model.facets)
        for (const auto &q : f.properties.quantities)
            if (!ids.contains(q)) return false;
    for (const auto &e : g.model.edges)
        for (const auto &q : e.properties.quantities)
            if (!ids.contains(q)) return false;
    for (const auto &q : g.model.quantities)
        for (const auto &m : q.methods)
            if (!m.inlineInstance && !ids.contains(m.reference)) return false;
    return true;
}
}
UNIT_SUITE(fluidFixedFields)
{
    // Gravity along -z: one component; the floor's correction is exactly zero.
    {
        const auto d = sessileDesign(60, true);
        const auto g = generate(d);
        u.check(g.errors.isEmpty(), "fixed sessile generates: " + g.errors.join("; "));
        const auto grav = facetGravity(g);
        u.check(grav.size() == 1 && grav[0].vectorIntegrand.size() == 3, "one facet gravity instance");
        if (grav.size() == 1 && grav[0].vectorIntegrand.size() == 3) {
            const auto &q = grav[0].vectorIntegrand;
            u.check(q[0] == "0" && q[1] == "0", "-z: x and y components are exactly 0: " + q[0] + " | " + q[1]);
            u.check(q[2].contains("bond_Water") && q[2].contains("z^2") && !q[2].contains(direction) &&
                    !q[2].contains(QRegularExpression("\\b[xy]\\b")), "-z: z component is Bond times z^2 only: " + q[2]);
        }
        u.check(instances(g, "gravity_wall_").isEmpty(), "-z: the floor's identically zero correction is not emitted");
        u.check(tensionUpdates(g) == 0, "fixed tension: no tension_update_ energy");
        u.check(hasParameter(g, "gx") && hasParameter(g, "gy") && hasParameter(g, "gz") &&
                hasParameter(g, "bond_Water") && hasParameter(g, "tension_Water"), "gx, gy, gz, Bond and tension stay declared for reports");
        u.check(resolved(g), "-z: every element names an existing method instance");
        bool density = true;
        for (const auto &f : g.model.facets) density &= f.properties.density == "tension_Water";
        u.check(density, "free facets keep their tension density");
    }
    // Axis-aligned along +x: only the x component.
    {
        auto d = sessileDesign(60, true);
        d.gravity.direction = {"1", "0", "0"};
        const auto g = generate(d);
        const auto grav = facetGravity(g);
        u.check(g.errors.isEmpty() && grav.size() == 1, "+x generates: " + g.errors.join("; "));
        if (grav.size() == 1) {
            const auto &q = grav[0].vectorIntegrand;
            u.check(q[0] != "0" && q[0].contains("x^2") && q[1] == "0" && q[2] == "0", "+x: only the x component: " + q.join(" | "));
        }
        u.check(!live(grav) && !live(instances(g, "gravity_wall_")), "+x: no gx/gy/gz in gravity integrands");
        u.check(instances(g, "gravity_wall_").isEmpty(), "+x: gravity along the floor (g.n = 0) has no floor correction");
        u.check(resolved(g), "+x: every element names an existing method instance");
    }
    // A general direction: three numeric components, no live direction.
    {
        auto d = sessileDesign(60, true);
        d.gravity.direction = {"0.3", "0.2", "-0.93"};
        const auto g = generate(d);
        const auto grav = facetGravity(g);
        u.check(g.errors.isEmpty() && grav.size() == 1, "general vector generates: " + g.errors.join("; "));
        if (grav.size() == 1) {
            const auto &q = grav[0].vectorIntegrand;
            u.check(q[0] != "0" && q[1] != "0" && q[2] != "0", "general vector: three nonzero components");
        }
        u.check(!live(grav) && !live(instances(g, "gravity_wall_")), "general vector: no gx/gy/gz in gravity integrands");
        u.check(instances(g, "gravity_wall_").size() == 1, "general vector: one floor correction");
        u.check(tensionUpdates(g) == 0 && resolved(g), "general vector: no tension update, all references resolve");
    }
    // Zero gravity: no gravity energy at all.
    {
        const auto g = generate(sessileDesign(60, false));
        u.check(g.errors.isEmpty(), "zero gravity generates: " + g.errors.join("; "));
        u.check(instances(g, "gravity_").isEmpty(), "zero gravity: no gravity_ or gravity_wall_ instance");
        u.check(tensionUpdates(g) == 0 && resolved(g), "zero gravity: no tension update, all references resolve");
        const auto text = QString::fromUtf8(emitDatafile(g));
        u.check(!text.contains("quantity gravity_") && !text.contains("tension_update_"), "zero gravity: emitted text has neither");
    }
    // A wall above the liquid keeps its constant gravity correction.
    {
        auto d = bridgeDesign();
        d.gravity.enabled = true;
        const auto g = generate(d);
        u.check(g.errors.isEmpty(), "bridge under gravity generates: " + g.errors.join("; "));
        u.check(instances(g, "gravity_wall_").size() == 1, "bridge: the top plate's correction only, not the floor's");
        u.check(!live(instances(g, "gravity_")) && resolved(g), "bridge: specialized and resolved");
    }
    // Anything that changes the field at run time keeps the general form.
    auto general = [&](FluidDesign d, const QString &why) {
        const auto g = generate(d);
        u.check(g.errors.isEmpty(), why + ": generates " + g.errors.join("; "));
        const auto grav = facetGravity(g);
        u.check(grav.size() == 1 && live(grav), why + ": facet gravity keeps gx/gy/gz");
        u.check(tensionUpdates(g) == 1, why + ": tension_update_ kept");
        u.check(resolved(g), why + ": references resolve");
        return g;
    };
    {
        auto d = sessileDesign(60, true);
        d.parameters.append({Authoring::newAuthorId(), "live_k", "1", true});
        const auto g = general(d, "runtime parameter");
        u.check(instances(g, "gravity_wall_").size() == 1 && live(instances(g, "gravity_wall_")), "runtime parameter: floor correction stays general");
    }
    // The sweep fixture of test_sweep.cpp: a bubble in a domed tank, +y gravity.
    {
        auto d = FluidDesign::empty();
        d.units.system = "dimensionless"; d.units.lengthScale = "1";
        d.gravity.bond = "0.3"; d.gravity.direction = {"0", "1", "0"};
        d.mesh.targetLength = "0.2"; d.study.refinements = 1;
        d.fluids[0].density = "1"; d.fluids[1].density = "0"; d.fluids[1].tension = "1";
        Feature tank; tank.id = Authoring::newAuthorId(); tank.name = "Tank"; tank.kind = FeatureKind::DomedTank; tank.role = Role::Wall;
        tank.dims = {{"radius", "1"}, {"length", "1.2"}, {"low_aspect", "0.5"}, {"high_aspect", "0.5"}, {"wall", "0.05"}};
        Feature body; body.id = Authoring::newAuthorId(); body.name = "Bubble"; body.kind = FeatureKind::Box; body.role = Role::Gas;
        body.fluid = d.fluids[1].id; body.dims = {{"width", "0.2"}, {"depth", "0.2"}, {"height", "0.2"}};
        d.features = {tank, body};
        d.angles = {{body.fluid, tank.id, "0"}};
        const auto fixed = generate(d);
        const auto grav = facetGravity(fixed);
        u.check(fixed.errors.isEmpty() && grav.size() == 1 && !live(grav) && tensionUpdates(fixed) == 0 && resolved(fixed),
                "bubble without a sweep is specialized: " + fixed.errors.join("; "));
        if (grav.size() == 1)
            u.check(grav[0].vectorIntegrand[0] == "0" && grav[0].vectorIntegrand[1] != "0" && grav[0].vectorIntegrand[2] == "0", "+y: only the y component");
        d.sweep.body = body.id; d.sweep.from = "0.998"; d.sweep.to = "0.998"; d.sweep.step = "0.001";
        general(d, "fill sweep");
        Feature plate; plate.id = Authoring::newAuthorId(); plate.name = "Distant plate"; plate.role = Role::Obstacle; plate.kind = FeatureKind::Plate;
        plate.origin.z = "0.7"; plate.dims = {{"width", "0.4"}, {"depth", "0.4"}, {"half_thickness", "0.02"}};
        d.features.append(plate);
        general(d, "obstacle load ramp");
        d.sweep.body.clear();
        general(d, "obstacle without a sweep");
    }
    QString why;
    {
        auto d = sessileDesign(60, true);
        d.sweep.pushes = {{"1", "0", "0"}};
        general(d, "push directions");
    }
    {
        auto d = sessileDesign(60, true);
        d.parameters.append({Authoring::newAuthorId(), "live_k", "1", true});
        d.gravity.enabled = false;
        const auto g = generate(d);
        u.check(g.errors.isEmpty() && facetGravity(g).size() == 1 && tensionUpdates(g) == 1, "runtime parameter with zero gravity keeps the zero-Bond general energy");
    }
    {
        auto d = sessileDesign(60, true);
        d.acceleration.model = "both";
        d.acceleration.omega = "0.1";
        const auto g = generate(d);
        u.check(g.errors.isEmpty() && live(facetGravity(g)) && tensionUpdates(g) == 1, "gradient model keeps the general form: " + g.errors.join("; "));
    }
    // Templates: the zero vane keeps its own runtime controls, and 16 and 17
    // declare the runtime contact angle th, so they keep the general form.
    for (const auto &info : templateLibrary()) {
        const auto d = loadTemplate(info.resource, &why);
        if (!d) { u.check(false, "template loads: " + info.resource + " " + why); continue; }
        const auto g = generate(*d);
        u.check(g.errors.isEmpty(), "template generates: " + info.resource);
        if (g.seam.enabled) continue;
        bool runtime = false;
        for (const auto &p : d->parameters) runtime |= p.runtime;
        if (runtime) {
            u.check(live(facetGravity(g)) && tensionUpdates(g) == 1 && resolved(g), "template with a runtime parameter stays general: " + info.resource);
            continue;
        }
        u.check(!live(instances(g, "gravity_")) && tensionUpdates(g) == 0 && resolved(g),
                "template specialized: " + info.resource);
        bool zeroBond = true;
        for (const auto &p : g.model.parameters)
            if (p.name.startsWith("bond_")) zeroBond &= p.value.toDouble() == 0;
        if (zeroBond) u.check(instances(g, "gravity_").isEmpty(), "zero-Bond template has no gravity energy: " + info.resource);
    }
    // Multiphase: interface tension updates follow the same rule.
    if (const auto layer = loadTemplate(":/fluid/templates/10-two-layer.fe", &why)) {
        auto d = *layer;
        const auto fixed = generate(d);
        u.check(fixed.errors.isEmpty() && tensionUpdates(fixed) == 0 && instances(fixed, "update_tension_").isEmpty(), "two-layer: no interface tension updates when fixed");
        u.check(facetGravity(fixed).size() == 2 && !live(facetGravity(fixed)), "two-layer: both bodies' gravity specialized");
        d.parameters.append({Authoring::newAuthorId(), "live_k", "1", true});
        const auto runtime = generate(d);
        u.check(runtime.errors.isEmpty() && !instances(runtime, "update_tension_").isEmpty() && live(facetGravity(runtime)) && resolved(runtime),
                "two-layer with a runtime parameter keeps interface updates and live gravity");
    }
    if (const auto nested = loadTemplate(":/fluid/templates/11-bubble-in-drop.fe", &why)) {
        const auto g = generate(*nested);
        u.check(g.errors.isEmpty() && instances(g, "gravity_").isEmpty() && resolved(g), "bubble in drop at zero Bond: no gravity, references resolve");
    }
}
