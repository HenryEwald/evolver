#include "unit.h"
#include "fluid/evaluator.h"
#include "fluid/generator.h"
#include "fluid/spin.h"
#include "fluid/tankvolume.h"
#include "fluid/vecmath.h"
#include <QDir>
#include <QFile>
#include <cmath>
using namespace Fluid;
namespace {
const GenerateOptions review{false, true}, closedReview{true, true};
// Millimetre design: water and air at 0.0728 N/m, no gravity.
FluidDesign spinBase()
{
    auto d = FluidDesign::empty();
    d.units = Units();
    d.gravity = Gravity();
    d.gravity.enabled = false;
    d.study.refinements = 0;
    d.fluids[0].density = "0";
    d.fluids[1].density = "1000";
    d.fluids[1].tension = d.units.tension == "mN/m" ? "72.8" : "0.0728";
    return d;
}
Feature body(FeatureKind kind, Role role, const QString &name, const QMap<QString, QString> &dims)
{
    Feature f;
    f.id = name;
    f.name = name;
    f.kind = kind;
    f.role = role;
    f.dims = dims;
    return f;
}
// 0 box, 1 cylinder, 2 domed, filled to `fill`.
FluidDesign tankDesign(Unit &u, int kind, const QString &fill)
{
    auto d = spinBase();
    d.features = {kind == 0 ? body(FeatureKind::BoxTank, Role::Wall, "Tank", {{"width", "20"}, {"depth", "16"}, {"height", "24"}, {"wall", "1"}})
        : kind == 1 ? body(FeatureKind::CylinderTank, Role::Wall, "Tank", {{"radius", "10"}, {"height", "30"}, {"wall", "1"}})
                    : body(FeatureKind::DomedTank, Role::Wall, "Tank", {{"radius", "10"}, {"length", "12"}, {"low_aspect", "1"}, {"high_aspect", "1"}, {"wall", "1"}})};
    QString why;
    const auto liquid = tankFill(d, "Tank", d.fluids[1].id, fill, true, &why);
    u.check(liquid.has_value(), "tank fill: " + why);
    if (liquid) {
        d.features.append(*liquid);
        d.features.last().id = "Liquid";
    }
    d.angles = {{d.fluids[1].id, "Tank", "90"}};
    d.mesh.targetLength = "4";
    return d;
}
void spinAt(FluidDesign &d, const QString &speed, const Vec3Expr &axis, const Vec3Expr &origin, const QString &unit = "rad/s")
{
    d.acceleration.spin = {true, speed, unit, axis, origin};
}
QByteArray withoutComments(const GeneratedStudy &s)
{
    auto lines = emitDatafile(s).split('\n');   // author ids in comments follow the design hash
    for (auto &l : lines)
        if (const int at = l.indexOf("//"); at >= 0)
            l.truncate(at);
    return lines.join('\n');
}
double parameter(const GeneratedStudy &s, const QString &name)
{
    for (const auto &p : s.model.parameters)
        if (p.name == name)
            return p.value.toDouble();
    return NAN;
}
void save(Unit &u, const QString &name, const GeneratedStudy &study)
{
    u.check(study.errors.isEmpty(), name + " generates: " + study.errors.join("; "));
    const auto directory = qEnvironmentVariable("EVOLVER_SPIN_EVIDENCE_DIR");
    if (directory.isEmpty() || !study.errors.isEmpty())
        return;
    QDir().mkpath(directory);
    QFile file(QDir(directory).filePath(name + ".fe"));
    double constant = 0;                      // of the unit-load spin integral over fixed faces
    for (auto i = study.gradientConstants.cbegin(); i != study.gradientConstants.cend(); ++i)
        if (i.key().startsWith("spinbond_"))
            constant += i.value();
    const auto bytes = emitDatafile(study) + QString("\n// CHECK L0 %1 SIGMA0 %2 CONSTANT %3\n")
        .arg(study.scales.L0, 0, 'g', 17).arg(study.scales.sigma0, 0, 'g', 17).arg(constant, 0, 'g', 17).toUtf8();
    u.check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "export " + name);
}
}
UNIT_SUITE(steadySpinModel)
{
    auto d = tankDesign(u, 1, "0.5");
    const auto plain = d.serialize();
    u.check(!plain.contains("\"spin\""), "a design without spin stores no new key");
    const auto baseline = generate(d);
    u.check(baseline.errors.isEmpty(), "baseline generates: " + baseline.errors.join("; "));
    spinAt(d, "-2.5", {"1", "2", "2"}, {"3", "-1", "4"}, "rpm");
    QString why;
    const auto back = FluidDesign::fromJson(d.toJson(), &why);
    u.check(back && back->serialize() == d.serialize() && back->acceleration.spin.unit == "rpm", "speed, unit, axis and origin round trip: " + why);
    auto bad = d.toJson();
    auto a = bad["acceleration"].toObject();
    auto s = a["spin"].toObject();
    s["unit"] = "Hz";
    a["spin"] = s;
    bad["acceleration"] = a;
    u.check(!FluidDesign::fromJson(bad, &why) && why.contains("rpm"), "an unknown unit is refused by name");
    auto f = spinField(d);
    u.check(f.active && f.error.isEmpty(), "valid spin");
    u.near(f.omega, -2.5 * M_PI / 30, 1e-15, "rpm to rad/s, sign kept");
    u.near(norm(f.axis - Vec3{1 / 3., 2 / 3., 2 / 3.}), 0, 1e-15, "unit axis");
    u.near(norm(f.origin - Vec3{0.003, -0.001, 0.004}), 0, 1e-17, "origin in metres");
    u.near(spinRadians("deg/s", 180), M_PI, 1e-15, "deg/s to rad/s");
    // Refusals, each with its reason, also while the review option is on.
    const auto refused = [&](const QString &speed, const Vec3Expr &axis, const Vec3Expr &origin, const QString &reason) {
        auto x = d;
        spinAt(x, speed, axis, origin);
        const auto g = generate(x, review);
        u.check(g.errors.size() == 1 && g.errors[0].contains(reason), "refused: " + reason + " | " + g.errors.join("; "));
    };
    refused("2", {"0", "0", "0"}, {"0", "0", "0"}, "axis is zero");
    refused("2", {"0", "", "1"}, {"0", "0", "0"}, "three finite components");
    refused("1/0", {"0", "0", "1"}, {"0", "0", "0"}, "angular speed must be a finite");
    refused("1e200", {"0", "0", "1"}, {"0", "0", "0"}, "angular speed must be a finite");
    refused("", {"0", "0", "1"}, {"0", "0", "0"}, "angular speed must be a finite");
    refused("2", {"0", "0", "1"}, {"0", "nan", "0"}, "origin must have");
    // The form's default route refuses until the evidence is reviewed.
    spinAt(d, "20", {"0", "0", "1"}, {"3", "0", "0"});
    const auto blocked = generate(d);
    u.check(!SpinQualified && blocked.errors.size() == 1 && blocked.errors[0].contains("Preview only"), "an ordinary solve is refused while unqualified");
    const auto forward = generate(d, review);
    const auto text = emitDatafile(forward);
    u.check(forward.errors.isEmpty() && text.contains("// UNQUALIFIED:") && text.contains("omega 20 rad/s"), "a review file states the spin and that it is unqualified");
    // Bond = density difference * omega^2 * L0^3 / tension.
    const double bond = 1000 * 400 * std::pow(forward.scales.L0, 3) / 0.0728;
    double found = NAN;
    for (const auto &p : forward.model.parameters)
        if (p.name.startsWith("spinbond_"))
            found = p.value.toDouble() * forward.scales.sigma0 / 0.0728;
    u.near(found, bond, 1e-12 * bond, "spin Bond parameter from SI inputs");
    u.near(parameter(forward, "spin_cx") * forward.scales.L0, 0.003, 1e-15, "translated origin in model units");
    // Zero speed, and spin switched off, give the baseline file.
    auto still = d;
    still.acceleration.spin.speed = "0";
    u.check(withoutComments(generate(still)) == withoutComments(baseline), "zero spin reproduces the baseline datafile and needs no review");
    still = d;
    still.acceleration.spin.enabled = false;
    u.check(withoutComments(generate(still)) == withoutComments(baseline), "spin switched off reproduces the baseline datafile");
    auto reverse = d;
    reverse.acceleration.spin.speed = "-20";
    u.check(withoutComments(generate(reverse, review)) == withoutComments(forward), "reversed spin gives the same datafile");
    // Orbital tides are a separate field.
    auto tides = d;
    tides.acceleration.spin.enabled = false;
    tides.acceleration.model = "gradient";
    tides.acceleration.omega = "0.5";
    tides.acceleration.axis = {"0", "1", "0"};
    const auto tidal = generate(tides);
    auto both = tides;
    both.acceleration.spin.enabled = true;
    const auto sum = generate(both, review);
    u.check(sum.errors.isEmpty() && tidal.errors.isEmpty() && !text.contains("gg_") && !text.contains("ggbond_"), "spin alone has no tidal terms");
    bool same = true;
    int tidalTerms = 0;
    for (const auto &p : tidal.model.parameters)
        same = same && parameter(sum, p.name) == p.value.toDouble();
    const auto instance = [](const GeneratedStudy &g, const QString &name) {
        for (const auto &i : g.model.methodInstances)
            if (i.name == name)
                return i.vectorIntegrand;
        return QVector<QString>{};
    };
    for (const auto &i : tidal.model.methodInstances)
        if (i.name.startsWith("ggrad_")) {
            ++tidalTerms;
            same = same && instance(sum, i.name) == i.vectorIntegrand;
        }
    int spinTerms = 0;
    for (const auto &i : forward.model.methodInstances)
        if (i.name.startsWith("centrifugal_")) {
            ++spinTerms;
            same = same && instance(sum, i.name) == i.vectorIntegrand;
        }
    u.check(same && tidalTerms > 1 && spinTerms == tidalTerms && sum.omega == 0.5, "tides and spin together keep their own terms, wall terms included");
}
UNIT_SUITE(steadySpinFlux)
{
    const Vec3 axis = unit(Vec3{1, -2, 2}), centre{0.3, -0.2, 0.5}, x{0.7, 0.4, -0.6};
    const auto flux = spinFlux(axis, centre);
    const auto r2 = [&](const Vec3 &p) { const auto y = p - centre; return dot(y, y) - dot(y, axis) * dot(y, axis); };
    const auto component = [&](const Vec3 &p, const Vec3 &n) { return densityAt(Density::GravityGradient, p, n, {}, flux); };
    double divergence = 0;
    for (const auto &n : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}})
        divergence += (component(x + n * 1e-4, n) - component(x - n * 1e-4, n)) / 2e-4;
    u.near(divergence, -r2(x) / 2, 1e-8, "the flux diverges to -(1/2) r^2: energy falls away from the axis");
    const auto opposite = spinFlux(axis * -1, centre);
    double other = 0;
    for (const auto &n : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}})
        other += (densityAt(Density::GravityGradient, x + n * 1e-4, n, {}, opposite) - densityAt(Density::GravityGradient, x - n * 1e-4, n, {}, opposite)) / 2e-4;
    u.near(other, divergence, 1e-8, "a reversed axis gives the same energy density");
    // Wall terms: circulation around a small loop is the flux through it.
    const auto loop = [&](const FieldText &w, const QVector<Vec3> &p) { double sum = 0; for (int i = 0; i < p.size(); ++i) sum += lineIntegral(w, p[i], p[(i + 1) % p.size()]); return sum; };
    const auto plane = frame({0.1, 0.2, 0.3}, unit(Vec3{2, 1, -1}));
    const double e = 1e-3;
    const Vec3 at = plane.origin + plane.eu * 0.4 - plane.ev * 0.3;
    const auto w = planeField(Density::GravityGradient, plane, {}, flux);
    u.near(loop(w, {at + plane.eu * e, at + plane.ev * e, at - plane.eu * e, at - plane.ev * e}) / (2 * e * e), component(at, plane.n), 1e-5, "plane wall term");
    const auto basis = frame({0.1, 0.1, 0}, {0, 0, 1});
    for (const auto type : {SurfaceType::Cylinder, SurfaceType::Sphere}) {
        RevolutionFrame r{basis.origin, basis.n, basis.eu, basis.ev, type, 1.5};
        r.liquidOutside = false;
        const auto field = revolutionField(Density::GravityGradient, r, {}, false, {}, {}, flux);
        const auto point = [&](double phi, double s) { const double rho = type == SurfaceType::Sphere ? std::sqrt(1.5 * 1.5 - s * s) : 1.5; return r.c0 + r.a * s + (r.e1 * std::cos(phi) + r.e2 * std::sin(phi)) * rho; };
        const auto p = point(0.7, 0.4);
        const auto radial = p - r.c0, outward = unit(type == SurfaceType::Sphere ? radial : radial - r.a * dot(radial, r.a));
        const QVector<Vec3> ring{point(0.7 - e, 0.4), point(0.7, 0.4 - e), point(0.7 + e, 0.4), point(0.7, 0.4 + e)};
        const double area = norm(cross(ring[2] - ring[0], ring[3] - ring[1])) / 2;
        u.near(loop(field, ring) / area, component(p, outward), 2e-3, QString("%1 wall term").arg(type == SurfaceType::Sphere ? "sphere" : "cylinder"));
    }
}
// Datafiles for planning/gui/validation/se-fit-3/check-spin.py.
UNIT_SUITE(steadySpinStudy)
{
    const Vec3Expr z{"0", "0", "1"}, tilted{"1", "2", "3"}, moved{"3", "-2", "5"};
    // A bubble in liquid, larger wall clearance than its size: it moves to the axis.
    auto d = spinBase();
    d.features = {body(FeatureKind::BoxTank, Role::Wall, "Tank", {{"width", "60"}, {"depth", "60"}, {"height", "60"}, {"wall", "1"}}),
        body(FeatureKind::Sphere, Role::Gas, "Bubble", {{"radius", "5"}})};
    std::swap(d.fluids[0].density, d.fluids[1].density);
    std::swap(d.fluids[0].ambient, d.fluids[1].ambient);
    d.fluids[0].ambient = true;
    d.fluids[1].ambient = false;
    d.features[1].fluid = d.fluids[1].id;
    d.features[1].origin.z = "30";
    d.mesh.targetLength = "3";
    save(u, "bubble-still", generate(d));
    for (const auto &[name, speed] : {std::pair{"bubble-forward", "30"}, std::pair{"bubble-reverse", "-30"}}) {
        auto x = d;
        spinAt(x, speed, z, {"3", "-2", "0"});
        save(u, name, generate(x, review));
    }
    // The same energy from the open mesh with wall terms and from a closed mesh.
    const QStringList names{"box", "cylinder", "sphere"};
    for (int kind = 0; kind < 3; ++kind) {
        auto x = tankDesign(u, kind, "0.5");
        if (kind == 2) {                      // the lower half; tankFill would start an interior sphere
            x.features[0].dims["length"] = "0";
            auto cap = body(FeatureKind::SphericalCap, Role::Liquid, "Liquid", {{"base_radius", "10"}, {"height", "10"}});
            cap.fluid = x.fluids[1].id;
            cap.rotationAxis = {"1", "0", "0"};
            cap.rotationDegrees = "180";
            x.features[1] = cap;
        }
        if (kind == 1)
            x.mesh.targetLength = "1.5";      // the closed reference needs short chords on a cylinder
        spinAt(x, "20", tilted, moved);
        save(u, names[kind] + "-open", generate(x, review));
        save(u, names[kind] + "-closed", generate(x, closedReview));
    }
    // Liquid under gravity in a box whose spin axis is off centre.
    auto x = tankDesign(u, 0, "0.5");
    x.gravity.enabled = true;
    x.mesh.targetLength = "2";
    spinAt(x, "20", z, {"4", "0", "0"});
    save(u, "liquid-forward", generate(x, review));
    x.acceleration.spin.speed = "-20";
    save(u, "liquid-reverse", generate(x, review));
}
