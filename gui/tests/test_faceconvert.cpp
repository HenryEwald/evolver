// D-259 Task 10: Convert face (fluid/faceconvert.h through CommandKind::ConvertFace)
// and Fit as (cad/faceselect.h) on the vessel fixture and a recognised plate.
#include "unit.h"
#include "cad/faceselect.h"
#include "cad/meshreaders.h"
#include "cad/recognise.h"
#include "fluid/designcommandmodel.h"
#include "fluid/faceconvert.h"
#include "fluid/geometry.h"
#include "fluid/vecmath.h"
#include "authoring/testauthorids.h"
#include <cmath>

using namespace Fluid;
using namespace Cad;

namespace {
std::optional<RefData> vessel()
{
    QString format, error;
    auto m = readMesh(":/cad/vessel-binary.stl", {}, &format, &error);
    if (!m)
        return std::nullopt;
    heal(*m, 1e-6, true);
    for (auto &p : m->v)
        p = p * 1e-3;
    RefData d;
    d.mesh = *m;
    d.faces = recognise(d.mesh, {});
    d.units = "mm";
    return d;
}
int find(const RefData &d, SurfaceType t)
{
    for (const auto &f : d.faces)
        if (f.surface.type == t)
            return f.index;
    return -1;
}
FluidDesign mmDesign()
{
    auto d = FluidDesign::empty();
    d.units = Units{};   // millimetres
    return d;
}
std::optional<FluidDesign> convert(const FluidDesign &d, const RefData &data, const QVector<int> &faces, const QString &target,
                                   QString *why, const QString &angle = "70")
{
    CommandContext c;
    c.feature = "ref-1";
    c.sourceFaces = sourceFaces(data, Placement{}, faces);
    return applyCommand(d, CommandKind::ConvertFace, {{"target", target}, {"name", "Vessel"}, {"contact_angle", angle}}, c, why);
}
}

UNIT_SUITE(faceConvertWalls)
{
    Authoring::ScopedTestAuthorIds ids;
    const auto data = vessel();
    u.check(data && data->faces.size() == 4, "vessel recognises four faces");
    if (!data || data->faces.size() != 4)
        return;
    const int lid = find(*data, SurfaceType::Plane), shell = find(*data, SurfaceType::Cylinder), dish = find(*data, SurfaceType::Sphere);
    u.check(commandLabel(CommandKind::ConvertFace) == "Convert face" && int(CommandKind::ConvertFace) == 19 && int(CommandKind::FitFace) == 20,
            "Convert face and Fit as append to the command kinds");
    const auto base = mmDesign();
    QString why;
    const auto walls = convert(base, *data, {shell, dish}, "Wall (exact surface)", &why);
    u.check(walls.has_value(), "shell and dish convert to walls: " + why);
    if (!walls)
        return;
    u.check(walls->features.size() == base.features.size() + 2, "two features added");
    const auto &a = walls->features[walls->features.size() - 2], &b = walls->features.last();
    u.check(a.kind == FeatureKind::Patch && a.role == Role::Wall && a.dims.value("surface") == "cylinder" && b.dims.value("surface") == "sphere",
            "a cylinder Patch wall and a sphere Patch wall");
    u.check(a.name == "Vessel" && b.name == "Vessel_1", "names repeat with _1");
    u.check(a.link.reference == "ref-1" && a.link.face == QString::number(shell) && a.link.key == QString::fromUtf8(data->faces[shell].fingerprint),
            "each feature links its reference face");
    u.check(std::fabs(a.dims.value("radius").toDouble() - 60) < 1e-3 && std::fabs(b.dims.value("radius").toDouble() - 120) < 1e-3, "radii in design mm");
    u.check(a.dims.value("az").toDouble() > 0.999999, "canonical cylinder axis is +z");
    int angles = 0;
    for (const auto &c : walls->angles)
        angles += (c.wall == a.id || c.wall == b.id) && c.degrees == "70";
    u.check(angles == 2, "the contact angle is set for the liquid on each wall");
    QStringList errors;
    const auto solids = evaluate(*walls, &errors);
    int patchFaces = 0;
    for (const auto &s : solids)
        if (s.feature == a.id || s.feature == b.id)
            patchFaces += s.faces.size();
    u.check(errors.isEmpty() && patchFaces == 2, "both Patch walls evaluate: " + errors.join("; "));
    // The vessel is a single-skin fluid volume: its walls face inward, toward
    // the fluid, opposite to the STL's outward normals.
    const auto sources = sourceFaces(*data, Placement{}, {shell, dish});
    u.check(sources.size() == 2 && !sources[0].fluidAlongNormal && !sources[1].fluidAlongNormal,
            "a single-skin body's fluid lies against its normals");
    for (const auto &s : solids) {
        if ((s.feature == a.id || s.feature == b.id) && !s.faces.isEmpty()) {
            const auto &f = s.faces[0];
            const Vec3 toAxis = f.surface.point - sources[s.feature == a.id ? 0 : 1].sample;
            u.check(!f.outwardAway && dot(f.outward, toAxis) > 0, s.feature == a.id ? "the converted shell faces the fluid inside it"
                                                                                       : "the converted dish faces the fluid inside it");
        }
    }
    auto inner = sources;
    for (auto &s : inner)
        s.fluidAlongNormal = true;
    CommandContext along;
    along.feature = "ref-1";
    along.sourceFaces = inner;
    const auto skin = applyCommand(base, CommandKind::ConvertFace, {{"target", "Wall (exact surface)"}, {"name", "Skin"}, {"contact_angle", "70"}}, along, &why);
    QStringList skinErrors;
    bool away = skin.has_value();
    if (skin)
        for (const auto &s : evaluate(*skin, &skinErrors))
            if (s.feature == skin->features.last().id || s.feature == skin->features[skin->features.size() - 2].id)
                away &= !s.faces.isEmpty() && s.faces[0].outwardAway;
    u.check(away && skinErrors.isEmpty(), "an inner skin keeps the CAD normal (fluid along it)");

    auto constraint = convert(base, *data, {lid}, "Constraint", &why);
    u.check(constraint && constraint->features.last().role == Role::Constraint && constraint->features.last().dims.value("surface") == "plane",
            "the lid converts to a Constraint");
    auto pinned = convert(base, *data, {shell}, "Pinned edge (rim)", &why);
    u.check(pinned && pinned->features.last().role == Role::PinnedEdge && pinned->features.last().loops.size() == 1
                && data->faces[shell].loops.size() == 2,
            "a pinned edge keeps only the outer loop");
    u.check(!convert(base, *data, {shell}, "Wall (exact surface)", &why, "190") && why.contains("Contact angle"), "a contact angle out of range refuses");
    u.check(!convert(base, *data, {}, "Wall (exact surface)", &why) && why.contains("Select"), "no faces refuses");
}

