#include "unit.h"
#include "sidesignfixture.h"
#include "fluid/geometry.h"
#include "fluid/vecmath.h"
#include "fluid/revolvedprofile.h"
#include "fluid/containment.h"
#include "fluid/mesher.h"
#include "fluid/designscene.h"
using namespace Fluid;
UNIT_SUITE(fluidGeometry) {
    FluidDesign d=siDesignFixture();Feature f;f.id=Authoring::newAuthorId();f.name="primitive";
    auto run=[&](){d.features={f};QStringList errors;auto r=evaluate(d,&errors);u.check(errors.isEmpty(),"primitive evaluates");return r.value(0);};
    f.dims={{"width","2"},{"depth","3"},{"height","4"}};auto box=run();
    u.check(box.faces.size()==6,"box has six faces");u.near(box.volume,24e-9,1e-23,"box SI volume");
    for(const auto &a:box.faces)u.near(norm(a.outward),1,1e-15,"box unit outward normal");
    f.kind=FeatureKind::Cylinder;f.dims={{"radius","1"},{"height","2"}};auto cylinder=run();
    u.check(cylinder.faces.size()==3&&cylinder.faces[2].surface.type==SurfaceType::Cylinder,"cylinder side and caps");
    u.near(cylinder.faces[2].surface.radius,0.001,0,"cylinder exact radius");
    f.rotationAxis={"1","0","0"};f.rotationDegrees="90";auto rotated=run();
    u.near(rotated.faces[2].surface.axis.y,-1,1e-15,"rotation sends +Z to -Y");
    f.rotationDegrees="0";f.kind=FeatureKind::SphericalCap;f.dims={{"base_radius","1"},{"height","1"}};auto cap=run();
    u.near(cap.volume,2*M_PI/3*1e-9,1e-23,"hemisphere volume");
    u.near(cap.faces[1].surface.radius,0.001,1e-18,"hemisphere radius");
    u.near(cap.faces[0].outward.z,-1,0,"cap disk outward down");
    f.kind=FeatureKind::Plate;f.role=Role::Wall;f.dims={{"width","3"},{"depth","3"},{"thickness","1"}};auto plate=run();
    u.near(plate.faces[1].surface.point.z,0,0,"plate top at origin");u.near(plate.faces[1].outward.z,1,0,"plate top outward up");
    f.kind=FeatureKind::CylinderTank;f.dims={{"radius","1"},{"height","2"},{"wall","0.2"}};auto tank=run();
    u.near(tank.faces[0].outward.z,1,0,"tank floor into cavity");
    u.check(tank.faces[1].surface.type==SurfaceType::Cylinder&&!tank.faces[1].outwardAway,"tank side points to axis");
}
namespace {
Feature domedFeature()
{
    Feature tank;
    tank.id = Authoring::newAuthorId();
    tank.name = "Domed tank";
    tank.kind = FeatureKind::DomedTank;
    tank.role = Role::Wall;
    tank.dims = {{"radius", "1"}, {"length", "1.2"}, {"low_aspect", "0.5"},
                 {"high_aspect", "0.5"}, {"wall", "0.05"}};
    return tank;
}
}
UNIT_SUITE(fluidDomedGeometry)
{
    auto d = siDesignFixture();
    d.units.length = "m";
    auto f = domedFeature();
    QStringList errors;
    d.features = {f};
    auto solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "domed tank evaluates");
    if (solids.isEmpty())
        return;
    const auto &tank = solids[0];
    u.check(tank.faces.size() == 3, "domed tank preserves low/cylinder/high indices");
    u.check(tank.faces[0].surface.type == SurfaceType::Revolved
            && tank.faces[1].surface.type == SurfaceType::Cylinder
            && tank.faces[2].surface.type == SurfaceType::Revolved, "elliptic ends and cylindrical side types");
    u.near(tank.volume, (28.0 / 15) * M_PI, 1e-14, "inner tank volume is exact");
    for (int end : {0, 2}) {
        const auto &face = tank.faces[end];
        u.check(face.surface.profile && face.surface.profile->pieceCount() == 64, "ellipse has sixty-four profile segments");
        u.check(!face.outwardAway && face.patchForward, "ellipse patch orientation is inward");
        const double join = end == 0 ? -0.6 : 0.6;
        for (int i = 0; i <= 64; ++i) {
            const auto p = face.patch(double(i) / 64, 0.137);
            u.near(p.x * p.x + p.y * p.y + 4 * (p.z - join) * (p.z - join),
                   1, 1e-14, QString("exact ellipse patch end %1 sample %2").arg(end).arg(i));
        }
    }
    MeshDiagnostics md;
    const auto mesh = meshFaces(tank, {0, 1, 2}, 0.2, &md);
    u.check(md.errors.isEmpty() && !mesh.triangles.isEmpty(), "domed walls mesh: " + md.errors.join("; "));
    bool inward = true;
    for (const auto &t : mesh.triangles) {
        const auto a = mesh.vertices[t.v[0]].p;
        const auto b = mesh.vertices[t.v[1]].p;
        const auto c = mesh.vertices[t.v[2]].p;
        const auto p = (a + b + c) * (1.0 / 3);
        const double join = t.face == 0 ? -0.6 : 0.6;
        const Vec3 gradient{p.x, p.y, t.face == 1 ? 0 : 4 * (p.z - join)};
        inward &= dot(cross(b - a, c - a), gradient) < 0;
    }
    u.check(inward, "all elliptic and cylindrical mesh triangle normals point inward");
    const auto scene = tessellate(solids, Theme::tokens(Theme::Scheme::Light), {}, {});
    bool drawnInward = !scene.triangles.isEmpty();
    for (const auto &t : scene.triangles) {
        const Vec3 p{(t.p[0][0] + t.p[1][0] + t.p[2][0]) / 3.0,
                     (t.p[0][1] + t.p[1][1] + t.p[2][1]) / 3.0,
                     (t.p[0][2] + t.p[1][2] + t.p[2][2]) / 3.0};
        const double join = t.face == 0 ? -0.6 : 0.6;
        const Vec3 gradient{p.x, p.y, t.face == 1 ? 0 : 4 * (p.z - join)};
        drawnInward &= dot({t.n[0], t.n[1], t.n[2]}, gradient) < 0;
    }
    u.check(drawnInward, "drawn elliptic and cylinder normals point inward");

    f.dims["low_aspect"] = "1";
    f.dims["high_aspect"] = "0";
    d.features = {f};
    solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "hemisphere and flat-end tank evaluates");
    if (!solids.isEmpty()) {
        u.check(solids[0].faces[0].surface.type == SurfaceType::Sphere
                && solids[0].faces[2].surface.type == SurfaceType::Plane, "hemisphere and flat end types");
        u.near(solids[0].faces[0].surface.axis.z, -1, 0, "low hemisphere axis points to low apex");
        u.near(solids[0].faces[0].surface.point.z, -0.6, 1e-14, "low hemisphere centre is at join");
        u.check(!solids[0].faces[0].outwardAway, "hemisphere normal points inside");
        u.near(solids[0].faces[2].surface.axis.z, -1, 0, "flat high end normal points inside");
        const auto lowMesh = meshFaces(solids[0], {0}, 0.2, &md);
        bool correctLow = md.errors.isEmpty() && !lowMesh.triangles.isEmpty();
        for (const auto &p : lowMesh.vertices)
            correctLow &= p.p.z <= -0.6 + 1e-14;
        u.check(correctLow, "low hemisphere meshes entirely below join");
    }
    f.dims["low_aspect"] = "0";
    f.dims["high_aspect"] = "1";
    d.features = {f};
    solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids[0].faces[0].surface.axis.z == 1
            && solids[0].faces[2].surface.axis.z == 1, "flat low and spherical high axes face correct ends");
    f.dims["length"] = "0";
    f.dims["low_aspect"] = "1";
    d.features = {f};
    solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1 && solids[0].faces.size() == 3, "zero cylinder length retains three faces");
    if (!solids.isEmpty()) {
        u.near(solids[0].volume, 4 * M_PI / 3, 1e-14, "zero-length tank with hemispheres is a sphere");
        const auto zeroScene = tessellate(solids, Theme::tokens(Theme::Scheme::Light), {}, {});
        bool emptySide = true;
        for (const auto &t : zeroScene.triangles)
            emptySide &= t.face != 1;
        u.check(emptySide && !zeroScene.triangles.isEmpty(), "zero-height cylinder emits no drawn triangles");
    }
    f.dims["high_aspect"] = "2";
    f.rotationAxis = {"0", "1", "0"};
    f.rotationDegrees = "90";
    f.origin = {"1", "2", "3"};
    d.features = {f};
    solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "rotated prolate geometry evaluates");
    if (!solids.isEmpty()) {
        const auto apex = solids[0].faces[2].patch(1, 0);
        u.near(apex.x, 3, 1e-14, "rotated prolate apex x");
        u.near(apex.y, 2, 1e-14, "rotated prolate apex y");
        u.near(apex.z, 3, 1e-14, "rotated prolate apex z");
    }
    for (const QString key : {"length", "low_aspect", "high_aspect", "wall"}) {
        auto invalid = d;
        invalid.features[0].dims[key] = "-1";
        u.check(evaluate(invalid, &errors).isEmpty() && !errors.isEmpty(), "negative " + key + " refused");
    }
}

