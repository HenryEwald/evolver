// D-259 Task 2: the STL, OBJ and PLY readers and mesh healing on the
// fixtures of scripts/cad/make-mesh-fixtures.py.
#include "unit.h"
#include "cad/meshreaders.h"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
using namespace Cad;
namespace {
QString fixture(const QString &name) { return QStringLiteral(":/cad/") + name; }
QByteArray bytes(const QString &name)
{
    QFile f(fixture(name));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
std::optional<TriMesh> readBytes(QByteArray data, const QString &format, QString *error, const ReadLimits &limits = {})
{
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    return format == "stl" ? readStl(buffer, limits, error) : format == "obj" ? readObj(buffer, limits, error) : readPly(buffer, limits, error);
}
struct Expect { QString shape; int vertices, triangles; Fluid::Vec3 lo, hi; };
}

UNIT_SUITE(meshReadersFixtures)
{
    const QVector<Expect> shapes{
        {"cylinder", 130, 256, {-60, -60, 0}, {60, 60, 186}},
        {"vessel", 1370, 2736, {-60, -60, -23.2532}, {60, 60, 160}},
        {"cube-flipped", 8, 12, {0, 0, 0}, {20, 20, 20}},
        {"open-box", 8, 10, {0, 0, 0}, {20, 20, 20}},
        {"nonmanifold", 14, 24, {0, 0, 0}, {20, 20, 10}}};
    for (const auto &s : shapes)
        for (const QString &file : {s.shape + "-ascii.stl", s.shape + "-binary.stl", s.shape + ".obj", s.shape + ".ply"}) {
            QString format, error;
            auto mesh = readMesh(fixture(file), {}, &format, &error);
            u.check(mesh.has_value(), file + " reads: " + error);
            if (!mesh)
                continue;
            u.check(format == QFileInfo(file).suffix(), file + " format " + format);
            const auto r = heal(*mesh, 1e-6, false);
            u.check(r.vertices == s.vertices && r.triangles == s.triangles,
                    QString("%1: %2 vertices, %3 triangles").arg(file).arg(r.vertices).arg(r.triangles));
            const double tol = 1e-3;
            u.check(std::fabs(r.boxMin.x - s.lo.x) < tol && std::fabs(r.boxMin.y - s.lo.y) < tol && std::fabs(r.boxMin.z - s.lo.z) < tol
                        && std::fabs(r.boxMax.x - s.hi.x) < tol && std::fabs(r.boxMax.y - s.hi.y) < tol && std::fabs(r.boxMax.z - s.hi.z) < tol,
                    QString("%1: box (%2 %3 %4) to (%5 %6 %7)").arg(file).arg(r.boxMin.x).arg(r.boxMin.y).arg(r.boxMin.z).arg(r.boxMax.x).arg(r.boxMax.y).arg(r.boxMax.z));
        }
}

UNIT_SUITE(meshReadersHealing)
{
    QString format, error;
    for (const QString shape : {"cylinder", "vessel"}) {
        auto m = readMesh(fixture(shape + "-binary.stl"), {}, &format, &error);
        const auto r = m ? inspect(*m) : MeshReport{};
        u.check(m && r.watertight && r.openEdges == 0 && r.nonManifoldEdges == 0 && r.flipped == 0 && r.components == 1,
                shape + " is one watertight, consistently outward component");
    }
    // The cube with one triangle wound the wrong way.
    auto cube = readMesh(fixture("cube-flipped-ascii.stl"), {}, &format, &error);
    if (cube) {
        const auto before = inspect(*cube);
        u.check(before.flipped == 1 && !before.watertight, QString("flipped cube: inspect finds %1 flipped triangle").arg(before.flipped));
        auto healed = *cube;
        const auto r = heal(healed, 1e-6, true);
        u.check(r.flipped == 1 && r.watertight && r.warnings.join(';').contains("Reoriented 1"), "heal reorients the one triangle");
        u.check(inspect(healed).flipped == 0, "after healing nothing is left to flip");
        // Outward: the signed volume is positive.
        double volume = 0;
        for (const auto &t : healed.t) {
            const auto a = healed.v[t[0]], b = healed.v[t[1]], c = healed.v[t[2]];
            volume += (a.x * (b.y * c.z - b.z * c.y) - a.y * (b.x * c.z - b.z * c.x) + a.z * (b.x * c.y - b.y * c.x)) / 6;
        }
        u.near(volume, 8000, 1e-9, "healed cube encloses +8000 mm^3");
    } else {
        u.check(false, "cube-flipped reads: " + error);
    }
    // A cube turned fully inside out is turned back outward.
    if (cube) {
        auto inside = *cube;
        for (auto &t : inside.t)
            std::swap(t[1], t[2]);
        const auto r = heal(inside, 1e-6, true);
        u.check(r.watertight && inspect(inside).flipped == 0, QString("inside-out cube is turned outward (%1 flipped)").arg(r.flipped));
    }
    // Welding: an STL whose corners differ by 1e-9 welds at 1e-6 but not at 0.
    {
        TriMesh m;
        m.v = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1e-9, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        m.t = {{0, 1, 2}, {3, 4, 5}};
        auto exact = m;
        u.check(heal(exact, 0, false).vertices == 5, "tolerance 0 welds only identical coordinates");
        u.check(heal(m, 1e-6, false).vertices == 4, "tolerance 1e-6 welds near-identical corners");
    }
    // Degenerate and duplicate triangles are dropped.
    {
        TriMesh m;
        m.v = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
        m.t = {{0, 1, 2}, {0, 0, 2}, {2, 1, 0}};
        const auto r = heal(m, 1e-6, false);
        u.check(r.triangles == 1 && r.warnings.join(';').contains("degenerate") && r.warnings.join(';').contains("duplicate"),
                "degenerate and duplicate triangles are removed and reported");
    }
    auto open = readMesh(fixture("open-box.obj"), {}, &format, &error);
    const auto ro = open ? heal(*open, 1e-6, true) : MeshReport{};
    u.check(open && ro.openEdges == 4 && !ro.watertight && ro.warnings.join(';').contains("4 open edges"), QString("open box: %1 open edges").arg(ro.openEdges));
    auto pair = readMesh(fixture("nonmanifold.ply"), {}, &format, &error);
    const auto rp = pair ? heal(*pair, 1e-6, true) : MeshReport{};
    u.check(pair && rp.nonManifoldEdges == 1 && !rp.watertight && rp.components == 2,
            QString("non-manifold pair: %1 non-manifold edge, %2 components").arg(rp.nonManifoldEdges).arg(rp.components));
}

UNIT_SUITE(meshReadersErrors)
{
    QString error;
    // Truncated binary STL: the size no longer matches the header, error names the offset.
    QByteArray binary = bytes("cube-flipped-binary.stl");
    u.check(binary.size() == 84 + 50 * 12, "binary cube fixture has the expected size");
    QByteArray cut = binary.left(84 + 50 * 5 + 7);
    u.check(!readBytes(cut, "stl", &error) && error.contains("byte offset") && error.contains("12 triangles"), "truncated binary STL: " + error);
    // Binary detection is by size, not by a "solid" prefix.
    QByteArray solidHeader = binary;
    solidHeader.replace(0, 5, "solid");
    const auto bySize = readBytes(solidHeader, "stl", &error);
    u.check(bySize && bySize->t.size() == 12, "a binary STL whose header starts with 'solid' still reads as binary");
    // ASCII errors name the line.
    QByteArray ascii = bytes("cube-flipped-ascii.stl");
    QList<QByteArray> lines = ascii.split('\n');
    lines[4] = "      vertex 1 2 oops";
    u.check(!readBytes(lines.join('\n'), "stl", &error) && error.startsWith("line 5:"), "bad ASCII STL vertex: " + error);
    lines = ascii.split('\n');
    lines.removeAt(5);
    u.check(!readBytes(lines.join('\n'), "stl", &error) && error.contains("2 vertices"), "two-vertex STL facet: " + error);
    u.check(!readBytes("solid x\n  facet normal 0 0 1\n    outer loop\n", "stl", &error) && error.contains("ends inside"), "ASCII STL ending in a loop: " + error);
    u.check(!readBytes("hello", "stl", &error) && error.contains("too short"), "short garbage: " + error);
    // OBJ
    u.check(!readBytes("v 0 0 0\nv 1 0 0\nf 1 2 3\n", "obj", &error) && error.startsWith("line 3:"), "OBJ face index out of range: " + error);
    u.check(!readBytes("v 0 0 0\nv 1 0 nan\n", "obj", &error) && error.startsWith("line 2:"), "OBJ non-finite vertex: " + error);
    const auto negative = readBytes("v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\nf -4 -3 -2 -1\n", "obj", &error);
    u.check(negative && negative->t.size() == 2, "OBJ negative indices and a quad fan into two triangles");
    // PLY
    QByteArray ply = bytes("cube-flipped.ply");
    QByteArray badPly = ply;
    badPly.replace("format ascii", "format rot13");
    u.check(!readBytes(badPly, "ply", &error) && error.startsWith("line 2:"), "unknown PLY format: " + error);
    QByteArray shortPly = ply.left(ply.size() - 10);
    u.check(!readBytes(shortPly, "ply", &error) && error.contains("line"), "PLY ending early: " + error);
    QByteArray bin = bytes("cylinder.ply");
    u.check(!readBytes(bin.left(bin.size() - 3), "ply", &error) && error.startsWith("byte offset"), "truncated binary PLY: " + error);
    QByteArray big = bytes("vessel.ply");
    const auto bigMesh = readBytes(big, "ply", &error);
    u.check(bigMesh && bigMesh->t.size() == 2736, "big-endian PLY reads");
    // Limits.
    ReadLimits small;
    small.maxBytes = 1000;
    u.check(!readBytes(bytes("cylinder-ascii.stl"), "stl", &error, small) && error.contains("limit"), "file over the byte limit: " + error);
    ReadLimits few;
    few.maxTriangles = 10;
    u.check(!readBytes(binary, "stl", &error, few) && error.contains("limit"), "binary STL over the triangle limit: " + error);
    u.check(!readBytes(ascii, "stl", &error, few) && error.contains("limit"), "ASCII STL over the triangle limit: " + error);
    u.check(!readBytes(ply, "ply", &error, few) && error.contains("limit"), "PLY over the triangle limit: " + error);
    ReadLimits stop;
    stop.cancelled = [] { return true; };
    u.check(!readBytes(bytes("vessel-binary.stl"), "stl", &error, stop) && error == "Cancelled", "cancel stops a read");
    QString format;
    u.check(!readMesh(fixture("missing.stl"), {}, &format, &error) && error.contains("missing.stl"), "missing file names the file: " + error);
    u.check(!readMesh(fixture("x.3mf"), {}, &format, &error) && error.contains("Unsupported"), "unknown extension refused: " + error);
}