UNIT_SUITE(faceConvertConstruction)
{
    Authoring::ScopedTestAuthorIds ids;
    const auto data = vessel();
    if (!data || data->faces.size() != 4) {
        u.check(false, "vessel fixture");
        return;
    }
    const int lid = find(*data, SurfaceType::Plane), shell = find(*data, SurfaceType::Cylinder), dish = find(*data, SurfaceType::Sphere);
    const auto base = mmDesign();
    QString why;
    const auto plane = convert(base, *data, {lid}, "Construction plane", &why);
    u.check(plane && plane->planes.size() == 1 && plane->planes[0].base == "xy" && std::fabs(plane->planes[0].offset.toDouble() - 160) < 1e-6,
            "the lid becomes the xy plane at 160 mm: " + why + (plane && !plane->planes.isEmpty() ? " " + plane->planes[0].offset : QString()));
    const auto axis = convert(base, *data, {shell}, "Construction axis", &why);
    u.check(axis && axis->axes.size() == 1 && std::fabs(axis->axes[0].direction.z.toDouble() - 1) < 1e-9
                && std::hypot(axis->axes[0].point.x.toDouble(), axis->axes[0].point.y.toDouble()) < 1e-3,
            "the shell's axis is z through the origin: " + why);
    u.check(!convert(base, *data, {dish}, "Construction axis", &why) && why.contains("no axis"), "a sphere has no axis");
    u.check(!convert(base, *data, {shell}, "Construction plane", &why) && why.contains("not a plane"), "a cylinder is not a plane");
    u.check(!convert(base, *data, {lid, shell}, "Plate obstacle", &why) && why.contains("two parallel plane"), "a plate needs two planes");
    u.check(axis && axis->features.size() == base.features.size(), "construction records add no feature");
}

