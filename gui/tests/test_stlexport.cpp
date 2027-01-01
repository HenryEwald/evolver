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
    // FIX-453: a sidecar that cannot be written or replaced keeps the earlier pair.
    const QByteArray earlierRecord = fileBytes(path + ".json");
    auto put = [](const QString &name, const QByteArray &b) { QFile f(name); return f.open(QIODevice::WriteOnly) && f.write(b) == b.size(); };
    u.check(put(path, "earlier") && !earlierRecord.isEmpty(), "earlier pair in place");
    auto shortRecord = [](QSaveFile &f, const QByteArray &b) { return f.write(b.startsWith('{') ? b.left(b.size() / 2) : b); };
    u.check(!save(path, s, o, p, false, same(s), &why, shortRecord) && why.contains("cube.stl.json: incomplete") && fileBytes(path) == "earlier" && fileBytes(path + ".json") == earlierRecord,
            "FIX-453 a failed sidecar write keeps the earlier STL and sidecar: " + why);
    QFile::setPermissions(path + ".json", QFile::ReadOwner | QFile::ReadUser);
    u.check(!save(path, s, o, p, false, same(s), &why) && fileBytes(path) == "earlier" && fileBytes(path + ".json") == earlierRecord,
            "FIX-453 a read-only sidecar keeps the earlier STL and sidecar: " + why);
    QFile::setPermissions(path + ".json", QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser | QFile::WriteUser);
    u.check(QDir(dir.path()).entryList(QDir::Files) == QStringList{"cube.stl", "cube.stl.json"}, "FIX-453 a failed pair leaves no other file");
    u.check(save(path, s, o, p, false, same(s), &why) && fileBytes(path).startsWith("solid"), "the pair can be saved again: " + why);
    QFile side(path + ".json");
    side.open(QIODevice::ReadOnly);
    const auto j = QJsonDocument::fromJson(side.readAll()).object();
    u.check(j.value("format_version").toInt() == 1 && j.value("diagnostics").toObject().value("triangles").toInt() == 24
            && j.value("source").toObject().value("revision").toString() == "7" && j.value("selection").toObject().value("body").toString() == "1",
            "sidecar records version, triangles, revision and body");
    u.near(j.value("diagnostics").toObject().value("signed_volume").toDouble(), 1.0, 1e-12, "sidecar signed volume");
}

