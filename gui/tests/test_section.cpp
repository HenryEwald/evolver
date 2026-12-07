// D-259 Task 14: plane sections of reference meshes.
#include "unit.h"
#include "cad/meshreaders.h"
#include "cad/recognise.h"
#include "cad/section.h"
#include "fluid/vecmath.h"
#include <QSet>
#include <algorithm>
#include <cmath>
using namespace Fluid;
using namespace Cad;

namespace {
std::optional<TriMesh> fixture(const QString &name, double scale)
{
    QString format, error;
    auto m = readMesh(":/cad/" + name, {}, &format, &error);
    if (!m)
        return m;
    heal(*m, 1e-6, true);
    for (auto &p : m->v)
        p = p * scale;
    return m;
}
double planeArea(const QVector<QPointF> &l)
{
    double a = 0;
    for (int i = 0; i + 1 < l.size(); ++i)
        a += l[i].x() * l[i + 1].y() - l[i + 1].x() * l[i].y();
    return a / 2;
}
QString num(double x) { return QString::number(x, 'g', 9); }
}

UNIT_SUITE(sectionVessel)
{
    const auto m = fixture("vessel-binary.stl", 1e-3);
    u.check(m.has_value(), "vessel fixture reads");
    if (!m)
        return;
    const auto faces = recognise(*m, {});
    // Horizontal section through the shell: one closed curve of the 72-gon's vertices and chords.
    const auto z = frame({0, 0, 0.1}, {0, 0, 1});
    const auto plain = sectionMesh(*m, z, 1e-9);
    u.check(plain.size() == 1 && plain[0].closed, "z = 100 mm gives one closed curve: " + QString::number(plain.size()));
    if (plain.size() == 1) {
        double rMin = 1, rMax = 0;
        for (const auto &p : plain[0].points) {
            rMin = std::min(rMin, std::hypot(p.x, p.y));
            rMax = std::max(rMax, std::hypot(p.x, p.y));
        }
        u.check(std::fabs(rMax - 0.06) < 1e-8 && rMin < 0.06 - 1e-6, "unsnapped points lie on the tessellation: " + num(rMin * 1e3) + " to " + num(rMax * 1e3));
        u.check(std::all_of(plain[0].face.cbegin(), plain[0].face.cend(), [](int f) { return f == -1; }), "no faces: face is -1");
    }
    // With the recognised shell fitted (snapFitted), every point is on R 60.
    const auto snapped = sectionMesh(*m, faces, z, 1e-9, true);
    u.check(snapped.size() == 1 && snapped[0].closed, "snapped section is one closed curve");
    if (snapped.size() == 1) {
        double worst = 0;
        for (const auto &p : snapped[0].points)
            worst = std::max({worst, std::fabs(std::hypot(p.x, p.y) - 0.06), std::fabs(p.z - 0.1)});
        // The fixture's float coordinates put the fitted radius within 1e-9 m of 60 mm.
        u.check(worst < 1e-8, "snapped points on the R 60 shell and in the plane: " + num(worst));
        const int shell = snapped[0].face.value(0, -1);
        u.check(shell >= 0 && faces[shell].surface.type == SurfaceType::Cylinder
                    && std::all_of(snapped[0].face.cbegin(), snapped[0].face.cend(), [&](int f) { return f == shell; }),
                "every point belongs to the shell face");
        const auto flat = toPlane(snapped, z);
        u.check(flat.size() == 1 && flat[0].size() == snapped[0].points.size() + 1 && flat[0].first() == flat[0].last(),
                "toPlane closes the polyline");
        if (flat.size() == 1)
            u.near(std::fabs(planeArea(flat[0])), M_PI * 0.06 * 0.06, 0.002 * M_PI * 0.06 * 0.06, "section polygon area within 0.2% of pi R^2");
    }
    // Through the axis: one closed meridian outline from the dish pole to the lid.
    const auto x = frame({0, 0, 0}, {1, 0, 0});
    const auto meridian = sectionMesh(*m, faces, x, 1e-9, true);
    u.check(meridian.size() == 1 && meridian[0].closed, "axial section is one closed curve: " + QString::number(meridian.size()));
    if (meridian.size() == 1) {
        double zMin = 1, zMax = -1, yMax = 0, off = 0;
        for (const auto &p : meridian[0].points) {
            zMin = std::min(zMin, p.z);
            zMax = std::max(zMax, p.z);
            yMax = std::max(yMax, std::fabs(p.y));
            off = std::max(off, std::fabs(p.x));
        }
        const double pole = (std::sqrt(108.0 * 108 - 48.0 * 48) - 120) * 1e-3;
        u.near(zMin, pole, 1e-9, "dish pole depth");
        u.near(zMax, 0.16, 1e-12, "lid height");
        u.near(yMax, 0.06, 1e-9, "shell radius");
        u.check(off < 1e-12, "points lie in the plane: " + num(off));
        QSet<int> types;
        for (int f : meridian[0].face)
            if (f >= 0)
                types.insert(int(faces[f].surface.type));
        u.check(types.size() == 4, "the outline crosses lid, shell, knuckle and dish");
    }
}

