// D-259 Task 7: segmentation into recognised faces and the selection helpers.
#include "unit.h"
#include "cad/importjob.h"
#include "cad/meshreaders.h"
#include "cad/recognise.h"
#include "fluid/vecmath.h"
#include <QHashSeed>
#include <cmath>
using namespace Fluid;
using namespace Cad;

namespace {
std::optional<TriMesh> fixtureSI(const QString &name)
{
    QString format, error;
    auto m = readMesh(":/cad/" + name, {}, &format, &error);
    if (!m)
        return m;
    heal(*m, 1e-6, true);
    for (auto &p : m->v)
        p = p * 1e-3;
    return m;
}
int ofType(const QVector<RefFace> &faces, SurfaceType t)
{
    int n = 0;
    for (const auto &f : faces)
        n += f.surface.type == t;
    return n;
}
int find(const QVector<RefFace> &faces, SurfaceType t)
{
    for (const auto &f : faces)
        if (f.surface.type == t)
            return f.index;
    return -1;
}
QString num(double x) { return QString::number(x, 'g', 6); }
QString kinds(const QVector<RefFace> &faces)
{
    QStringList out;
    for (const auto &f : faces)
        out << QString::fromUtf8(f.fingerprint);
    return out.join("; ");
}
// A box of 12 triangles per side split n x n, outward unless inward; vertices shared within a side.
void box(TriMesh &m, double half, int n, bool inward)
{
    for (int axis = 0; axis < 3; ++axis)
        for (int side = -1; side <= 1; side += 2) {
            const int base = m.v.size();
            for (int i = 0; i <= n; ++i)
                for (int j = 0; j <= n; ++j) {
                    double c[3];
                    c[axis] = side * half;
                    c[(axis + 1) % 3] = -half + 2 * half * i / n;
                    c[(axis + 2) % 3] = -half + 2 * half * j / n;
                    m.v << Vec3{c[0], c[1], c[2]};
                }
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    const int a = base + i * (n + 1) + j, b = a + n + 1, c = b + 1, d = a + 1;
                    // (axis+1) x (axis+2) = +axis: counter-clockwise seen from +axis.
                    const bool flip = (side > 0) == inward;
                    if (flip) {
                        m.t << std::array<int, 3>{a, d, c} << std::array<int, 3>{a, c, b};
                    } else {
                        m.t << std::array<int, 3>{a, b, c} << std::array<int, 3>{a, c, d};
                    }
                }
        }
}
}

