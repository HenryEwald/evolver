#include "unit.h"
#include "cad/planarcavity.h"
#include "fluid/designchecks.h"
#include "fluid/freebody.h"
#include "fluid/generator.h"
#include "fluid/tankvolume.h"
#include "fluid/vecmath.h"
#include <QDir>
#include <QFile>
#include <cmath>
using namespace Fluid;
using namespace Cad;
namespace {
// Coordinates in file units (mm), outward facets.
RefData mesh(const QVector<Vec3> &v, const QVector<std::array<int, 3>> &t)
{
    RefData d;
    d.mesh.v = v;
    d.mesh.t = t;
    d.format = "stl";
    d.units = "mm";
    d.sha256 = "source";
    return d;
}
RefData box(double w, double l, double h, Vec3 o = {})
{
    QVector<Vec3> v;
    for (double z : {0.0, h})
        for (auto [x, y] : {std::pair{-w / 2, -l / 2}, {w / 2, -l / 2}, {w / 2, l / 2}, {-w / 2, l / 2}})
            v.append(o + Vec3{x, y, z});
    return mesh(v, {{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4}, {1, 2, 6}, {1, 6, 5}, {2, 3, 7}, {2, 7, 6}, {3, 0, 4}, {3, 4, 7}});
}
// An extruded polygon (counter-clockwise, from z = 0 to h); the caps are fans about corner `apex`.
RefData prism(const QVector<QPointF> &p, double h, int apex = 0)
{
    QVector<Vec3> v;
    const int n = p.size();
    for (double z : {0.0, h})
        for (int i = 0; i < n; ++i)
            v.append({p[(i + apex) % n].x(), p[(i + apex) % n].y(), z});
    QVector<std::array<int, 3>> t;
    for (int i = 1; i + 1 < n; ++i) {
        t.append({0, i + 1, i});
        t.append({n, n + i, n + i + 1});
    }
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        t.append({i, j, n + j});
        t.append({i, n + j, n + i});
    }
    return mesh(v, t);
}
CavityMesh read(const RefData &d, double tolerance = 1e-6, double metres = 1e-3) { return planarCavity(d, metres, tolerance, 1e-3, "mm"); }
FluidDesign cavityBase(bool gravity)
{
    auto d = FluidDesign::empty();
    d.units = Units();
    d.gravity = Gravity();
    d.gravity.enabled = gravity;
    d.study.refinements = 0;
    return d;
}
void save(Unit &u, const QString &name, const GeneratedStudy &study)
{
    const auto directory = qEnvironmentVariable("EVOLVER_PLANAR_CAVITY_EVIDENCE_DIR");
    if (directory.isEmpty())
        return;
    QDir().mkpath(directory);
    QFile file(QDir(directory).filePath(name + ".fe"));
    const auto bytes = emitDatafile(study);
    u.check(!bytes.isEmpty() && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "export " + name);
}
const QStringList ids{"cavity", "gas", "w1", "w2", "w3", "w4", "w5", "w6"};
}
UNIT_SUITE(planarCavityGroups)
{
    const auto a = read(box(40, 30, 20));
    u.check(a.ok && a.closed && a.convex && !a.turned, "the box is a closed convex cavity: " + a.why);
    u.check(a.facets == 12 && a.groups.size() == 6 && a.data.faces.size() == 6, "12 triangles become 6 planes");
    if (!a.ok || a.groups.size() != 6)
        return;
    u.near(a.capacity, 40 * 30 * 20 * 1e-9, 1e-20, "capacity");
    u.near(norm(a.centroid - Vec3{0, 0, 0.01}), 0, 1e-17, "centroid");
    u.near(a.clearance, 0.01, 1e-15, "clearance to the nearest wall");
    // The same box as a native Box feature.
    auto native = cavityBase(false);
    Feature f;
    f.id = "box";
    f.name = "Box";
    f.dims = {{"width", "40"}, {"depth", "30"}, {"height", "20"}};
    f.role = Role::Wall;
    native.features = {f};
    QStringList errors;
    const auto solids = evaluate(native, &errors);
    u.check(errors.isEmpty() && solids.size() == 1 && solids[0].faces.size() == 6, "native box");
    u.near(solids[0].volume, a.capacity, 1e-18, "capacity equals the native box");
    CavityOptions options;
    options.potential = "Uniform gravity";
    const auto before = cavityBase(false);
    const auto saved = before.serialize();
    const auto made = cavityDesign(before, a, options, "source", ids);
    u.check(made.design && made.walls.size() == 6 && before.serialize() == saved, "the draft leaves its input unchanged: " + made.why);
    if (!made.design)
        return;
    auto walls = *made.design;
    walls.features.removeLast();
    const auto imported = evaluate(walls, &errors);
    u.check(errors.isEmpty() && imported.size() == 6, "six walls evaluate: " + errors.join("; "));
    QSet<int> matched;
    for (const auto &wall : imported)
        for (const auto &face : solids[0].faces) {
            if (dot(face.outward, wall.faces[0].outward) > -1 + 1e-12)
                continue;
            matched.insert(face.index);
            u.near(dot(face.surface.point - wall.faces[0].surface.point, face.outward), 0, 1e-15, "same plane as the native box, facing inward");
            u.check(wall.faces[0].loops.size() == 1 && wall.faces[0].loops[0].points.size() == 4, "one four-corner outline");
            for (const auto &p : wall.faces[0].loops[0].points) {
                double nearest = INFINITY;
                for (const auto &q : face.loops[0].points)
                    nearest = std::min(nearest, norm(p - q));
                u.near(nearest, 0, 1e-15, "same corner as the native box");
            }
        }
    u.check(matched.size() == 6, "every native face has its wall");
    // Source identity: each wall names the group its facets came from.
    QSet<int> facets;
    for (int i = 0; i < 6; ++i) {
        const auto wall = made.design->feature(made.walls[i]);
        const auto &face = a.data.faces[a.groups[i].face];
        u.check(wall && wall->link.reference == "source" && wall->link.face.toInt() == face.index && wall->link.key.toUtf8() == face.fingerprint
                && face.triangles.size() == a.groups[i].facets && planarCavityWall(*wall), "wall " + a.groups[i].name + " keeps its group");
        for (int t : face.triangles)
            facets.insert(t);
    }
    u.check(facets.size() == 12, "every facet belongs to one group");
    QMap<QString, int> kinds;
    for (const auto &g : a.groups)
        kinds[g.kind + g.direction] += g.facets;
    u.check(kinds == QMap<QString, int>{{"Floor+Z", 2}, {QString("Lid") + QChar(0x2212) + "Z", 2}, {"Sides+X", 2}, {"Sides+Y", 2},
        {QString("Sides") + QChar(0x2212) + "X", 2}, {QString("Sides") + QChar(0x2212) + "Y", 2}}, "floor, lid and sides point inward");
    const auto again = FluidDesign::fromJson(made.design->toJson(), nullptr);
    u.check(again && again->serialize() == made.design->serialize(), "the design saves and reads back");
    // Unaligned, inverted, finely split, noisy and cut boxes.
    const auto moved = read(box(40, 30, 20, {5, -7, 100}));
    u.check(moved.ok, "away from the origin: " + moved.why);
    u.near(moved.capacity, a.capacity, 1e-18, "capacity does not depend on the place");
    auto inside = box(40, 30, 20);
    for (auto &t : inside.mesh.t)
        std::swap(t[1], t[2]);
    const auto turned = read(inside);
    u.check(turned.ok && turned.turned && turned.groups.size() == 6, "a shell that consistently faces inward is the same cavity: " + turned.why);
    u.near(turned.capacity, a.capacity, 1e-20, "with the same capacity");
    auto noisy = box(40, 30, 20);
    for (int i = 0; i < noisy.mesh.v.size(); ++i)
        noisy.mesh.v[i] = noisy.mesh.v[i] + Vec3{3e-4 * std::sin(i * 7.), 3e-4 * std::sin(i * 3.), 3e-4 * std::sin(i * 5.)};
    const auto rough = read(noisy);
    u.check(rough.ok && rough.groups.size() == 6, "0.0003 mm of noise stays within 0.001 mm: " + rough.why);
    const auto roughDesign = cavityDesign(before, rough, options, "source", {});
    u.check(roughDesign.design.has_value(), "and its walls are valid: " + roughDesign.why);
    const auto wedge = prism({{0, 0}, {30, 0}, {0, 40}}, 10);
    const auto five = read(wedge);
    u.check(five.ok && five.groups.size() == 5, "a wedge has five walls: " + five.why);
    u.near(five.capacity, 6e-6, 1e-18, "wedge capacity");
    // One plane may hold many facets with points along its edges.
    const auto split = read(prism({{-20, -15}, {-5, -15}, {20, -15}, {20, 15}, {3, 15}, {-20, 15}, {-20, 2}}, 20));
    u.check(split.ok && split.groups.size() == 6, "split edges still make six planes: " + split.why);
    for (const auto &face : split.data.faces)
        u.check(face.loops[0].points.size() == 4, "with four corners each");
}
UNIT_SUITE(planarCavityRefusals)
{
    const auto base = cavityBase(false);
    const auto saved = base.serialize();
    auto refused = [&](const RefData &d, const QString &check, const QString &words, const QString &what, double tolerance = 1e-6, double metres = 1e-3) {
        const auto r = read(d, tolerance, metres);
        u.check(!r.ok && r.check == check && r.why.contains(words) && r.groups.isEmpty() && r.data.faces.isEmpty(), what + ": " + r.check + ": " + r.why);
        const auto made = cavityDesign(base, r, {}, "source", {});
        u.check(!made.design && made.why == r.why && base.serialize() == saved, what + " makes no design");
    };
    auto leak = box(40, 30, 20);
    leak.mesh.t.removeAt(2);
    refused(leak, "closed", "leaks: 3 open edges", "leak");
    auto gap = box(40, 30, 20);
    gap.mesh.v.append(gap.mesh.v[6] + Vec3{0, 0, 0.01});
    gap.mesh.t[2] = {4, 5, 8};
    refused(gap, "closed", "leaks: 4 open edges", "0.01 mm gap");
    auto flipped = box(40, 30, 20);
    std::swap(flipped.mesh.t[5][1], flipped.mesh.t[5][2]);
    refused(flipped, "normals", "Inconsistent normals: 1 of 12 facets", "one inverted facet");
    auto fin = box(40, 30, 20);
    fin.mesh.v.append({0, 0, 30});
    fin.mesh.t.append({4, 6, 8});
    refused(fin, "manifold", "Nonmanifold: 1 edge is shared", "fin on an edge");
    auto twice = box(40, 30, 20);
    twice.mesh.t.append(twice.mesh.t[0]);
    refused(twice, "manifold", "same facet twice", "repeated facet");
    refused(prism({{0, 0}, {40, 0}, {40, 30}, {20, 10}, {0, 30}}, 20, 3), "convex", "Not convex: the walls fold inward", "notch");
    refused(prism({{0, 0}, {40, 0}, {40, 15}, {20, 15}, {20, 30}, {0, 30}}, 20, 3), "convex", "near (20, 15, ", "step names its edge");
    // A shallow pyramid pressed into the lid: a recess of 1 mm.
    auto recess = box(40, 30, 20);
    recess.mesh.v.append({0, 0, 19});
    recess.mesh.t.removeAt(3);
    recess.mesh.t.removeAt(2);
    recess.mesh.t += QVector<std::array<int, 3>>{{4, 5, 8}, {5, 6, 8}, {6, 7, 8}, {7, 4, 8}};
    refused(recess, "convex", "a recess or a step", "recess in the lid");
    recess.mesh.v[8].z = 20.5;
    const auto roof = read(recess);
    u.check(roof.ok && roof.groups.size() == 9, "the same pyramid pointing out is convex, with nine planes: " + roof.why);
    auto two = box(40, 30, 20);
    const auto second = box(4, 4, 4, {0, 0, 5});
    for (const auto &t : second.mesh.t)
        two.mesh.t.append({t[0] + 8, t[1] + 8, t[2] + 8});
    two.mesh.v += second.mesh.v;
    refused(two, "closed", "2 separate shells", "a shell in a shell");
    QVector<QPointF> round;
    for (int i = 0; i < 48; ++i)
        round.append({20 * std::cos(i * M_PI / 24), 20 * std::sin(i * M_PI / 24)});
    refused(prism(round, 20), "planes", "form 50 planes and at most 20", "a curved wall");
    refused(box(40, 30, 20), "scale", "choose the unit", "a box in the wrong unit", 1e-6, 1e3);
    refused(box(40, 30, 20), "scale", "Choose the file's length unit", "no unit", 1e-6, 0);
    refused(box(40, 30, 0.05), "scale", "too thin", "thinner than the tolerance allows");
    refused(box(40, 30, 20), "scale", "tolerance must be", "no tolerance", 0);
    refused(mesh({}, {}), "scale", "no facets", "an empty file");
    auto bad = box(40, 30, 20);
    bad.mesh.v[3].x = NAN;
    refused(bad, "scale", "not finite", "a corner that is not a number");
}
UNIT_SUITE(planarCavityStudy)
{
    const auto a = read(box(40, 30, 20));
    CavityOptions options;
    options.potential = "Uniform gravity";
    const auto base = cavityBase(false);
    const auto made = cavityDesign(base, a, options, "source", ids);
    u.check(made.design && made.design->gravity.enabled && made.note.contains("ambient"), "gas start in water under gravity: " + made.why + made.note);
    if (!made.design)
        return;
    u.near(made.seedRadius, 0.005, 1e-15, "seed radius");
    auto weightless = options;
    weightless.potential = "Zero gravity";
    const auto still = cavityDesign(cavityBase(true), a, weightless, "source", ids);
    u.check(still.design && !still.design->gravity.enabled, "zero gravity");
    auto empty = options;
    empty.seed = false;
    const auto dry = cavityDesign(cavityBase(false), a, empty, "source", ids);
    u.check(dry.design && dry.design->features.size() == 6 && dry.gas.isEmpty(), "walls without a gas start");
    const auto study = generate(*made.design);
    u.check(study.errors.isEmpty(), "generates: " + study.errors.join("; "));
    int inward = 0;
    for (const auto &c : study.model.constraints)
        inward += c.nonnegative && !c.nonpositive;
    u.check(study.model.constraints.size() == 6 && inward == 6, "six one-sided constraints");
    u.check(study.containers.size() == 1 && study.containers[0].planes.size() == 6, "one container of six planes");
    if (study.containers.isEmpty())
        return;
    const auto capacity = containmentMoments(study.containers[0]);
    const double scale = study.scales.L0;
    u.check(capacity.has_value(), "the container has a capacity");
    if (capacity)
        u.near(capacity->volume * scale * scale * scale, a.capacity, 1e-17, "equal to the mesh and the native box");
    const auto &c = study.containers[0];
    u.check(containmentValue(c, Vec3{0, 0, 0.01} * (1 / scale)) > 0 && containmentValue(c, Vec3{0, 0, 0.021} * (1 / scale)) < 0
            && containmentValue(c, Vec3{0.021, 0, 0.01} * (1 / scale)) < 0, "positive inside, negative outside");
    u.check(!study.warnings.join(" ").contains("does not touch"), "no wall is reported as left out: " + study.warnings.join("; "));
    for (const auto &check : designChecks(*made.design))
        u.check(check.severity != DesignCheck::Error, "no error in Checks: " + check.message);
    save(u, "imported-still", generate(*still.design));
    // Comparison cases for the CLI: a 2 mm bubble below the lid, in the imported
    // box and in the native flat tank with the same floor and lid, whose side
    // wall is out of reach. With both lids 1 mm higher, the energy difference
    // is the force on the lid.
    for (const double height : {20., 21.}) {
        const QString suffix = height == 20 ? "" : "-raised";
        auto imported = cavityDesign(base, read(box(40, 30, height)), options, "source", ids);
        u.check(imported.design.has_value(), "comparison box: " + imported.why);
        if (!imported.design)
            return;
        auto &gas = imported.design->features.last();
        gas.origin.z = QString::number(height - 2.2);
        gas.dims["radius"] = "2";
        gas.meshLength = "0.4";
        auto native = *imported.design;
        Feature tank;
        tank.id = "tank";
        tank.name = "Tank";
        tank.kind = FeatureKind::DomedTank;
        tank.role = Role::Wall;
        tank.dims = {{"radius", "15"}, {"length", QString::number(height)}, {"low_aspect", "0"}, {"high_aspect", "0"}, {"wall", "1"}};
        tank.origin.z = QString::number(height / 2);
        native.features = {tank, native.features.last()};
        const auto nativeStudy = generate(native);
        u.check(nativeStudy.errors.isEmpty(), "native tank generates: " + nativeStudy.errors.join("; "));
        save(u, "native" + suffix, nativeStudy);
        save(u, "imported" + suffix, generate(*imported.design));
    }
    auto edit = *made.design;
    for (auto &f : edit.features)
        if (f.id == made.gas) {
            f.origin.z = "15";
            f.dims["radius"] = "6";
        }
    const auto crossing = generate(edit);
    u.check(crossing.errors.join(" ").contains("crosses Cavity lid") && !crossing.errors.join(" ").contains("floor"), "a seed through the lid names the lid: " + crossing.errors.join("; "));
    for (auto &f : edit.features)
        if (f.id == made.gas)
            f.origin.z = "60";
    u.check(generate(edit).containers.isEmpty(), "a body outside is not held by the other walls");
    edit = *made.design;
    edit.features.removeFirst();
    const auto open = generate(edit);
    u.check(open.containers.size() == 1 && open.containers[0].planes.size() == 5 && !containmentMoments(open.containers[0]), "without one wall the cavity has no capacity");
    edit = *made.design;
    for (auto &f : edit.features)
        if (f.role == Role::Gas)
            for (const auto &w : made.walls)
                edit.angles.append({f.fluid, w, "0"});
    u.check(generate(edit).errors.isEmpty(), "a film-separated gas is allowed: " + generate(edit).errors.join("; "));
}
