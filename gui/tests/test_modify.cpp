// D-259 Tasks 24-27: Modify tools (fluid/modify.cpp, fluid/featuremods.cpp).
#include "unit.h"
#include "fluid/designcommandmodel.h"
#include "fluid/featuremods.h"
#include "fluid/geometry.h"
#include "fluid/vecmath.h"
#include "sidesignfixture.h"
#include <QJsonDocument>
#include <cmath>
using namespace Fluid;

namespace {
constexpr double Mm = 1e-3;
Feature box(const QString &name, const QString &x, const QString &w, const QString &h, Role role = Role::Wall)
{
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = name;
    f.kind = FeatureKind::Box;
    f.role = role;
    f.origin.x = x;
    f.dims = {{"width", w}, {"depth", w}, {"height", h}};
    return f;
}
Feature tube()
{
    Feature w;
    w.id = Authoring::newAuthorId();
    w.name = "Shell";
    w.kind = FeatureKind::Cylinder;
    w.role = Role::Wall;
    w.dims = {{"radius", "50"}, {"inner_radius", "45"}, {"height", "100"}};
    return w;
}
Sketch circleSketch(double r)
{
    Sketch s;
    s.id = Authoring::newAuthorId();
    s.name = "Port";
    s.plane = SketchPlane::XY;
    s.offset = "-10";
    s.points = {{0, 0, 0}};
    SketchEntity c;
    c.id = 0;
    c.kind = EntityKind::Circle;
    c.centre = 0;
    c.radius = r;
    s.entities = {c};
    return s;
}
CommandContext on(const Id &feature)
{
    CommandContext c;
    c.feature = feature;
    return c;
}
QMap<QString, QString> defaults(CommandKind kind, const FluidDesign &d, const CommandContext &c)
{
    QMap<QString, QString> v;
    for (const auto &f : commandFields(kind, d, c))
        v[f.key] = f.value;
    return v;
}
Vec3 centroid(const Solid &s)
{
    Vec3 sum;
    int n = 0;
    for (const auto &f : s.faces)
        for (const auto &l : f.loops)
            for (const auto &p : l.points) {
                sum = sum + p;
                ++n;
            }
    return n ? sum * (1.0 / n) : sum;
}
// Every planar face's outer loop turns counter-clockwise about its outward normal.
bool planarLoopsOutward(const Solid &s)
{
    for (const auto &f : s.faces) {
        if (f.surface.type != SurfaceType::Plane || f.loops.isEmpty())
            continue;
        const auto &l = f.loops[0].points;
        Vec3 area;
        for (int i = 0; i < l.size(); ++i)
            area = area + cross(l[i], l[(i + 1) % l.size()]);
        if (dot(area, f.outward) <= 0)
            return false;
    }
    return true;
}
const Face *splitFace(const Solid &s)
{
    for (const auto &f : s.faces)
        if (f.splitFace)
            return &f;
    return nullptr;
}
double area(const Face &f)
{
    double a = 0;
    for (int k = 0; k < f.loops.size(); ++k) {
        const auto &l = f.loops[k].points;
        Vec3 sum;
        for (int i = 0; i < l.size(); ++i)
            sum = sum + cross(l[i], l[(i + 1) % l.size()]);
        a += dot(sum, unit(f.outward)) / 2;
    }
    return a;
}
}

