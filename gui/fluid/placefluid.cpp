// gui/fluid/placefluid.cpp
#include "placefluid.h"
#include "fluidshape.h"
#include "units.h"
#include "vecmath.h"
#include <cmath>
namespace Fluid {
namespace {
QString full(double x) { return QString::number(x, 'g', 12); }
bool isTubeWall(const Feature &f) { return !f.suppressed && f.kind == FeatureKind::Extrude && f.role == Role::Wall && f.dims.value("tube") == "inside"; }
bool isClosedWall(const Feature &f)
{
    return !f.suppressed && f.kind == FeatureKind::Extrude && f.role == Role::Wall &&
        !f.profileOpen && f.dims.value("tube").isEmpty();
}
}
QVector<Id> tubeWallHosts(const FluidDesign &d)
{
    QVector<Id> out;
    for (const auto &f : d.features) if (isTubeWall(f)) out << f.id;
    return out;
}
QVector<Id> placeFluidHosts(const FluidDesign &design)
{
    QVector<Id> result;
    for (const auto &feature : design.features)
        if (isTubeWall(feature) || isClosedWall(feature))
            result << feature.id;
    return result;
}
QVector<Id> solidSeedSources(const FluidDesign &design)
{
    QVector<Id> result;
    for (const auto &feature : design.features)
        if (!feature.suppressed && feature.kind == FeatureKind::Extrude &&
            feature.role == Role::Ghost && !feature.profileOpen)
            result << feature.id;
    return result;
}
std::optional<QPair<double, double>> nearestWallAnchor(const PrismProfile &p, const Vec3 &x)
{
    if (p.segments.isEmpty() || !std::isfinite(x.x) || !std::isfinite(x.y) || !std::isfinite(x.z)) return std::nullopt;
    const double w = dot(x - p.c, p.a);
    const int corner = prismCornerAt(p, x, 1e-12 * p.inradius);
    if (corner >= 0) {
        double distance = 0;
        for (int i = 0; i < corner; ++i) distance += segmentLength(p.segments[i]);
        return qMakePair(distance / prismPerimeter(p), w);
    }
    const auto distance = [&](double s) { return norm(prismPoint(p, s, w) - x); };
    const int samples = 256;
    int best = 0; double bestDistance = INFINITY;
    for (int i = 0; i < samples; ++i) { const double d = distance(double(i) / samples); if (d < bestDistance) { bestDistance = d; best = i; } }
    // Golden-section search on the bracket around the best sample; s wraps at 1.
    const double phi = (std::sqrt(5.0) - 1) / 2;
    double a = double(best - 1) / samples, b = double(best + 1) / samples;
    double c = b - phi * (b - a), e = a + phi * (b - a), fc = distance(c), fe = distance(e);
    for (int k = 0; k < 60 && b - a > 1e-12; ++k) {
        if (fc < fe) { b = e; e = c; fe = fc; c = b - phi * (b - a); fc = distance(c); }
        else { a = c; c = e; fc = fe; e = a + phi * (b - a); fe = distance(e); }
    }
    double s = (a + b) / 2; s -= std::floor(s);
    return qMakePair(s, w);
}
bool anchorFromPoint(const FluidDesign &d, PlaceRequest &r, const Vec3 &x, QString *why)
{
    Feature probe; probe.dims["host"] = r.host;
    const auto host = fluidShapeHost(d, probe, why);
    if (!host) return false;
    const auto anchor = nearestWallAnchor(*host, x);
    if (!anchor) { if (why) *why = "No wall point under the cursor"; return false; }
    const QString unit = effectiveUnits(d.units).length;
    r.anchorS = QString::number(anchor->first, 'g', 17);
    r.anchorW = full(fromSI(Quantity::Length, unit, anchor->second));
    if (r.shape == "blob") {
        // The centre sits a quarter radius inside the wall, toward the axis, so
        // the sphere meets the wall steeply (about 75 degrees), not grazing.
        const Evaluator e(d); QString reason;
        const double radius = e.length(r.radius.isEmpty() ? QString("0") : r.radius, &reason).value_or(0);
        const Vec3 wall = prismPoint(*host, anchor->first, anchor->second), axis = host->c + host->a * anchor->second;
        const Vec3 inward = norm(axis - wall) > 0 ? (axis - wall) * (1 / norm(axis - wall)) : Vec3{};
        const Vec3 centre = wall + inward * std::min(0.25 * radius, 0.9 * norm(axis - wall));
        r.centre = full(fromSI(Quantity::Length, unit, centre.x)) + "," + full(fromSI(Quantity::Length, unit, centre.y)) + "," + full(fromSI(Quantity::Length, unit, centre.z));
    }
    return true;
}
bool anchorAtCorner(const FluidDesign &d, PlaceRequest &r, int segment, QString *why)
{
    Feature probe; probe.dims["host"] = r.host;
    const auto host = fluidShapeHost(d, probe, why);
    if (!host || !host->sharpCorners.contains(segment)) {
        if (why) *why = "Choose a sharp corner on the current wall";
        return false;
    }
    const auto w = r.anchorW.isEmpty() ? std::optional<double>(host->infinite ? 0 : (host->w0 + host->w1) / 2)
                                      : Evaluator(d).length(r.anchorW, why);
    return w && anchorFromPoint(d, r, prismCorner(*host, segment) + host->a * *w, why);
}
std::optional<PlaceCandidate> placeCandidate(const FluidDesign &d, const PlaceRequest &r, QString *why)
{
    const auto fail = [&](const QString &w) -> std::optional<PlaceCandidate> { if (why) *why = w; return std::nullopt; };
    static const QStringList shapes{"drop", "plug", "sleeve", "bridge", "blob", "solid"};
    if (!shapes.contains(r.shape)) return fail("Unknown starting shape: " + r.shape);
    const auto *host = d.feature(r.host);
    if (!host || (!isTubeWall(*host) && (r.shape != "solid" || !isClosedWall(*host))))
        return fail(r.shape == "solid" ? "Choose a closed vessel or finite circular Tube"
                                      : "Choose the Tube wall this fluid sits in");
    if (r.volumeMode != "physical" && r.volumeMode != "normalized") return fail("Unknown volume mode");
    if (r.volumeMode == "normalized" && d.reportScales.isDefault()) return fail("V* needs report scales");
    Id liquid; int liquids = 0;
    for (const auto &f : d.fluids) if (!f.ambient) { liquid = f.id; ++liquids; }
    if (liquids < 1) return fail("Add a liquid first");
    Feature f; f.id = Authoring::newAuthorId(); f.kind = FeatureKind::FluidShape; f.role = Role::Liquid; f.fluid = liquid;
    f.dims["shape"] = r.shape; f.dims["host"] = r.host;
    if (r.shape == "blob") {
        if (r.radius.trimmed().isEmpty() || r.centre.trimmed().isEmpty()) return fail("A blob needs a centre and a radius: click the wall");
        f.dims["radius"] = r.radius.trimmed(); f.dims["centre"] = r.centre.trimmed();
    } else {
        if (r.volume.trimmed().isEmpty()) return fail("Enter a volume");
        f.dims["volume"] = r.volume.trimmed();
        if (r.volumeMode == "normalized") f.dims["volume_mode"] = "normalized";
        if (!r.anchorS.isEmpty()) f.dims["anchor_s"] = r.anchorS;
        if (!r.anchorW.isEmpty()) f.dims["anchor_w"] = r.anchorW;
        if (r.shape == "sleeve" && !r.thickness.trimmed().isEmpty()) f.dims["thickness"] = r.thickness.trimmed();
    }
    if (r.shape == "solid") {
        if (!solidSeedSources(d).contains(r.source)) return fail("Choose a construction extrusion");
        f.dims["source"] = r.source;
        f.dims.remove("anchor_s");
        f.dims.remove("anchor_w");
    }
    const QString base = r.shape == "solid" ? QString("Solid seed") : QString(r.shape[0].toUpper()) + r.shape.mid(1);
    f.name = r.name.trimmed();
    const auto taken = [&](const QString &n) { for (const auto &x : d.features) if (x.name == n) return true; return false; };
    if (f.name.isEmpty()) for (int k = 1; f.name.isEmpty(); ++k) if (!taken(base + " " + QString::number(k))) f.name = base + " " + QString::number(k);
    if (taken(f.name)) return fail("Name already in use: " + f.name);
    PlaceCandidate out; out.design = d; out.feature = f.id;
    // CC-20: one active starting shape per host.
    for (auto &other : out.design.features)
        if (other.kind == FeatureKind::FluidShape && other.dims.value("host") == r.host && !other.suppressed) { other.suppressed = true; out.suppressed << other.name; }
    out.design.features.append(f);
    return out;
}
QVector<ShapeGroup> startingShapeGroups(const FluidDesign &d)
{
    QVector<ShapeGroup> out;
    for (const auto &f : d.features) {
        if (f.kind != FeatureKind::Extrude || f.role != Role::Wall ||
            (f.dims.value("tube") != "inside" && (f.profileOpen || !f.dims.value("tube").isEmpty()))) continue;
        ShapeGroup g; g.host = f.id; g.hostName = f.name;
        for (const auto &s : d.features)
            if (s.kind == FeatureKind::FluidShape && s.dims.value("host") == f.id) g.shapes << ShapeEntry{s.id, s.name, !s.suppressed};
        if (!g.shapes.isEmpty()) out << g;
    }
    return out;
}
std::optional<FluidDesign> activateShape(const FluidDesign &d, const Id &shape)
{
    const auto *target = d.feature(shape);
    if (!target || target->kind != FeatureKind::FluidShape) return std::nullopt;
    auto after = d;
    const QString host = target->dims.value("host");
    for (auto &f : after.features)
        if (f.kind == FeatureKind::FluidShape && f.dims.value("host") == host) f.suppressed = f.id != shape;
    if (after.sameDocument(d)) return std::nullopt;
    return after;
}
QVector<DesignCheck> placeChecks(const PlaceCandidate &c)
{
    QVector<DesignCheck> out;
    for (const auto &check : designChecks(c.design)) if (check.feature == c.feature || check.feature.isEmpty()) out << check;
    return out;
}
bool placeBlocked(const QVector<DesignCheck> &checks)
{
    for (const auto &c : checks) if (c.severity == DesignCheck::Error) return true;
    return false;
}
PlaceFluidController::PlaceFluidController(const FluidDesign &before, Commit c) : opened(before), commit(std::move(c)) {}
std::optional<PlaceCandidate> PlaceFluidController::candidate(QString *why) const { return placeCandidate(opened, request, why); }
bool PlaceFluidController::accept(QString *why)
{
    if (done) { if (why) *why = "Place fluid already closed"; return false; }
    const auto c = candidate(why);
    if (!c) return false;
    const auto checks = placeChecks(*c);
    if (placeBlocked(checks)) {
        for (const auto &check : checks) if (check.severity == DesignCheck::Error) { if (why) *why = check.message; break; }
        return false;
    }
    done = true;
    if (commit) commit(c->design, "Place " + request.shape);
    return true;
}
void PlaceFluidController::cancel() { done = true; }
}