// SE-FIT E2 (D-EXP-4): transformed copies.
namespace {
// cube() without its x=0 face: an open box whose missing wall lies on the
// mirror plane, so its X reflection closes it.
Mesh halfBox()
{
    Mesh m = cube();
    m.f.remove(12, 4);
    return m;
}
QStringList facetsText(const Plan &p)
{
    QStringList out;
    for (const auto &t : p.triangles) {
        QStringList c;
        for (const auto &v : t) c << QString("%1 %2 %3").arg(v[0], 0, 'g', 15).arg(v[1], 0, 'g', 15).arg(v[2], 0, 'g', 15);
        out << c.join(" | ");
    }
    std::sort(out.begin(), out.end());
    return out;
}
Vec3 cross(const Vec3 &a, const Vec3 &b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
Matrix diag(double x, double y, double z) { Matrix m = identity(); m[0] = x; m[5] = y; m[10] = z; return m; }
QJsonObject display(const QVector<Matrix> &ms, bool truncated = false)
{
    QJsonArray rows;
    for (const auto &m : ms) { QJsonArray r; for (double v : m) r.append(QString::number(v, 'g', 17)); rows.append(r); }
    return {{"view_transform_matrix_count", ms.size()}, {"view_transform_matrices", rows}, {"view_transform_matrices_truncated", truncated}};
}
}

UNIT_SUITE(stlExportReflectedHalfBox)
{
    const Source s = source(halfBox());
    Options o; o.selection = Selection::Body; o.body = "1";
    const Plan half = plan(s, o);
    u.check(half.d.triangles == 20 && half.d.openLoops == 1 && half.d.copies == 1 && half.d.weldedVertices == 0, "half box alone: 20 triangles, one open loop, one copy");
    o.operation = Operation::ReflectX;
    const Plan p = plan(s, o);
    u.check(p.problem.isEmpty() && p.d.copies == 2 && p.d.reflectedCopies == 1 && p.d.trianglesPerCopy == 20, "reflect X: 2 copies, one reflected, 20 triangles each: " + p.problem);
    u.check(p.d.triangles == 40 && p.d.closed() && p.d.inconsistentEdges == 0 && p.d.weldedVertices == 4 && p.d.seamFacesRemoved == 0,
            QString("reflect X: seam welded at 4 vertices, closed, consistent winding (%1 triangles, %2 boundary, %3 welded)").arg(p.d.triangles).arg(p.d.boundaryEdges).arg(p.d.weldedVertices));
    u.near(p.d.signedVolume, 2.0, 1e-12, "reflect X: volume doubles to 2 (normals outward)");
    u.check(p.d.lo == Vec3{-1, 0, 0} && p.d.hi == Vec3{1, 1, 1}, "reflect X: extent -1..1 in x");
    QString why;
    const auto back = readBack(ascii(p, o, "halfbox"), &why);
    u.check(back && back->t.size() == 40, "reflect X: second reader parses 40 triangles: " + why);
    if (back) u.near(volume(*back), 2.0, 1e-9, "reflect X: second reader volume 2");
    // Every reflected triangle's normal points away from the box centre.
    int inward = 0;
    for (const auto &t : p.triangles) {
        const Vec3 n = cross(Vec3{t[1][0] - t[0][0], t[1][1] - t[0][1], t[1][2] - t[0][2]}, Vec3{t[2][0] - t[0][0], t[2][1] - t[0][1], t[2][2] - t[0][2]});
        const Vec3 c{(t[0][0] + t[1][0] + t[2][0]) / 3, (t[0][1] + t[1][1] + t[2][1]) / 3 - 0.5, (t[0][2] + t[1][2] + t[2][2]) / 3 - 0.5};
        if (n[0] * c[0] + n[1] * c[1] + n[2] * c[2] <= 0) ++inward;
    }
    u.check(inward == 0, QString("reflect X: no inward normals (%1)").arg(inward));
    const QJsonObject tj = sidecar(s, o, p).value("transform").toObject();
    u.check(tj.value("operation") == "reflect_x" && tj.value("copies_written") == 2 && tj.value("matrices").toArray().size() == 2
            && tj.value("determinants").toArray().at(1).toDouble() == -1 && tj.value("welded_vertices") == 4 && tj.value("seam") == "merge",
            "sidecar records operation, matrices, determinants, weld count and seam policy");

    o.copies = 3;
    const Plan repeated = plan(s, o);
    u.check(repeated.d.copies == 2 && repeated.d.skippedCopies == 2 && repeated.d.triangles == 40 && !repeated.notes.filter("skipped").isEmpty(),
            QString("reflect X three times: the repeats are skipped and reported (%1 copies, %2 skipped)").arg(repeated.d.copies).arg(repeated.d.skippedCopies));
    o.copies = 1;
    o.seam = Seam::Keep;
    const Plan kept = plan(s, o);
    u.check(kept.d.triangles == 40 && kept.d.weldedVertices == 0 && kept.d.boundaryEdges == 8 && kept.d.openLoops == 2 && kept.needsAcknowledgement(),
            QString("keep copies separate: nothing welded, both seams stay open (%1 loops)").arg(kept.d.openLoops));
    o.seam = Seam::Merge;
    for (int bad : {0, kMaxCopies + 1}) { o.copies = bad; u.check(!plan(s, o).problem.isEmpty(), QString("%1 copies refused").arg(bad)); }
    o.copies = 1;
    o.operation = Operation::ReflectY;
    const Plan apart = plan(s, o);
    // The y=0 face lies on this mirror: an interior wall removed from both
    // copies; the two x=0 holes join into one rectangle.
    u.check(apart.d.copies == 2 && apart.d.weldedVertices == 5 && apart.d.seamFacesRemoved == 8 && apart.d.triangles == 32
            && apart.d.boundaryEdges == 6 && apart.d.openLoops == 1,
            QString("reflect Y: wall on the mirror removed, holes joined (%1 welded, %2 removed, %3 boundary edges, %4 loops)")
                .arg(apart.d.weldedVertices).arg(apart.d.seamFacesRemoved).arg(apart.d.boundaryEdges).arg(apart.d.openLoops));
}

UNIT_SUITE(stlExportCoincidentSeams)
{
    const Source s = source(cube());
    Options o; o.selection = Selection::Body; o.body = "1"; o.operation = Operation::ReflectX;
    const Plan p = plan(s, o);
    u.check(p.d.trianglesBeforeSeam == 48 && p.d.seamFacesRemoved == 8 && p.d.triangles == 40 && p.d.closed(),
            QString("reflected closed cube: the shared x=0 wall (opposite orientations) is removed from both copies (%1 removed, %2 left)").arg(p.d.seamFacesRemoved).arg(p.d.triangles));
    u.near(p.d.signedVolume, 2.0, 1e-12, "reflected closed cube: volume 2");
    o.seam = Seam::Keep;
    const Plan kept = plan(s, o);
    u.check(kept.d.triangles == 48 && kept.d.seamFacesRemoved == 0, "keep policy keeps both walls");

    // Same orientation: a square film in z=0 rotated half a turn about z
    // lands on itself; one of each coincident pair is kept.
    Mesh sq;
    sq.v = {{-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}, {0, 0, 0}};
    for (int i = 0; i < 4; ++i) sq.f.append({{4, i, (i + 1) % 4}, "", ""});
    Source film = source(sq);
    addTransforms(film, display({identity(), diag(-1, -1, 1)}));
    Options f; f.operation = Operation::ViewTransform; f.transformIndex = 1;
    const Plan turned = plan(film, f);
    u.check(turned.d.trianglesBeforeSeam == 8 && turned.d.seamFacesRemoved == 4 && turned.d.triangles == 4 && turned.d.openLoops == 1,
            QString("half turn onto itself: duplicate faces kept once (%1 removed)").arg(turned.d.seamFacesRemoved));
}

UNIT_SUITE(stlExportViewTransforms)
{
    Source s = source(halfBox());
    Options o; o.selection = Selection::Body; o.body = "1";
    o.operation = Operation::ViewTransform;
    u.check(plan(s, o).problem.contains("no view transforms"), "view transform without published matrices refused");
    u.check(addTransforms(s, display({identity(), diag(-1, 1, 1)})).isEmpty() && s.transforms.size() == 2 && s.transformCount == 2 && !s.transformsTruncated,
            "two published matrices read");
    Options r = o; r.operation = Operation::ReflectX;
    const QStringList reflect = facetsText(plan(s, r));
    const Plan view = plan(s, o);
    o.operation = Operation::AllViewTransforms;
    const Plan all = plan(s, o);
    u.check(view.problem.isEmpty() && facetsText(view) == reflect && facetsText(all) == reflect && all.d.copies == 2,
            "reflect X, view transform 1 and all view transforms write the same triangles");
    o.copies = 5;
    u.check(plan(s, o).d.copies == 2, "all view transforms ignore the copy count and never double the displayed copies");
    o.copies = 1;

    // no_transform facets are written once, untransformed (graphgen.c).
    Source nt = s;
    nt.facets[0].noTransform = true;
    const Plan ntAll = plan(nt, o);
    o.operation = Operation::ViewTransform;
    const Plan ntView = plan(nt, o);
    u.check(ntAll.d.trianglesBeforeSeam == 39 && ntView.d.trianglesBeforeSeam == 39 && ntView.d.trianglesPerCopy == -1 && ntAll.d.copies == 3,
            QString("no_transform facet copied by neither (%1, %2 triangles)").arg(ntAll.d.trianglesBeforeSeam).arg(ntView.d.trianglesBeforeSeam));

    o.transformIndex = 2;
    u.check(plan(s, o).problem.contains("does not exist"), "missing view transform index refused");
    o.transformIndex = 1;
    Source bad = s;
    bad.transforms[1] = diag(1, 0, 1);
    u.check(plan(bad, o).problem.contains("singular"), "singular transform refused");
    bad.transforms[1] = identity();
    bad.transforms[1][12] = 0.5;
    u.check(plan(bad, o).problem.contains("not affine"), "projective (non-affine) transform refused");
    Source cut = s;
    addTransforms(cut, display({identity()}, true));
    u.check(cut.transformsTruncated && plan(cut, o).problem.contains("only part"), "truncated matrix list refused");
    Source shortList = s;
    QJsonObject d = display({identity()});
    d["view_transform_matrix_count"] = 2;
    addTransforms(shortList, d);
    u.check(shortList.transformsTruncated, "fewer matrices than the published count counts as truncated");
    u.check(!addTransforms(shortList, QJsonObject{{"view_transform_matrices", QJsonArray{QJsonArray{"1", "0", "0"}}}}).isEmpty(), "a 2-D (3x3) matrix is refused");

    // Bounded repetition: translations never repeat, so the copy count and
    // the triangle limit bound the output.
    Matrix step = identity();
    step[3] = 2;
    Source line = s;
    addTransforms(line, display({identity(), step}));
    o.copies = kMaxCopies;
    const Plan many = plan(line, o);
    u.check(many.problem.isEmpty() && many.d.copies == kMaxCopies + 1 && many.d.triangles == 20 * (kMaxCopies + 1), QString("64 translated copies written (%1)").arg(many.d.triangles));
    Source huge = line;
    huge.facets.clear();
    for (int i = 0; i < 31000; ++i) huge.facets.append({QString::number(i + 1), {"1", "2", "3"}, "1", ""});
    u.check(plan(huge, o).problem.contains("exceed"), "more than 2,000,000 triangles refused before building");
    u.near(determinant(diag(2, 3, 4)), 24.0, 1e-15, "determinant of diag(2,3,4)");
    u.near(determinant(reflection(2)), -1.0, 1e-15, "determinant of a reflection");
}

// SE-FIT Screen 12 (D-EXP-5): viewport preview data comes from the plan itself.
#include "export/stlpreview.h"
UNIT_SUITE(stlExportPreview)
{
    const Source s = source(halfBox());
    Options o; o.selection = Selection::Body; o.body = "1";
    const Plan half = plan(s, o);
    u.check(half.boundarySegments.size() == half.d.boundaryEdges && half.boundarySegments.size() > 0 && half.seamSegments.isEmpty(),
            QString("half box: %1 boundary segments = boundary edges, no seam").arg(half.boundarySegments.size()));
    o.operation = Operation::ReflectX; o.scale = 10;
    const Plan p = plan(s, o);
    int copy1 = 0;
    for (int c : p.triangleCopy) copy1 += c == 1;
    u.check(p.triangleCopy.size() == p.triangles.size() && copy1 == 20, QString("reflect X: copy index per triangle, 20 in the copy (%1)").arg(copy1));
    bool onMirror = p.seamSegments.size() == 4;
    for (const auto &seg : p.seamSegments) onMirror = onMirror && seg[0][0] == 0 && seg[1][0] == 0;
    u.check(onMirror && p.boundarySegments.isEmpty(), QString("reflect X: 4 seam segments on x=0, no boundary (%1)").arg(p.seamSegments.size()));
    PreviewCounts c;
    const auto scene = previewScene(p, o.scale, Theme::tokens(Theme::Scheme::Dark), &c);
    u.check(scene.triangles.size() == 40 && c.original == 20 && c.copies == 20 && scene.pinnedLines.size() == 4 && scene.windowLines.isEmpty()
                && scene.meshLines.size() == 120, "preview scene: 40 triangles by copy, 4 seam lines, wireframe");
    u.near(scene.high[0], 1.0, 1e-12, "preview scene in model units (scale 10 divided out)");
    u.check(previewChip(p, "halfbox") == QString("STL preview / halfbox\n40 triangles"), "chip names source and count");
    Plan bad = p; bad.problem = "x";
    u.check(previewScene(bad, 1, Theme::tokens(Theme::Scheme::Light)).triangles.isEmpty(), "a plan with a problem previews nothing");

    // D-EXP-6: labels so copies, loops and the seam are not colour-only.
    u.check(previewCopyNames(half) == QStringList{"Original"}, "single copy: Original");
    u.check(previewCopyNames(p) == QStringList({"Original", "Reflected copy"}), "reflect X: Original, Reflected copy");
    const auto halfScene = previewScene(half, 1, Theme::tokens(Theme::Scheme::Dark));
    const auto halfLoops = previewLoops(halfScene.windowLines);
    int inLoops = 0;
    for (const auto &l : halfLoops) inLoops += l.size();
    u.check(halfLoops.size() == 1 && inLoops == halfScene.windowLines.size(),
            QString("half box: its open rim is one loop of %1 segments (%2 loops)").arg(inLoops).arg(halfLoops.size()));
    const QVector<std::array<float, 6>> two{{0, 0, 0, 1, 0, 0}, {1, 0, 0, 0, 1, 0}, {0, 1, 0, 0, 0, 0},
                                            {0, 0, 5, 1, 0, 5}, {1, 0, 5, -0.f, 1, 5}, {0, 1, 5, 0, 0, 5}};
    const auto twoLoops = previewLoops(two);
    u.check(twoLoops.size() == 2 && twoLoops[0] == QVector<int>({0, 1, 2}) && twoLoops[1] == QVector<int>({3, 4, 5}),
            "two triangles of segments: two loops in first-appearance order");
    // Orthographic side view: x right, z up, 100 px per model unit.
    const auto project = [](const float *q, QPointF *px) { *px = QPointF(300 + 100 * q[0], 300 - 100 * q[2]); return true; };
    const QRectF area(0, 0, 600, 600), chip(0, 0, 150, 50);
    const auto labels = previewLabels(scene, previewCopyNames(p), project, area, QFontMetricsF(QFont()), {chip});
    QStringList texts;
    bool inside = true, apart = true;
    for (int i = 0; i < labels.size(); ++i) {
        texts << labels[i].text;
        inside = inside && area.contains(labels[i].box) && !labels[i].box.intersects(chip);
        for (int j = 0; j < i; ++j) apart = apart && !labels[i].box.intersects(labels[j].box);
    }
    u.check(texts == QStringList({"Original", "Reflected copy", "Merged seam"}), "reflect X labels: " + texts.join(", "));
    u.check(inside && apart, "labels inside the area, clear of the chip and of each other");
    u.check(labels.size() == 3 && labels[0].box.center().x() > 300 && labels[1].box.center().x() < 300 && labels[0].box.top() > 300,
            "Original is under the x > 0 half, its mirror under x < 0");
    const auto cramped = previewLabels(scene, previewCopyNames(p), project, QRectF(0, 0, 20, 20), QFontMetricsF(QFont()));
    u.check(cramped.isEmpty(), "no label is drawn outside a too-small area");
}
UNIT_SUITE(stlElementWalk)
{
    // An engine with freed slots that fits 3 elements on an offset page and 20 on an ID page.
    const quint64 first = (1ULL << 59) | (2ULL << 60);
    const auto live = [](qint64 n) { return n % 7 != 3; };
    for (const int size : {1, 3, 4, 20, 64, 65, 500}) {
        qint64 total = 0;
        for (int i = 0; i < size; ++i) total += live(i);
        const auto entry = [&](qint64 i) {
            QJsonObject e{{"id", QString::number(first + quint64(i))}};
            if (i >= size) { e["valid"] = false; e["out_of_range"] = true; return e; }
            e["ordinal"] = QString::number(i + 1); e["valid"] = live(i);
            return e;
        };
        ElementWalk walk("facet");
        QStringList read;
        int pages = 0;
        bool advanced = true;
        while (!walk.done() && advanced && pages < 1000) {
            const auto q = walk.query();
            QJsonArray list;
            QJsonObject page{{"total", QString::number(total)}};
            if (q.contains("ids")) {
                const auto ids = q.value("ids").toArray();
                u.check(ids.size() <= 64, "at most 64 IDs in a query");
                for (int k = 0; k < qMin<int>(20, ids.size()); ++k) list.append(entry(qint64(ids[k].toString().toULongLong() - first)));
                page["by_id"] = true; page["more"] = ids.size() > 20; page["next_offset"] = "20";
            } else {
                qint64 i = q.value("offset").toString().toLongLong();
                for (; i < size && list.size() < 3; ++i) if (live(i)) list.append(entry(i));
                page["by_id"] = false; page["more"] = i < size; page["next_offset"] = QString::number(i);
            }
            page["elements"] = list;
            for (const auto &e : list) if (e.toObject().value("valid").toBool()) read << e.toObject().value("ordinal").toString();
            advanced = walk.take(page);
            ++pages;
        }
        QStringList wanted;
        for (int i = 0; i < size; ++i) if (live(i)) wanted << QString::number(i + 1);
        u.check(walk.done() && advanced && read == wanted, QString("%1 slots: every element once, in order").arg(size));
        u.check(pages <= 2 + size / 20, QString("%1 slots take %2 pages").arg(size).arg(pages));
    }
    ElementWalk stuck("vertex");
    u.check(!stuck.take({{"more", true}, {"next_offset", "0"}, {"elements", QJsonArray()}}), "a page that does not advance is refused");
}