UNIT_SUITE(modifyCombine)
{
    auto d = siDesignFixture();
    const auto port = circleSketch(10);
    Feature tool;
    tool.id = Authoring::newAuthorId();
    tool.name = "Port";
    tool.kind = FeatureKind::Extrude;
    tool.role = Role::Wall;
    tool.sketch = port.id;
    tool.distance = "30";
    d.sketches = {port};
    d.features = {box("Plate", "0", "100", "5"), tool};
    const QByteArray before = d.serialize();
    auto v = defaults(CommandKind::Combine, d, on(tool.id));
    u.check(v.value("operation") == "Cut" && v.value("target") == "Plate", "Combine defaults to a Cut of the other body");
    v["rim"] = "Pinned edge";
    QString why;
    const auto after = applyCommand(d, CommandKind::Combine, v, on(tool.id), &why);
    u.check(after.has_value(), "Combine Cut applies: " + why);
    if (!after)
        return;
    u.check(d.serialize() == before, "the source design is untouched");
    const Feature *t = after->feature(tool.id);
    u.check(t && t->operation == "cut" && t->targets == QVector<Id>{d.features[0].id} && t->rim == "pinned", "the tool records Cut, its target and the rim");
    QStringList errors;
    const auto solids = evaluate(*after, &errors);
    int rims = 0;
    for (const auto &s : solids)
        for (const auto &f : s.faces)
            rims += f.rims.size();
    u.check(errors.isEmpty() && solids.size() == 1 && rims == 2, "one plate with a hole through both faces: " + errors.join("; "));
    // Round trip keeps the operation.
    const auto loaded = FluidDesign::fromJson(QJsonDocument::fromJson(after->serialize()).object(), nullptr);
    u.check(loaded && loaded->serialize() == after->serialize(), "Combine survives save and load");
    // Join.
    v["operation"] = "Join";
    const auto joined = applyCommand(d, CommandKind::Combine, v, on(tool.id), &why);
    u.check(joined && evaluate(*joined, nullptr).size() == 1 && joined->feature(tool.id)->rim == "seal", "Join merges the bodies and keeps a sealed rim");
    // Refusals change nothing.
    v["target"] = "Port";
    u.check(!applyCommand(d, CommandKind::Combine, v, on(tool.id), &why) && !why.isEmpty(), "the tool cannot target itself");
    v["target"] = "Plate";
    u.check(!applyCommand(d, CommandKind::Combine, v, on(Id()), &why), "nothing selected is refused");
}

UNIT_SUITE(modifyPattern)
{
    auto d = siDesignFixture();
    const auto post = box("Post", "30", "4", "10");
    d.features = {post};
    auto v = defaults(CommandKind::Pattern, d, on(post.id));
    v["pattern"] = "Linear";
    v["count"] = "3";
    v["dx"] = "0";
    v["dy"] = "20";
    QString why;
    auto linear = applyCommand(d, CommandKind::Pattern, v, on(post.id), &why);
    u.check(linear.has_value(), "linear pattern applies: " + why);
    if (!linear)
        return;
    auto solids = evaluate(*linear, nullptr);
    u.check(solids.size() == 3 && std::fabs(centroid(solids[2]).y - 40 * Mm) < 1e-12, "three posts, 20 mm apart in y");
    // Copies follow an edit of the source.
    linear->features[0].dims["height"] = "20";
    solids = evaluate(*linear, nullptr);
    u.check(solids.size() == 3 && std::fabs(centroid(solids[1]).z - 10 * Mm) < 1e-12, "the copies take the source's new height");
    u.check(linear->feature(post.id)->dims.value("pattern_dx").isEmpty(), "a zero step is not written");
    const auto loaded = FluidDesign::fromJson(QJsonDocument::fromJson(linear->serialize()).object(), nullptr);
    u.check(loaded && loaded->serialize() == linear->serialize(), "the pattern survives save and load");
    // Circular: four about Z.
    v["pattern"] = "Circular";
    v["count"] = "4";
    v["axis"] = "Z";
    v["angle"] = "360";
    const auto circular = applyCommand(d, CommandKind::Pattern, v, on(post.id), &why);
    solids = circular ? evaluate(*circular, nullptr) : QVector<Solid>{};
    u.check(solids.size() == 4 && std::fabs(centroid(solids[1]).y - 30 * Mm) < 1e-12 && std::fabs(centroid(solids[2]).x + 30 * Mm) < 1e-12,
            "four posts at 90 degree steps: " + why);
    // Mirror across YZ: the copy sits at x = -30 and its loops still face out.
    v["pattern"] = "Mirror";
    v["axis"] = "YZ";
    v["offset"] = "0";
    const auto mirror = applyCommand(d, CommandKind::Pattern, v, on(post.id), &why);
    solids = mirror ? evaluate(*mirror, nullptr) : QVector<Solid>{};
    u.check(solids.size() == 2 && std::fabs(centroid(solids[1]).x + 30 * Mm) < 1e-12, "the mirror image sits across YZ: " + why);
    u.check(solids.size() == 2 && planarLoopsOutward(solids[0]) && planarLoopsOutward(solids[1]), "mirrored loops still turn about the outward normal");
    // Refusals.
    v["pattern"] = "Linear";
    v["count"] = "1";
    u.check(!applyCommand(d, CommandKind::Pattern, v, on(post.id), &why) && why.contains("Count"), "a count below 2 is refused");
    v["count"] = "3";
    v["dy"] = "0";
    u.check(!applyCommand(d, CommandKind::Pattern, v, on(post.id), &why) && why.contains("step"), "a zero step is refused");
    v["pattern"] = "Mirror";
    v["axis"] = "Z";
    u.check(!applyCommand(d, CommandKind::Pattern, v, on(post.id), &why), "mirror needs a plane");
}