UNIT_SUITE(fluidDomedFill)
{
    auto d = siDesignFixture();
    d.units.length = "m";
    auto tank = domedFeature();
    d.features = {tank};
    QString why;
    auto fill = tankFill(d, tank.id, d.fluids[1].id, "0.2", true, &why);
    u.check(fill && fill->kind == FeatureKind::Sphere && fill->role == Role::Liquid, "small liquid fraction becomes a sphere: " + why);
    if (fill) {
        d.features.append(*fill);
        QStringList errors;
        const auto solids = evaluate(d, &errors);
        u.check(errors.isEmpty() && solids.size() == 2, "fill expressions evaluate without advisory-depth failure: " + errors.join("; "));
        if (solids.size() == 2)
            u.near(solids[1].volume, solids[0].volume * 0.2, 1e-14, "fill target is fraction of exact inner volume");
    }
    d.features = {tank};
    u.check(!tankFill(d, tank.id, d.fluids[1].id, "0.9", true, &why)
            && why.contains("fill shape does not fit the domed tank"), "oversized sphere refused with specified diagnostic");
    u.check(!tankFill(d, tank.id, d.fluids[1].id, "0.2", false, &why) && why.contains("volume fraction"), "closed tank height fill refuses with volume-fraction guidance");
    for (const QString fraction : {"0", "1", "-0.1"})
        u.check(!tankFill(d, tank.id, d.fluids[1].id, fraction, true, &why), "invalid fraction " + fraction + " refused");
    tank.dims["length"] = "0.2";
    tank.dims["low_aspect"] = "0";
    tank.dims["high_aspect"] = "0";
    d.features = {tank};
    u.check(!tankFill(d, tank.id, d.fluids[1].id, "0.05", true, &why) && why.contains("does not fit"), "short flat tank rejects a radially small but axially oversized sphere");
    tank.dims["length"] = "2";
    d.features = {tank};
    u.check(tankFill(d, tank.id, d.fluids[1].id, "0.1", true, &why).has_value(), "sphere fits a sufficiently long flat tank");
    tank.dims["length"] = "0";
    d.features = {tank};
    u.check(!tankFill(d, tank.id, d.fluids[1].id, "0.1", true, &why) && why.contains("positive inner volume"), "zero-volume tank cannot be filled");
    tank.dims["high_aspect"] = "2";
    d.features = {tank};
    u.check(!tankFill(d, tank.id, d.fluids[1].id, "0.95^3", true, &why) && why.contains("does not fit"), "prolate flat-ended tank checks interior quadratic extremum");
    u.check(tankFill(d, tank.id, d.fluids[1].id, "0.85^3", true, &why).has_value(), "prolate tank admits a shifted fitting sphere");

    d.parameters = {{Authoring::newAuthorId(), "RD", "1", false},
                    {Authoring::newAuthorId(), "HA", "0.5", false},
                    {Authoring::newAuthorId(), "TURN", "0", false}};
    tank.dims = {{"radius", "RD"}, {"length", "1.2*RD"}, {"low_aspect", "0"},
                 {"high_aspect", "HA"}, {"wall", "0.05*RD"}};
    tank.rotationAxis = {"0", "1", "0"};
    tank.rotationDegrees = "TURN";
    tank.origin = {"1", "2", "3"};
    d.features = {tank};
    fill = tankFill(d, tank.id, d.fluids[1].id, "(20/23)*0.8^3", true, &why);
    u.check(fill.has_value(), "asymmetric fill chooses a feasible shifted centre: " + why);
    if (fill) {
        d.features.append(*fill);
        for (int edit = 0; edit < 4; ++edit) {
            if (edit == 1)
                d.parameters[0].expression = "2";
            if (edit == 2)
                d.parameters[1].expression = "2";
            if (edit == 3)
                d.parameters[2].expression = "90";
            QStringList errors;
            const auto solids = evaluate(d, &errors);
            u.check(errors.isEmpty() && solids.size() == 2, QString("symbolic fill parameter edit %1 evaluates: %2").arg(edit).arg(errors.join("; ")));
            if (solids.size() != 2)
                continue;
            const auto &sphere = solids[1].faces[0].surface;
            const double R = edit == 0 ? 1 : 2;
            const double high = edit < 2 ? 0.5 : 2;
            const Vec3 axis = edit == 3 ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
            const auto container = domedTank({1, 2, 3}, axis, R, 1.2 * R, 0, high);
            bool fits = true;
            for (int i = 0; i <= 64; ++i) {
                const double angle = M_PI * i / 64;
                const auto p = sphere.point + axis * (sphere.radius * std::cos(angle))
                    + Vec3{0, 1, 0} * (sphere.radius * std::sin(angle));
                fits &= containmentValue(container, p) >= -1e-12;
            }
            u.check(fits, QString("parameter edit %1 retains complete spherical containment").arg(edit));
            if (edit < 2) {
                u.near(sphere.radius, 0.8 * R, 1e-14, "radius follows RD");
                u.near(sphere.point.z, 3 + 0.25 * R, 1e-14, "shifted centre follows RD");
            }
        }
    }
    d.parameters[0].expression = "1";
    d.parameters[1].expression = "0";
    d.parameters[2].expression = "0";
    d.features = {tank};
    const auto flatFill = tankFill(d, tank.id, d.fluids[1].id, "0.1", true, &why);
    u.check(flatFill.has_value(), "symbolic flat-ended tank admits a small sphere");
    if (flatFill) {
        d.features.append(*flatFill);
        for (const QString aspect : {"0", "1", "2"}) {
            d.parameters[1].expression = aspect;
            QStringList errors;
            const auto solids = evaluate(d, &errors);
            u.check(errors.isEmpty() && solids.size() == 2, "flat-to-hemisphere-to-prolate expression evaluates at " + aspect);
            if (solids.size() != 2)
                continue;
            const auto &sphere = solids[1].faces[0].surface;
            const auto container = domedTank({1, 2, 3}, {0, 0, 1}, 1, 1.2, 0, aspect.toDouble());
            bool fits = true;
            for (int i = 0; i <= 64; ++i) {
                const double angle = M_PI * i / 64;
                const auto p = sphere.point + Vec3{sphere.radius * std::sin(angle), 0, sphere.radius * std::cos(angle)};
                fits &= containmentValue(container, p) >= -1e-12;
            }
            u.check(fits, "changed end aspect " + aspect + " retains spherical containment");
        }
    }
    d.features = {tank};
    d.features[0].rotationAxis.x = "undefined_axis";
    u.check(!tankFill(d, tank.id, d.fluids[1].id, "0.1", true, &why) && why.contains("undefined_axis"), "unknown rotation expression is refused");
    d.features = {tank};
    d.fluids[0].ambient = false;
    d.fluids[1].ambient = true;
    fill = tankFill(d, tank.id, d.fluids[0].id, "0.1", true, &why);
    u.check(fill && fill->role == Role::Gas, "less dense material in liquid ambient becomes gas");
}
