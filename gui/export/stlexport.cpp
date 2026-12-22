#include "export/stlexport.h"
#include "atomicwrite.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>

namespace StlExport {
namespace {
// A reference is {"id":...,"ordinal":"n",...} or {"id":"0","null":true}.
QString refOrdinal(const QJsonValue &ref)
{
    const auto o = ref.toObject();
    if (o.isEmpty() || o.value("null").toBool()) return {};
    return o.value("ordinal").toString();
}
bool parseReal(const QJsonValue &value, double *out)
{
    bool ok = false;
    const double v = value.isString() ? value.toString().toDouble(&ok) : value.toDouble();
    if (!value.isString()) ok = value.isDouble();
    if (!ok || !std::isfinite(v)) return false;
    *out = v;
    return true;
}
Vec3 sub(const Vec3 &a, const Vec3 &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec3 cross(const Vec3 &a, const Vec3 &b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double dot(const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec3 unitNormal(const std::array<Vec3, 3> &t)
{
    const Vec3 n = cross(sub(t[1], t[0]), sub(t[2], t[0]));
    const double len = std::sqrt(dot(n, n));
    if (!(len > 0) || !std::isfinite(len)) return {0, 0, 0};
    return {n[0] / len, n[1] / len, n[2] / len};
}
QString number(double v, int digits)
{
    if (v == 0) v = 0;   // no "-0" in the file
    return QString::number(v, 'e', digits - 1);
}
QJsonArray vec(const Vec3 &v) { return {v[0], v[1], v[2]}; }
const char *selectionWord(Selection s)
{
    return s == Selection::Body ? "body" : s == Selection::FreeFacets ? "free_facets" : "all_facets";
}
// Degenerate when the doubled area is below this fraction of the squared
// bounding-box diagonal of the selection (scale invariant).
constexpr double kDegenerateRelative = 1e-12;
}

QString addVertexPage(Source &source, const QJsonObject &page)
{
    for (const auto &value : page.value("elements").toArray()) {
        const auto e = value.toObject();
        if (e.value("valid") == QJsonValue(false)) continue;
        const QString ordinal = e.value("ordinal").toString();
        const auto coords = e.value("coordinates").toArray();
        if (ordinal.isEmpty()) return "A vertex row has no ordinal";
        if (coords.size() != 3) return QString("Vertex %1 has %2 coordinates; STL needs 3").arg(ordinal).arg(coords.size());
        Vec3 p{};
        for (int i = 0; i < 3; ++i)
            if (!parseReal(coords[i], &p[i])) return QString("Vertex %1 has a non-finite or unreadable coordinate").arg(ordinal);
        source.vertices.insert(ordinal, p);
        source.onConstraint.insert(ordinal, !e.value("constraints").toArray().isEmpty() || e.contains("boundary"));
    }
    return {};
}

QString addFacetPage(Source &source, const QJsonObject &page)
{
    for (const auto &value : page.value("elements").toArray()) {
        const auto e = value.toObject();
        if (e.value("valid") == QJsonValue(false)) continue;
        Facet f;
        f.ordinal = e.value("ordinal").toString();
        if (f.ordinal.isEmpty()) return "A facet row has no ordinal";
        for (const auto &c : e.value("corners").toArray()) {
            const QString v = refOrdinal(c.toObject().value("vertex"));
            if (v.isEmpty()) return QString("Facet %1 has a corner without a vertex").arg(f.ordinal);
            f.vertices.append(v);
        }
        if (f.vertices.size() < 3) return QString("Facet %1 has %2 corners").arg(f.ordinal).arg(f.vertices.size());
        f.front = refOrdinal(e.value("front_body"));
        f.back = refOrdinal(e.value("back_body"));
        for (const auto &b : {f.front, f.back})
            if (!b.isEmpty() && !source.bodies.contains(b)) source.bodies.append(b);
        source.facets.append(f);
    }
    std::sort(source.bodies.begin(), source.bodies.end(), [](const QString &a, const QString &b) {
        return a.toLongLong() < b.toLongLong();
    });
    return {};
}

QString unsupported(const Source &source)
{
    const QString rep = source.representation.toLower();
    if (rep.contains("string")) return "String models have no surface to export as STL";
    if (rep.contains("simplex")) return "Simplex models are not exported as STL";
    if (source.spaceDimension != 3) return QString("STL needs 3-D space; this model is %1-D").arg(source.spaceDimension);
    if (source.torus) return "Torus models need periodic copies; STL export of the fundamental cell is not supported";
    if (source.symmetry) return "Symmetry-group models need transform copies; STL export of the quotient is not supported";
    return {};
}

Plan plan(const Source &source, const Options &options)
{
    Plan out;
    if (const QString why = unsupported(source); !why.isEmpty()) { out.problem = why; return out; }
    if (!(options.scale > 0) || !std::isfinite(options.scale)) { out.problem = "Scale must be a positive finite number"; return out; }
    if (options.digits < 6 || options.digits > 17) { out.problem = "Precision must be 6 to 17 significant digits"; return out; }
    if (options.selection == Selection::Body && !source.bodies.contains(options.body)) {
        out.problem = options.body.isEmpty() ? "Choose a body" : QString("Body %1 has no facets").arg(options.body);
        return out;
    }
    if (source.modelType.toLower().contains("quadratic") || source.modelType.toLower().contains("lagrange"))
        out.notes << "Curved (" + source.modelType + ") facets are written as their flat corner triangles; edge midpoints and interior nodes are omitted";

    // Select facets and their written orientation.
    struct Pick { const Facet *f; bool reverse; };
    QVector<Pick> picks;
    for (const auto &f : source.facets) {
        switch (options.selection) {
        case Selection::AllFacets: picks.append({&f, false}); break;
        case Selection::FreeFacets: if (f.front.isEmpty() && f.back.isEmpty()) picks.append({&f, false}); break;
        case Selection::Body:
            if (f.front == options.body && f.back == options.body) { out.notes << "Facet " + f.ordinal + " has the body on both sides and was skipped"; break; }
            if (f.front == options.body) picks.append({&f, false});
            else if (f.back == options.body) picks.append({&f, true});
            break;
        }
    }
    out.d.sourceFacets = picks.size();
    if (picks.isEmpty()) { out.problem = options.selection == Selection::FreeFacets ? "There are no free facets" : "Nothing is selected"; return out; }

    // Triangles with vertex identities (fan triangulation for polygons).
    QHash<QString, int> index;
    QVector<Vec3> points;
    auto vertexIndex = [&](const QString &ordinal, bool *ok) {
        if (auto it = index.constFind(ordinal); it != index.constEnd()) return *it;
        const auto p = source.vertices.constFind(ordinal);
        if (p == source.vertices.constEnd()) { *ok = false; return -1; }
        const Vec3 &c = *p;
        points.append({c[0] * options.scale, c[1] * options.scale, c[2] * options.scale});
        index.insert(ordinal, points.size() - 1);
        return int(points.size() - 1);
    };
    QVector<std::array<int, 3>> tris;
    for (const auto &pick : picks) {
        QVector<int> ring;
        bool ok = true;
        for (const auto &v : pick.f->vertices) ring.append(vertexIndex(v, &ok));
        if (!ok) { out.problem = "Facet " + pick.f->ordinal + " refers to a vertex that was not read"; return out; }
        if (pick.reverse) std::reverse(ring.begin(), ring.end());
        if (ring.size() > 3) ++out.d.fanned;
        if (pick.reverse) ++out.d.reversed;
        for (int i = 1; i + 1 < ring.size(); ++i) tris.append({ring[0], ring[i], ring[i + 1]});
    }
    Vec3 lo{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    Vec3 hi{-lo[0], -lo[1], -lo[2]};
    for (const auto &t : tris)
        for (int k : t)
            for (int i = 0; i < 3; ++i) { lo[i] = std::min(lo[i], points[k][i]); hi[i] = std::max(hi[i], points[k][i]); }
    const Vec3 span = sub(hi, lo);
    const double floor = kDegenerateRelative * dot(span, span);

    // Edge use, keyed by the unordered vertex pair; direction counts winding.
    struct Use { int forward = 0, backward = 0; };
    QHash<quint64, Use> edges;
    auto key = [](int a, int b) { return (quint64(quint32(std::min(a, b))) << 32) | quint32(std::max(a, b)); };
    for (const auto &t : tris) {
        std::array<Vec3, 3> p{points[t[0]], points[t[1]], points[t[2]]};
        const Vec3 n = cross(sub(p[1], p[0]), sub(p[2], p[0]));
        if (!(std::sqrt(dot(n, n)) > floor) || t[0] == t[1] || t[1] == t[2] || t[0] == t[2]) { ++out.d.degenerate; continue; }
        out.triangles.append(p);
        out.d.signedVolume += dot(p[0], cross(p[1], p[2])) / 6.0;
        for (int i = 0; i < 3; ++i) {
            const int a = t[i], b = t[(i + 1) % 3];
            Use &u = edges[key(a, b)];
            (a < b ? u.forward : u.backward) += 1;
        }
    }
    out.d.triangles = out.triangles.size();
    if (out.d.triangles == 0) { out.problem = "Every selected facet is degenerate"; return out; }
    out.d.lo = lo;
    out.d.hi = hi;

    // Boundary loops: connected components of the boundary edge graph.
    QVector<int> parent(points.size());
    std::iota(parent.begin(), parent.end(), 0);
    std::function<int(int)> find = [&](int x) { while (parent[x] != x) x = parent[x] = parent[parent[x]]; return x; };
    QSet<int> boundaryVertices;
    QHash<int, QString> ordinalOf;
    for (auto it = index.constBegin(); it != index.constEnd(); ++it) ordinalOf.insert(it.value(), it.key());
    for (auto it = edges.constBegin(); it != edges.constEnd(); ++it) {
        const int uses = it->forward + it->backward;
        if (uses > 2) ++out.d.nonManifoldEdges;
        if (uses == 2 && (it->forward == 2 || it->backward == 2)) ++out.d.inconsistentEdges;
        if (uses == 1) {
            ++out.d.boundaryEdges;
            const int a = int(it.key() >> 32), b = int(it.key() & 0xffffffffu);
            if (source.onConstraint.value(ordinalOf.value(a)) && source.onConstraint.value(ordinalOf.value(b))) ++out.d.wallEdges;
            boundaryVertices.insert(a);
            boundaryVertices.insert(b);
            parent[find(a)] = find(b);
        }
    }
    QSet<int> roots;
    for (int v : boundaryVertices) roots.insert(find(v));
    out.d.openLoops = roots.size();
    if (out.d.degenerate) out.notes << QString("%1 degenerate triangle(s) omitted").arg(out.d.degenerate);
    if (out.d.fanned) out.notes << QString("%1 polygon facet(s) fan-triangulated").arg(out.d.fanned);
    if (out.d.inconsistentEdges) out.notes << QString("%1 edge(s) have inconsistent winding").arg(out.d.inconsistentEdges);
    if (out.d.nonManifoldEdges) out.notes << QString("%1 non-manifold edge(s)").arg(out.d.nonManifoldEdges);
    return out;
}

QByteArray ascii(const Plan &plan, const Options &options, const QString &solidName)
{
    QString name = solidName;
    name.replace(QRegularExpression("\\s+"), "_");
    if (name.isEmpty()) name = "evolver";
    QByteArray out;
    out.reserve(plan.triangles.size() * (7 * 3 * (options.digits + 8) + 120));
    out += "solid " + name.toUtf8() + '\n';
    const int d = options.digits;
    for (const auto &t : plan.triangles) {
        const Vec3 n = unitNormal(t);
        out += "  facet normal " + number(n[0], d).toLatin1() + ' ' + number(n[1], d).toLatin1() + ' ' + number(n[2], d).toLatin1() + "\n    outer loop\n";
        for (const auto &p : t)
            out += "      vertex " + number(p[0], d).toLatin1() + ' ' + number(p[1], d).toLatin1() + ' ' + number(p[2], d).toLatin1() + '\n';
        out += "    endloop\n  endfacet\n";
    }
    out += "endsolid " + name.toUtf8() + '\n';
    return out;
}

QByteArray binary(const Plan &plan, const QString &header)
{
    QByteArray out(80, ' ');
    QByteArray h = ("Surface Evolver STL " + header).toLatin1().left(80);
    std::copy(h.begin(), h.end(), out.begin());   // never begins with "solid"
    auto put32 = [&out](quint32 v) { char b[4]; qToLittleEndian(v, b); out.append(b, 4); };
    auto putf = [&](double v) { float f = float(v); quint32 bits; std::memcpy(&bits, &f, 4); put32(bits); };
    put32(quint32(plan.triangles.size()));
    for (const auto &t : plan.triangles) {
        const Vec3 n = unitNormal(t);
        for (double c : n) putf(c);
        for (const auto &p : t) for (double c : p) putf(c);
        out.append(2, '\0');
    }
    return out;
}

QJsonObject sidecar(const Source &source, const Options &options, const Plan &plan)
{
    const auto &d = plan.d;
    QJsonObject identity{{"kind", source.kind}, {"label", source.label}};
    if (source.kind == "retained") identity["sha256"] = QString::fromLatin1(source.sha256.toHex());
    else { identity["generation"] = QString::number(source.generation); identity["revision"] = QString::number(source.revision); }
    return {
        {"format", "evolver-stl-export"}, {"format_version", 1},
        {"source", identity},
        {"model", QJsonObject{{"representation", source.representation}, {"model_type", source.modelType}, {"space_dimension", source.spaceDimension}}},
        {"selection", QJsonObject{{"kind", selectionWord(options.selection)}, {"body", options.body}}},
        {"scale", options.scale}, {"unit", options.unit},
        {"encoding", options.binary ? "binary float32" : "ascii"},
        {"significant_digits", options.binary ? 7 : options.digits},
        {"orientation", "Right-hand rule normals. Body selections point out of the body (back_body facets reversed); facet and free-facet selections keep engine facet orientation."},
        {"degenerate_rule", QString("doubled area <= %1 x squared bounding-box diagonal, omitted").arg(kDegenerateRelative)},
        {"diagnostics", QJsonObject{
            {"source_facets", d.sourceFacets}, {"triangles", d.triangles}, {"reversed", d.reversed},
            {"degenerate_omitted", d.degenerate}, {"fan_triangulated", d.fanned},
            {"boundary_edges", d.boundaryEdges}, {"open_loops", d.openLoops}, {"wall_edges", d.wallEdges},
            {"nonmanifold_edges", d.nonManifoldEdges}, {"inconsistent_edges", d.inconsistentEdges},
            {"closed", d.closed()}, {"signed_volume", d.closed() ? QJsonValue(d.signedVolume) : QJsonValue()},
            {"bounds_min", vec(d.lo)}, {"bounds_max", vec(d.hi)}}},
        {"notes", QJsonArray::fromStringList(source.notes + plan.notes)}};
}

QString staleReason(const Source &source, const Identity &now)
{
    if (!now.available) return "The source is no longer available; reread it before saving";
    if (source.kind == "retained") {
        if (now.sha256 != source.sha256) return "The retained mesh file changed after it was read; reread it before saving";
        return {};
    }
    if (now.generation != source.generation) return "The engine was restarted or a different model was loaded; reread before saving";
    if (now.revision != source.revision) return "The surface changed after the preview; reread before saving";
    return {};
}

bool save(const QString &path, const Source &source, const Options &options, const Plan &plan,
          bool acknowledgedOpen, const Identity &now, QString *problem, const Writer &writer)
{
    if (!plan.problem.isEmpty()) { *problem = plan.problem; return false; }
    if (const QString why = staleReason(source, now); !why.isEmpty()) { *problem = why; return false; }
    if (plan.needsAcknowledgement() && !acknowledgedOpen) { *problem = "The surface is open; acknowledge the open film before saving"; return false; }
    const QByteArray stl = options.binary ? binary(plan, source.label) : ascii(plan, options, source.label);
    const QByteArray json = QJsonDocument(sidecar(source, options, plan)).toJson(QJsonDocument::Indented);
    auto write = [&writer](QSaveFile &file, const QByteArray &bytes) { return writer ? writer(file, bytes) : file.write(bytes); };
    if (!AtomicWrite::replace(path, stl, problem, write)) return false;
    if (!AtomicWrite::replace(path + ".json", json, problem, write)) {
        *problem = "The STL was written but its assumptions sidecar was not: " + *problem;
        return false;
    }
    return true;
}

}