UNIT_SUITE(modifySplit)
{
    auto d = siDesignFixture();
    const auto plate = box("Plate", "0", "100", "5");
    d.features = {plate};
    auto v = defaults(CommandKind::Split, d, on(plate.id));
    v["plane"] = "YZ";
    v["offset"] = "10";
    v["keep"] = "Positive side";
    QString why;
    const auto half = applyCommand(d, CommandKind::Split, v, on(plate.id), &why);
    u.check(half.has_value(), "Split applies: " + why);
    if (!half)
        return;
    auto solids = evaluate(*half, nullptr);
    double lo = 1;
    if (solids.size() == 1)
        for (const auto &f : solids[0].faces)
            for (const auto &l : f.loops)
                for (const auto &p : l.points)
                    lo = std::min(lo, p.x);
    u.check(solids.size() == 1 && std::fabs(lo - 10 * Mm) < 1e-12, "the kept side starts at x = 10 mm");
    const Face *cut = solids.size() == 1 ? splitFace(solids[0]) : nullptr;
    u.check(cut && std::fabs(area(*cut) - 100 * 5 * Mm * Mm) < 1e-12 && cut->outward.x < -0.999, "the cut face is 100 x 5 mm and faces -x");
    u.check(solids.size() == 1 && planarLoopsOutward(solids[0]), "clipped loops keep their orientation");
    v["keep"] = "Both sides";
    const auto both = applyCommand(d, CommandKind::Split, v, on(plate.id), &why);
    solids = both ? evaluate(*both, nullptr) : QVector<Solid>{};
    u.check(solids.size() == 2 && splitFace(solids[0]) && splitFace(solids[1]), "both sides kept, each with a cut face");
    // A tube split across its axis: an annulus cut face.
    d.features = {tube()};
    v = defaults(CommandKind::Split, d, on(d.features[0].id));
    v["plane"] = "XY";
    v["offset"] = "40";
    v["keep"] = "Negative side";
    const auto ring = applyCommand(d, CommandKind::Split, v, on(d.features[0].id), &why);
    solids = ring ? evaluate(*ring, nullptr) : QVector<Solid>{};
    cut = solids.size() == 1 ? splitFace(solids[0]) : nullptr;
    const double annulus = M_PI * (50 * 50 - 45 * 45) * Mm * Mm;
    u.check(cut && cut->loops.size() == 2 && std::fabs(area(*cut) - annulus) < 0.01 * annulus, "the tube's cut face is the annulus: " + why);
    // Along the axis is refused and changes nothing.
    v["plane"] = "XZ";
    v["offset"] = "0";
    u.check(!applyCommand(d, CommandKind::Split, v, on(d.features[0].id), &why) && why.contains("along its length"), "a cut along a cylinder is refused");
    // Liquids are not split.
    d.features = {box("Drop", "0", "10", "10", Role::Liquid)};
    v["plane"] = "YZ";
    u.check(!applyCommand(d, CommandKind::Split, v, on(d.features[0].id), &why), "a liquid body is not split");
}