// A 40 x 20 x 2 mm plate, tilted about x: its two large sides convert to one Plate obstacle.
UNIT_SUITE(faceConvertPlate)
{
    Authoring::ScopedTestAuthorIds ids;
    TriMesh m;
    const double hx = 0.02, hy = 0.01, hz = 0.001, tilt = 0.3;
    const auto rot = [&](Vec3 p) { return Vec3{p.x, p.y * std::cos(tilt) - p.z * std::sin(tilt), p.y * std::sin(tilt) + p.z * std::cos(tilt)} + Vec3{0.005, 0, 0.1}; };
    const double half[3] = {hx, hy, hz};
    const int n = 4;
    for (int axis = 0; axis < 3; ++axis)
        for (int side = -1; side <= 1; side += 2) {
            const int base = m.v.size();
            for (int i = 0; i <= n; ++i)
                for (int j = 0; j <= n; ++j) {
                    double c[3];
                    c[axis] = side * half[axis];
                    c[(axis + 1) % 3] = -half[(axis + 1) % 3] + 2 * half[(axis + 1) % 3] * i / n;
                    c[(axis + 2) % 3] = -half[(axis + 2) % 3] + 2 * half[(axis + 2) % 3] * j / n;
                    m.v << rot({c[0], c[1], c[2]});
                }
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    const int a = base + i * (n + 1) + j, b = a + n + 1;
                    if (side > 0)
                        m.t << std::array<int, 3>{a, b, b + 1} << std::array<int, 3>{a, b + 1, a + 1};
                    else
                        m.t << std::array<int, 3>{a, b + 1, b} << std::array<int, 3>{a, a + 1, b + 1};
                }
        }
    heal(m, 1e-9, true);
    RefData data;
    data.mesh = m;
    data.faces = recognise(data.mesh, {});
    QVector<int> sides;
    for (const auto &f : data.faces)
        if (f.surface.type == SurfaceType::Plane && f.area > 5e-4)
            sides << f.index;
    u.check(data.faces.size() == 6 && sides.size() == 2, QString("six planes, two large sides (%1, %2)").arg(data.faces.size()).arg(sides.size()));
    if (sides.size() != 2)
        return;
    QString why;
    const auto plate = convert(mmDesign(), data, sides, "Plate obstacle", &why);
    u.check(plate.has_value(), "the two sides make a plate: " + why);
    if (!plate)
        return;
    const auto &f = plate->features.last();
    u.check(f.kind == FeatureKind::Plate && f.role == Role::Obstacle, "a Plate obstacle");
    const double w = f.dims.value("width").toDouble(), dpt = f.dims.value("depth").toDouble(), t = f.dims.value("thickness").toDouble();
    u.check(std::fabs(std::max(w, dpt) - 40) < 1e-6 && std::fabs(std::min(w, dpt) - 20) < 1e-6 && std::fabs(t - 2) < 1e-6,
            QString("40 x 20 x 2 mm (%1 x %2 x %3)").arg(w).arg(dpt).arg(t));
    // The evaluated plate occupies the same slab: its box corners lie on the source's planes.
    QStringList errors;
    const auto solids = evaluate(*plate, &errors);
    double worst = 0;
    for (const auto &s : solids)
        if (s.feature == f.id)
            for (const auto &face : s.faces)
                for (const auto &l : face.loops)
                    for (const auto &p : l.points) {
                        // local coordinates of p in the source frame
                        const Vec3 q = p - Vec3{0.005, 0, 0.1};
                        const Vec3 local{q.x, q.y * std::cos(tilt) + q.z * std::sin(tilt), -q.y * std::sin(tilt) + q.z * std::cos(tilt)};
                        worst = std::max({worst, std::fabs(local.x) - hx, std::fabs(local.y) - hy, std::fabs(std::fabs(local.z) - hz)});
                    }
    u.check(errors.isEmpty() && worst < 1e-9, QString("the plate's corners sit on the source slab (worst %1 m)").arg(worst));
}

UNIT_SUITE(faceConvertFitAs)
{
    Authoring::ScopedTestAuthorIds ids;
    auto data = vessel();
    if (!data || data->faces.size() != 4) {
        u.check(false, "vessel fixture");
        return;
    }
    const int shell = find(*data, SurfaceType::Cylinder);
    // Pretend recognition left the shell freeform.
    data->faces[shell].surface.type = SurfaceType::Freeform;
    data->faces[shell].freeform = true;
    QString why;
    u.check(!convert(mmDesign(), *data, {shell}, "Wall (exact surface)", &why) && why.contains("Fit as"), "a freeform face offers only Fit as");
    const auto fitted = fitFaceAs(*data, shell, SurfaceType::Cylinder, &why);
    u.check(fitted && fitted->surface.type == SurfaceType::Cylinder && std::fabs(fitted->surface.radius - 0.06) < 1e-6 && !fitted->freeform
                && fitted->residual < 1e-6 && fitted->loops.size() == 2,
            "Fit as cylinder recovers R 60 mm with a small residual: " + why);
    data->faces[shell] = *fitted;
    u.check(convert(mmDesign(), *data, {shell}, "Wall (exact surface)", &why).has_value(), "the fitted face then converts: " + why);
    const auto plane = fitFaceAs(*data, shell, SurfaceType::Plane, &why);
    u.check(!plane || plane->residual > 1e-3, "a cylinder fitted as a plane shows its large residual");
    u.check(!fitFaceAs(*data, 9, SurfaceType::Plane, &why) && why.contains("Select"), "an out-of-range face refuses");
    u.check(!applyCommand(mmDesign(), CommandKind::FitFace, {}, {}, &why) && why.contains("not the design"), "Fit as never changes the design");
}