UNIT_SUITE(recogniseVessel)
{
    const auto m = fixtureSI("vessel-binary.stl");
    u.check(m.has_value(), "vessel fixture reads");
    if (!m)
        return;
    const auto faces = recognise(*m, {});
    u.check(faces.size() == 4, "vessel gives four faces: " + kinds(faces));
    u.check(ofType(faces, SurfaceType::Plane) == 1 && ofType(faces, SurfaceType::Cylinder) == 1
            && ofType(faces, SurfaceType::Torus) == 1 && ofType(faces, SurfaceType::Sphere) == 1,
            "lid plane, shell cylinder, knuckle torus and dish sphere");
    int triangles = 0;
    for (const auto &f : faces)
        triangles += f.triangles.size();
    u.check(triangles == m->t.size(), "every triangle belongs to one face");
    const double zc = std::sqrt(108.0 * 108 - 48.0 * 48) * 1e-3;
    if (const int lid = find(faces, SurfaceType::Plane); lid >= 0) {
        const auto &s = faces[lid].surface;
        u.check(std::fabs(std::fabs(dot(unit(s.axis), {0, 0, 1})) - 1) < 1e-9 && std::fabs(s.point.z - 0.16) < 1e-9, "lid at z = 160 mm");
        u.check(faces[lid].loops.size() == 1 && faces[lid].loops[0].points.size() == 72, "lid has one 72-point loop");
    }
    if (const int shell = find(faces, SurfaceType::Cylinder); shell >= 0) {
        const auto &s = faces[shell].surface;
        u.check(std::fabs(s.radius - 0.06) < 1e-9, "shell cylinder R 60 mm: " + num(s.radius * 1e3));
        u.check(norm(cross(s.axis, {0, 0, 1})) < 1e-9 && std::hypot(s.point.x, s.point.y) < 1e-9, "shell axis is the z axis");
        u.check(faces[shell].loops.size() == 2, "shell has two loops");
        u.check(faces[shell].residual < 1e-9, "shell residual is round-off: " + num(faces[shell].residual));
    }
    if (const int knuckle = find(faces, SurfaceType::Torus); knuckle >= 0) {
        const auto &s = faces[knuckle].surface;
        u.check(std::fabs(s.radius - 0.048) < 1e-8 && std::fabs(s.minor - 0.012) < 1e-8 && std::fabs(s.point.z) < 1e-8,
                "knuckle torus R 48 r 12 centred at z = 0: " + num(s.radius * 1e3) + " " + num(s.minor * 1e3) + " " + num(s.point.z * 1e3));
        u.check(faces[knuckle].loops.size() == 2, "knuckle has two loops");
    }
    if (const int dish = find(faces, SurfaceType::Sphere); dish >= 0) {
        const auto &s = faces[dish].surface;
        u.check(std::fabs(s.radius - 0.12) < 1e-8 && std::fabs(s.point.z - zc) < 1e-8, "dish sphere R 120 centred on the axis: " + num(s.radius * 1e3));
        u.check(faces[dish].loops.size() == 1, "dish has one loop");
    }
    // Loops follow the triangles: the lid loop turns counter-clockwise about +z (outward up).
    if (const int lid = find(faces, SurfaceType::Plane); lid >= 0 && !faces[lid].loops.isEmpty()) {
        const auto &l = faces[lid].loops[0].points;
        double area = 0;
        for (int i = 0; i < l.size(); ++i)
            area += l[i].x * l[(i + 1) % l.size()].y - l[(i + 1) % l.size()].x * l[i].y;
        u.check(area > 0, "lid loop is counter-clockwise seen from outside");
    }
    const auto again = recognise(*m, {});
    bool same = again.size() == faces.size();
    for (int i = 0; same && i < faces.size(); ++i)
        same = again[i].fingerprint == faces[i].fingerprint;
    u.check(same, "fingerprints repeat on a second run");
}

UNIT_SUITE(recogniseSelection)
{
    const auto m = fixtureSI("vessel-binary.stl");
    if (!m)
        return;
    const auto faces = recognise(*m, {});
    const int lid = find(faces, SurfaceType::Plane), shell = find(faces, SurfaceType::Cylinder),
              knuckle = find(faces, SurfaceType::Torus), dish = find(faces, SurfaceType::Sphere);
    u.check(lid >= 0 && shell >= 0 && knuckle >= 0 && dish >= 0, "four faces found");
    if (lid < 0 || shell < 0 || knuckle < 0 || dish < 0)
        return;
    QVector<int> chain{shell, knuckle, dish};
    std::sort(chain.begin(), chain.end());
    u.check(tangentChain(*m, faces, shell, 8) == chain, "tangent chain from the shell: shell, knuckle, dish (not the lid)");
    u.check(tangentChain(*m, faces, lid, 8) == QVector<int>{lid}, "the lid's sharp edge ends its chain");
    u.check(sameType(faces, lid, 5e-5) == QVector<int>{lid}, "one plane");
    u.check(sameType(faces, shell, 5e-5) == QVector<int>{shell}, "one cylinder");
    u.check(coplanar(faces, lid, 5e-5) == QVector<int>{lid}, "the lid is alone on its plane");
    u.check(coplanar(faces, shell, 5e-5) == QVector<int>{shell}, "coplanar of a non-plane is the face");
    QVector<int> all{0, 1, 2, 3};
    u.check(wettedSide(*m, faces) == all, "single skin: every face is wetted");
    u.check(tangentChain(*m, faces, 99, 8).isEmpty() && sameType(faces, -1, 1).isEmpty(), "out-of-range faces give nothing");
}

