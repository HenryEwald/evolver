// SE-FIT E1 (D-EXP-1): STL export planning, diagnostics, writers and the
// save guards, on element pages in the bridge's own JSON shape. Read-back
// uses Cad::readStl, which shares no code with the writer.
#include "unit.h"
#include "cad/meshreaders.h"
#include "export/stlexport.h"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
using namespace StlExport;
namespace {
QJsonObject ref(const QString &ordinal)
{
    if (ordinal.isEmpty()) return {{"id", "0"}, {"null", true}};
    return {{"id", QString::number(ordinal.toInt() + 1000)}, {"ordinal", ordinal}, {"type", "vertex"}, {"inverted", false}};
}
struct Mesh {
    QVector<Vec3> v;
    struct F { QVector<int> c; QString front, back; };
    QVector<F> f;
    QSet<int> onConstraint;
};
// cube.fe after loading: each unit-cube face gets a centre vertex and four
// triangles, all listed outward with body 1 in front (D-EXP-1 convention).
Mesh cube()
{
    Mesh m;
    for (int i = 0; i < 8; ++i) m.v.append({double(i & 1), double((i >> 1) & 1), double((i >> 2) & 1)});
    // Corner rings ordered counter-clockwise seen from outside.
    const int faces[6][4] = {{0, 1, 5, 4}, {1, 3, 7, 5}, {3, 2, 6, 7}, {2, 0, 4, 6}, {4, 5, 7, 6}, {0, 2, 3, 1}};
    for (const auto &q : faces) {
        Vec3 c{0, 0, 0};
        for (int k : q) for (int i = 0; i < 3; ++i) c[i] += m.v[k][i] / 4;
        m.v.append(c);
        const int centre = m.v.size() - 1;
        for (int i = 0; i < 4; ++i) m.f.append({{centre, q[i], q[(i + 1) % 4]}, "1", ""});
    }
    return m;
}
Source source(const Mesh &m, const QString &rep = "SOAPFILM")
{
    QJsonArray vs, fs;
    for (int i = 0; i < m.v.size(); ++i) {
        QJsonObject e{{"ordinal", QString::number(i + 1)}, {"valid", true},
                      {"coordinates", QJsonArray{QString::number(m.v[i][0], 'g', 17), QString::number(m.v[i][1], 'g', 17), QString::number(m.v[i][2], 'g', 17)}}};
        if (m.onConstraint.contains(i)) e["constraints"] = QJsonArray{QJsonObject{{"number", "1"}}};
        vs.append(e);
    }
    vs.append(QJsonObject{{"ordinal", "999"}, {"valid", false}});
    for (int i = 0; i < m.f.size(); ++i) {
        QJsonArray corners;
        for (int c : m.f[i].c) corners.append(QJsonObject{{"vertex", ref(QString::number(c + 1))}, {"edge", ref("1")}});
        fs.append(QJsonObject{{"ordinal", QString::number(i + 1)}, {"valid", true}, {"corners", corners},
                              {"front_body", ref(m.f[i].front)}, {"back_body", ref(m.f[i].back)}});
    }
    Source s;
    s.representation = rep;
    s.modelType = "LINEAR";
    s.generation = 3;
    s.revision = 7;
    s.label = "cube.fe";
    // Two pages each, as the engine pages them.
    const auto half = [](const QJsonArray &a, bool first) { QJsonArray out; for (int i = 0; i < a.size(); ++i) if ((i < a.size() / 2) == first) out.append(a[i]); return out; };
    for (bool first : {true, false}) {
        addVertexPage(s, {{"elements", half(vs, first)}});
        addFacetPage(s, {{"elements", half(fs, first)}});
    }
    return s;
}
Identity same(const Source &s) { Identity i; i.available = true; i.generation = s.generation; i.revision = s.revision; i.sha256 = s.sha256; return i; }
std::optional<Cad::TriMesh> readBack(QByteArray bytes, QString *error)
{
    QBuffer b(&bytes);
    b.open(QIODevice::ReadOnly);
    return Cad::readStl(b, {}, error);
}
double volume(const Cad::TriMesh &m)
{
    double v = 0;
    for (const auto &t : m.t) {
        const auto &a = m.v[t[0]], &b = m.v[t[1]], &c = m.v[t[2]];
        v += (a.x * (b.y * c.z - b.z * c.y) - a.y * (b.x * c.z - b.z * c.x) + a.z * (b.x * c.y - b.y * c.x)) / 6;
    }
    return v;
}
QByteArray fileBytes(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>"); }
}

UNIT_SUITE(stlExportCube)
{
    const Source s = source(cube());
    u.check(s.vertices.size() == 14 && s.facets.size() == 24 && s.bodies == QStringList{"1"}, "pages: 14 vertices, 24 facets, body 1; invalid rows skipped");
    for (Selection sel : {Selection::AllFacets, Selection::Body}) {
        Options o; o.selection = sel; o.body = "1";
        const Plan p = plan(s, o);
        const QString tag = sel == Selection::Body ? "body 1" : "all facets";
        u.check(p.problem.isEmpty() && p.d.triangles == 24 && p.d.closed() && !p.needsAcknowledgement(), tag + ": 24 triangles, closed, no acknowledgement");
        u.near(p.d.signedVolume, 1.0, 1e-12, tag + ": signed volume");
        u.check(p.d.boundaryEdges == 0 && p.d.openLoops == 0 && p.d.inconsistentEdges == 0 && p.d.nonManifoldEdges == 0 && p.d.reversed == 0, tag + ": no boundary, winding or manifold findings");
        u.check(p.d.lo == Vec3{0, 0, 0} && p.d.hi == Vec3{1, 1, 1}, tag + ": bounds 0..1");
    }
    Options o; o.selection = Selection::FreeFacets;
    u.check(plan(s, o).problem == "There are no free facets", "free facets of a closed body: refused with a reason");
    o.selection = Selection::Body; o.body = "2";
    u.check(!plan(s, o).problem.isEmpty(), "missing body refused");
    o.body = "1"; o.scale = 10;
    const Plan scaled = plan(s, o);
    u.near(scaled.d.signedVolume, 1000.0, 1e-9, "scale 10: volume 1000");
    u.check(scaled.d.hi == Vec3{10, 10, 10}, "scale 10: bounds 0..10");
    for (double bad : {0.0, -1.0, std::nan("")}) { o.scale = bad; u.check(!plan(s, o).problem.isEmpty(), QString("scale %1 refused").arg(bad)); }
    o.scale = 1; o.digits = 5;
    u.check(!plan(s, o).problem.isEmpty(), "5 digits refused");
}

UNIT_SUITE(stlExportReversedBody)
{
    Mesh m = cube();
    for (auto &f : m.f) { std::reverse(f.c.begin(), f.c.end()); std::swap(f.front, f.back); }
    const Source s = source(m);
    Options o; o.selection = Selection::Body; o.body = "1";
    const Plan p = plan(s, o);
    u.check(p.d.triangles == 24 && p.d.reversed == 24, "reversed body: every facet written reversed");
    u.near(p.d.signedVolume, 1.0, 1e-12, "reversed body: outward, volume +1");
    o.selection = Selection::AllFacets;
    u.near(plan(s, o).d.signedVolume, -1.0, 1e-12, "all facets keep engine orientation: volume -1");
    // A single flipped facet in a facet selection is reported, not hidden.
    Mesh bad = cube();
    std::reverse(bad.f[0].c.begin(), bad.f[0].c.end());
    const Plan q = plan(source(bad), o);
    u.check(q.d.inconsistentEdges == 3 && !q.notes.filter("inconsistent winding").isEmpty(), "one flipped triangle: 3 inconsistent edges noted");
}

UNIT_SUITE(stlExportOpenFilm)
{
    Mesh m = cube();
    m.f.remove(16, 8);   // drop the top (z=1) and bottom (z=0) faces: an open tube
    for (auto &f : m.f) f.front.clear();
    for (int i = 0; i < 4; ++i) m.onConstraint.insert(i);   // bottom ring on a wall constraint
    const Source s = source(m);
    Options o; o.selection = Selection::FreeFacets;
    const Plan p = plan(s, o);
    u.check(p.problem.isEmpty() && p.d.triangles == 16, "open tube: 16 free triangles");
    u.check(p.d.boundaryEdges == 8 && p.d.openLoops == 2, QString("open tube: 8 boundary edges in 2 loops (%1, %2)").arg(p.d.boundaryEdges).arg(p.d.openLoops));
    u.check(p.d.wallEdges == 4, QString("open tube: 4 boundary edges on the wall constraint (%1)").arg(p.d.wallEdges));
    u.check(!p.d.closed() && p.needsAcknowledgement(), "open tube needs acknowledgement");
    u.check(sidecar(s, o, p).value("diagnostics").toObject().value("signed_volume").isNull(), "open tube: sidecar gives no signed volume");

    QTemporaryDir dir;
    const QString path = dir.filePath("film.stl");
    QString why;
    u.check(!save(path, s, o, p, false, same(s), &why) && !QFile::exists(path) && why.contains("acknowledge"), "save refuses an unacknowledged open film and writes nothing");
    u.check(save(path, s, o, p, true, same(s), &why) && QFile::exists(path) && QFile::exists(path + ".json"), "acknowledged open film saves STL and sidecar: " + why);
}

UNIT_SUITE(stlExportDegenerateAndModels)
{
    Mesh m = cube();
    m.v.append({0.5, 0, 0});
    m.f.append({{0, 1, int(m.v.size() - 1)}, "", ""});   // collinear: zero area
    const Source s = source(m);
    Options o;
    const Plan p = plan(s, o);
    u.check(p.d.degenerate == 1 && p.d.triangles == 24 && !p.notes.filter("degenerate").isEmpty(), "collinear facet omitted and counted");
    Source poly = source(cube());
    poly.facets.append({"99", {"1", "2", "4", "3"}, "", ""});   // a quad: fan-triangulated
    const Plan pq = plan(poly, o);
    u.check(pq.d.fanned == 1 && pq.d.triangles == 26, "quad facet fan-triangulated into 2");
    Source q = source(cube());
    q.modelType = "QUADRATIC";
    u.check(!plan(q, o).notes.filter("midpoints").isEmpty(), "quadratic model notes omitted midpoints");
    for (auto [field, expect] : std::initializer_list<std::pair<int, const char *>>{{0, "String"}, {1, "Simplex"}, {2, "3-D"}, {3, "Torus"}, {4, "Symmetry"}}) {
        Source r = source(cube());
        if (field == 0) r.representation = "STRING";
        if (field == 1) r.representation = "SIMPLEX";
        if (field == 2) r.spaceDimension = 4;
        if (field == 3) r.torus = true;
        if (field == 4) r.symmetry = true;
        u.check(plan(r, o).problem.contains(expect), QString("refused: ") + expect);
    }
    Source bad;
    QJsonObject page{{"elements", QJsonArray{QJsonObject{{"ordinal", "1"}, {"coordinates", QJsonArray{"0", "1"}}}}}};
    u.check(!addVertexPage(bad, page).isEmpty(), "2-coordinate vertex refused");
    page = {{"elements", QJsonArray{QJsonObject{{"ordinal", "1"}, {"coordinates", QJsonArray{"0", "nan", "1"}}}}}};
    u.check(!addVertexPage(bad, page).isEmpty(), "non-finite coordinate refused");
    Source missing = source(cube());
    missing.vertices.remove("1");
    u.check(plan(missing, o).problem.contains("not read"), "facet referring to an unread vertex refused");
}

UNIT_SUITE(stlExportWritersReadBack)
{
    Mesh m = cube();
    for (auto &p : m.v) for (auto &c : p) c = c / 3.0 - 0.25;   // inexact coordinates
    const Source s = source(m);
    Options o; o.selection = Selection::Body; o.body = "1"; o.digits = 12;
    const Plan p = plan(s, o);
    QString error;
    const QByteArray text = ascii(p, o, "unit cube");
    u.check(text.startsWith("solid unit_cube\n") && text.trimmed().endsWith("endsolid unit_cube"), "ASCII solid header and footer");
    u.check(text.count("facet normal") == 24 && text.count("vertex ") == 72, "ASCII has 24 facets and 72 vertex lines");
    u.check(text.contains("-2.50000000000e-01") && text.contains("8.33333333333e-02"), "12 significant digits written");
    auto a = readBack(text, &error);
    u.check(a && a->t.size() == 24, "Cad::readStl reads 24 ASCII triangles: " + error);
    if (a) u.near(volume(*a), 1.0 / 27, 1e-11, "ASCII read-back volume (1/3)^3");
    const QByteArray bin = binary(p, "unit cube");
    u.check(bin.size() == 84 + 24 * 50 && !bin.startsWith("solid"), "binary size 84 + 50 x 24 and header not 'solid'");
    auto b = readBack(bin, &error);
    u.check(b && b->t.size() == 24, "Cad::readStl reads 24 binary triangles: " + error);
    if (b) u.near(volume(*b), 1.0 / 27, 1e-6, "binary (float32) read-back volume");
    // Normals agree with the winding (outward for the body).
    bool outward = true;
    const QList<QByteArray> lines = text.split('\n');
    for (int i = 0; i < lines.size(); ++i)
        if (lines[i].contains("facet normal")) {
            const auto n = lines[i].simplified().split(' ');
            const auto v0 = lines[i + 2].simplified().split(' ');
            // Outward: the normal points away from the cube centre (-1/12 each).
            const double centre = 1.0 / 6 - 0.25;
            double d = 0;
            for (int k = 0; k < 3; ++k) d += n[2 + k].toDouble() * (v0[1 + k].toDouble() - centre);
            outward = outward && d > 0;
        }
    u.check(outward, "every ASCII normal points out of the body");
}

UNIT_SUITE(stlExportSaveGuards)
{
    const Source s = source(cube());
    Options o; o.selection = Selection::Body; o.body = "1";
    const Plan p = plan(s, o);
    QTemporaryDir dir;
    const QString path = dir.filePath("cube.stl");
    { QFile f(path); f.open(QIODevice::WriteOnly); f.write("keep"); }
    QString why;
    Identity later = same(s); later.revision = 8;
    u.check(!save(path, s, o, p, false, later, &why) && why.contains("changed") && fileBytes(path) == "keep", "stale revision refused, destination kept");
    Identity restarted = same(s); restarted.generation = 4;
    u.check(!save(path, s, o, p, false, restarted, &why) && why.contains("restarted") && fileBytes(path) == "keep", "new generation refused, destination kept");
    Identity gone; gone.available = false;
    u.check(!save(path, s, o, p, false, gone, &why) && fileBytes(path) == "keep", "unavailable source refused");
    Source retained = s; retained.kind = "retained"; retained.sha256 = QByteArray(32, 'a');
    Identity edited = same(retained); edited.sha256 = QByteArray(32, 'b');
    u.check(!save(path, retained, o, p, false, edited, &why) && why.contains("retained") && fileBytes(path) == "keep", "changed retained file refused");
    auto shortWriter = [](QSaveFile &f, const QByteArray &b) { return f.write(b.left(b.size() / 2)); };
    u.check(!save(path, s, o, p, false, same(s), &why, shortWriter) && why.contains("incomplete") && fileBytes(path) == "keep", "failed write keeps the destination");
    u.check(QDir(dir.path()).entryList(QDir::Files) == QStringList{"cube.stl"}, "failed write leaves no temporary or sidecar file");
    u.check(save(path, s, o, p, false, same(s), &why) && fileBytes(path).startsWith("solid"), "matching identity replaces the destination: " + why);
    QFile side(path + ".json");
    side.open(QIODevice::ReadOnly);
    const auto j = QJsonDocument::fromJson(side.readAll()).object();
    u.check(j.value("format_version").toInt() == 1 && j.value("diagnostics").toObject().value("triangles").toInt() == 24
            && j.value("source").toObject().value("revision").toString() == "7" && j.value("selection").toObject().value("body").toString() == "1",
            "sidecar records version, triangles, revision and body");
    u.near(j.value("diagnostics").toObject().value("signed_volume").toDouble(), 1.0, 1e-12, "sidecar signed volume");
}