UNIT_SUITE(modifyOffsetFace)
{
    QString why;
    // Exact offsets of each surface type.
    Surface cyl;
    cyl.type = SurfaceType::Cylinder;
    cyl.axis = {0, 0, 1};
    cyl.radius = 10;
    auto s = offsetSurface(cyl, 2, &why);
    u.check(s && s->radius == 12, "cylinder radius grows");
    u.check(!offsetSurface(cyl, -10, &why), "a cylinder offset to no radius is refused");
    Surface cone;
    cone.type = SurfaceType::Cone;
    cone.axis = {0, 0, 1};
    cone.k = 1;
    cone.s0 = 0;
    s = offsetSurface(cone, std::sqrt(2.0), &why);
    // r = k (s - s0): the offset cone passes through r = 2 at s = 0.
    u.check(s && std::fabs(cone.k * (0 - s->s0) - 2) < 1e-12, "cone offset by d moves its radius by d sqrt(1+k^2)");
    Surface torus;
    torus.type = SurfaceType::Torus;
    torus.radius = 20;
    torus.minor = 5;
    u.check(offsetSurface(torus, 1, &why)->minor == 6 && !offsetSurface(torus, 15, &why), "torus tube grows and may not cross its axis");
    // A Patch plane face becomes a second Patch 3 mm along its outward normal.
    auto d = siDesignFixture();
    Feature patch;
    patch.id = Authoring::newAuthorId();
    patch.name = "Floor";
    patch.kind = FeatureKind::Patch;
    patch.role = Role::Wall;
    patch.dims = {{"surface", "plane"}, {"px", "0"}, {"py", "0"}, {"pz", "0"}, {"ax", "0"}, {"ay", "0"}, {"az", "1"}};
    patch.loops = {PatchLoop{{{"0", "0", "0"}, {"10", "0", "0"}, {"10", "10", "0"}, {"0", "10", "0"}}, {0, 0, 0, 0}}};
    d.features = {patch};
    QStringList errors;
    const auto base = evaluate(d, &errors);
    u.check(errors.isEmpty() && base.size() == 1, "the patch evaluates: " + errors.join("; "));
    const double side = base.isEmpty() ? 1 : (base[0].faces[0].outward.z > 0 ? 1 : -1);
    auto v = defaults(CommandKind::OffsetFace, d, on(patch.id));
    v["distance"] = "3";
    auto after = applyCommand(d, CommandKind::OffsetFace, v, on(patch.id), &why);
    u.check(after && after->features.size() == 2, "Offset face adds a feature: " + why);
    if (!after)
        return;
    const Feature &o = after->features[1];
    u.check(std::fabs(o.dims.value("pz").toDouble() - 3 * side) < 1e-12 && std::fabs(o.loops[0].points[2].z.toDouble() - 3 * side) < 1e-12,
            "the plane and its loop move 3 mm outward");
    u.check(o.name == "Floor offset" && o.id != patch.id && o.link.isEmpty(), "a new named face without the reference link");
    u.check(evaluate(*after, nullptr).size() == 2, "both faces evaluate");
    v["distance"] = "0";
    u.check(!applyCommand(d, CommandKind::OffsetFace, v, on(patch.id), &why), "a zero distance is refused");
    d.features = {box("Plate", "0", "10", "1")};
    v["distance"] = "1";
    u.check(!applyCommand(d, CommandKind::OffsetFace, v, on(d.features[0].id), &why) && why.contains("Patch"), "only Patch faces are offset");
}

UNIT_SUITE(modifyNoNewKeys)
{
    // A design without modifiers serializes as before.
    auto d = siDesignFixture();
    d.features = {box("Plate", "0", "100", "5")};
    const QByteArray bytes = d.serialize();
    u.check(!bytes.contains("pattern") && !bytes.contains("split_"), "no modifier keys are written by default");
}