UNIT_SUITE(recogniseNoisyCube)
{
    TriMesh m;
    box(m, 0.01, 10, false);
    heal(m, 1e-9, true);
    quint64 state = 1234567;
    for (auto &p : m.v) {
        auto r = [&] { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return double(state % 2001) / 1000 - 1; };
        p = p + Vec3{r(), r(), r()} * 5e-6;   // 0.005 mm
    }
    const auto faces = recognise(m, {});
    u.check(faces.size() == 6 && ofType(faces, SurfaceType::Plane) == 6, "noisy cube gives six planes: " + kinds(faces));
    bool square = true;
    for (const auto &f : faces)
        square &= f.loops.size() == 1 && std::fabs(f.area - 4e-4) < 1e-6 && f.residual < 5e-6;
    u.check(square, "each side: one loop, area 400 mm^2, residual under the noise");
    QVector<int> all{0, 1, 2, 3, 4, 5};
    u.check(sameType(faces, 0, 5e-5) == all, "same type: all six planes");
    u.check(coplanar(faces, 0, 5e-5).size() == 1, "no two sides coplanar");
    u.check(tangentChain(m, faces, 0, 8) == QVector<int>{0}, "right-angled edges end the tangent chain");
    // A thick wall: the inner skin faces the cavity.
    TriMesh wall;
    box(wall, 0.01, 1, false);
    box(wall, 0.008, 1, true);
    heal(wall, 1e-9, false);
    const auto skins = recognise(wall, {});
    const auto wetted = wettedSide(wall, skins);
    bool inner = wetted.size() == 6;
    for (int f : wetted)
        inner &= std::fabs(std::fabs(dot(skins[f].surface.point, unit(skins[f].surface.axis))) - 0.008) < 1e-9;
    u.check(skins.size() == 12 && inner, "thick wall: the six inner faces are the wetted side");
}

UNIT_SUITE(recogniseImportJob)
{
    QString why;
    ImportJob::Request request{":/cad/cylinder-binary.stl", "mm", "+z", 0.05, true};
    const auto d = importMesh(request, {}, {}, &why);
    u.check(d.has_value(), "import: " + why);
    if (d) {
        u.check(d->faces.size() == 3 && ofType(d->faces, SurfaceType::Plane) == 2 && ofType(d->faces, SurfaceType::Cylinder) == 1,
                "mesh import carries two planes and a cylinder: " + kinds(d->faces));
        const int c = find(d->faces, SurfaceType::Cylinder);
        u.check(c >= 0 && std::fabs(d->faces[c].surface.radius - 0.06) < 1e-9, "cylinder radius in SI");
        auto scaled = d->faces;
        scaleFaces(scaled, 1000);
        u.check(c >= 0 && std::fabs(scaled[c].surface.radius - 60) < 1e-6 && std::fabs(scaled[c].area - d->faces[c].area * 1e6) < 1e-6 * scaled[c].area,
                "scaleFaces scales lengths and areas");
    }
    request.recognise = false;
    const auto plain = importMesh(request, {}, {}, &why);
    u.check(plain && plain->faces.isEmpty(), "recognise off leaves faces empty");
    QVector<RefFace> none = recognise(TriMesh{}, {});
    u.check(none.isEmpty(), "an empty mesh has no faces");
    TriMesh m;
    box(m, 0.01, 2, false);
    u.check(recognise(m, {}, [](int) { return false; }).isEmpty(), "progress returning false cancels");
}