UNIT_SUITE(sectionCube)
{
    const auto m = fixture("cube-flipped-binary.stl", 1);
    u.check(m.has_value(), "cube fixture reads");
    if (!m)
        return;
    const auto mid = sectionMesh(*m, frame({0, 0, 10}, {0, 0, 1}), 1e-9);
    u.check(mid.size() == 1 && mid[0].closed, "z = 10 gives one closed square");
    if (mid.size() == 1) {
        const auto flat = toPlane(mid, frame({0, 0, 10}, {0, 0, 1}));
        u.near(std::fabs(planeArea(flat[0])), 400, 1e-9, "square area 20 x 20");
    }
    // Through two opposite vertical edges: vertices on the plane count as above, once each.
    const auto diagonalFrame = frame({20, 0, 0}, unit(Vec3{1, 1, 0}));
    const auto diagonal = sectionMesh(*m, diagonalFrame, 1e-9);
    u.check(diagonal.size() == 1 && diagonal[0].closed, "plane through two edges gives one closed curve");
    if (diagonal.size() == 1) {
        double off = 0;
        for (const auto &p : diagonal[0].points)
            off = std::max(off, std::fabs(p.x + p.y - 20));
        u.check(off < 1e-12, "points on x + y = 20");
        u.near(std::fabs(planeArea(toPlane(diagonal, diagonalFrame)[0])), 20 * std::sqrt(2.0) * 20, 1e-9, "diagonal rectangle area");
        QSet<QString> distinct;
        for (const auto &p : diagonal[0].points)
            distinct.insert(num(p.x) + "," + num(p.y) + "," + num(p.z));
        u.check(distinct.size() == diagonal[0].points.size(), "no point repeats");
    }
    // A plane on a face, or outside the cube: nothing straddles it.
    u.check(sectionMesh(*m, frame({0, 0, 0}, {0, 0, 1}), 1e-9).isEmpty(), "plane on the bottom face gives no curve");
    u.check(sectionMesh(*m, frame({0, 0, 30}, {0, 0, 1}), 1e-9).isEmpty(), "plane above the cube gives no curve");
}

UNIT_SUITE(sectionOpenMesh)
{
    const auto m = fixture("open-box-binary.stl", 1);
    u.check(m.has_value(), "open box fixture reads");
    if (!m)
        return;
    // Horizontal: the four walls still close around.
    const auto ring = sectionMesh(*m, frame({0, 0, 10}, {0, 0, 1}), 1e-9);
    u.check(ring.size() == 1 && ring[0].closed, "horizontal section of the open box is closed");
    // Vertical: bottom and two walls, open at the missing top.
    const auto cup = sectionMesh(*m, frame({10, 0, 0}, {1, 0, 0}), 1e-9);
    u.check(cup.size() == 1 && !cup[0].closed, "vertical section is one open curve");
    if (cup.size() == 1 && cup[0].points.size() >= 2) {
        const auto a = cup[0].points.first(), b = cup[0].points.last();
        u.check(std::fabs(a.z - 20) < 1e-12 && std::fabs(b.z - 20) < 1e-12 && std::fabs(std::fabs(a.y - b.y) - 20) < 1e-12,
                "the open ends are the walls' top edges");
    }
    u.check(sectionMesh(TriMesh{}, frame({0, 0, 0}, {0, 0, 1}), 1e-9).isEmpty(), "an empty mesh has no section");
}