// The same mesh gives the same faces in every run: region growing and
// merging once followed QHash order, which Qt seeds per process (an STL
// imported twice gave 250 to 266 faces).
UNIT_SUITE(recogniseDeterministic)
{
    for (const QString name : {"bracket-binary.stl", "vessel-binary.stl"}) {
        const auto m = fixtureSI(name);
        u.check(m.has_value(), name + " reads");
        if (!m)
            continue;
        const auto signature = [&] {
            QStringList s;
            for (const auto &f : recognise(*m, {}))
                s << QString("%1 %2 %3").arg(int(f.surface.type)).arg(f.area, 0, 'g', 12).arg(f.surface.radius, 0, 'g', 12);
            return s;
        };
        QHashSeed::setDeterministicGlobalSeed();
        const auto first = signature();
        QStringList other;
        for (int k = 0; k < 3 && (other.isEmpty() || other == first); ++k) {
            QHashSeed::resetRandomGlobalSeed();
            other = signature();
        }
        QHashSeed::resetRandomGlobalSeed();
        u.check(!first.isEmpty() && other == first, name + ": the same faces under another hash seed (" + QString::number(first.size()) + " faces)");
    }
}

// FIX-009: the bracket extruded 10 mm (two vertex rings) gives cylinders for
// its R 30 and R 14 arcs, not spheres centred at mid-thickness.
UNIT_SUITE(recogniseThinExtrusion)
{
    const auto m = fixtureSI("bracket-binary.stl");
    u.check(m.has_value(), "bracket reads");
    if (!m)
        return;
    const auto faces = recognise(*m, {});
    QStringList cylinders;
    for (const auto &f : faces)
        if (f.surface.type == SurfaceType::Cylinder)
            cylinders << QString::number(f.surface.radius * 1e3, 'g', 6);
    u.check(ofType(faces, SurfaceType::Sphere) == 0, "no sphere on a straight extrusion: " + QString::number(ofType(faces, SurfaceType::Sphere)));
    u.check(cylinders.size() >= 2, "the arcs are cylinders, radii " + cylinders.join(", ") + " mm");
    // make-mesh-fixtures.py samples each arc every five degrees, two triangles per strip.
    auto wall = [&](double x, double y, double radius, int triangles) {
        int count = 0;
        for (const auto &f : faces) {
            const auto &s = f.surface;
            if (s.type != SurfaceType::Cylinder || std::fabs(s.radius - radius) > 1e-6)
                continue;
            ++count;
            u.check(std::fabs(s.axis.z - 1) < 1e-9 && std::hypot(s.point.x - x, s.point.y - y) < 1e-6,
                    "wall centre and +Z axis " + QString::fromUtf8(f.fingerprint));
            bool onWall = true;
            for (int t : f.triangles)
                for (int v : m->t[t]) {
                    const auto p = m->v[v];
                    onWall &= std::fabs(std::hypot(p.x - x, p.y - y) - radius) < 1e-7;
                }
            u.check(onWall && f.triangles.size() == triangles,
                    "complete wall " + num(radius) + " triangles " + QString::number(f.triangles.size()));
        }
        u.check(count == 1, "one wall R " + num(radius) + ": " + kinds(faces));
    };
    wall(.030, .190, .030, 72);
    wall(.074, .052, .014, 36);
    wall(.030, .166, .010, 144);
    int tangentPlanes = 0;
    for (const auto &f : faces) {
        if (f.surface.type != SurfaceType::Plane)
            continue;
        const auto &s = f.surface;
        const bool vertical = std::fabs(s.axis.x) > .99 && std::fabs(s.point.x - .060) < 5e-5;
        const bool horizontal = std::fabs(s.axis.y) > .99 && std::fabs(s.point.y - .038) < 5e-5;
        if (!vertical && !horizontal)
            continue;
        ++tangentPlanes;
        bool flat = f.triangles.size() == 2;
        for (int t : f.triangles)
            for (int v : m->t[t]) {
                const auto p = m->v[v];
                flat &= vertical ? std::fabs(p.x - .060) < 1e-9 && p.y >= .052 - 1e-9
                                 : std::fabs(p.y - .038) < 1e-9 && p.x >= .074 - 1e-9;
            }
        u.check(flat, "plane ends at fillet tangent " + QString::fromUtf8(f.fingerprint));
    }
    u.check(tangentPlanes == 2, "both tangent planes recognised");
}
