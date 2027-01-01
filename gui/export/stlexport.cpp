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
#include <unordered_map>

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
// Copy vertices from different copies closer than this fraction of the
// bounding-box diagonal are welded (Seam::Merge).
constexpr double kWeldRelative = 1e-9;
constexpr double kMatrixTolerance = 1e-12;
Matrix multiply(const Matrix &a, const Matrix &b)
{
    Matrix r{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            double s = 0;
            for (int k = 0; k < 4; ++k) s += a[i * 4 + k] * b[k * 4 + j];
            r[i * 4 + j] = s;
        }
    return r;
}
Vec3 transformPoint(const Matrix &m, const Vec3 &p)
{
    double h[4];
    for (int i = 0; i < 4; ++i) h[i] = m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2] + m[i * 4 + 3];
    return {h[0] / h[3], h[1] / h[3], h[2] / h[3]};
}
QJsonArray matrixJson(const Matrix &m) { QJsonArray a; for (double v : m) a.append(v); return a; }
}

const char *operationWord(Operation op)
{
    switch (op) {
    case Operation::None: return "none";
    case Operation::ReflectX: return "reflect_x";
    case Operation::ReflectY: return "reflect_y";
    case Operation::ReflectZ: return "reflect_z";
    case Operation::ViewTransform: return "view_transform";
    case Operation::AllViewTransforms: return "all_view_transforms";
    }
    return "none";
}

Matrix identity()
{
    Matrix m{};
    m[0] = m[5] = m[10] = m[15] = 1;
    return m;
}

Matrix reflection(int axis)
{
    Matrix m = identity();
    m[axis * 5] = -1;
    return m;
}

double determinant(const Matrix &m)
{
    // Laplace expansion of the 4x4 by 2x2 minors of the first two rows.
    const double s0 = m[0] * m[5] - m[4] * m[1], s1 = m[0] * m[6] - m[4] * m[2], s2 = m[0] * m[7] - m[4] * m[3];
    const double s3 = m[1] * m[6] - m[5] * m[2], s4 = m[1] * m[7] - m[5] * m[3], s5 = m[2] * m[7] - m[6] * m[3];
    const double c5 = m[10] * m[15] - m[14] * m[11], c4 = m[9] * m[15] - m[13] * m[11], c3 = m[9] * m[14] - m[13] * m[10];
    const double c2 = m[8] * m[15] - m[12] * m[11], c1 = m[8] * m[14] - m[12] * m[10], c0 = m[8] * m[13] - m[12] * m[9];
    return s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
}

QString matrixProblem(const Matrix &m)
{
    for (double v : m)
        if (!std::isfinite(v)) return "The transform has a non-finite entry";
    if (m[12] != 0 || m[13] != 0 || m[14] != 0 || m[15] == 0)
        return "The transform is not affine (its last row must be 0 0 0 w with w nonzero)";
    if (!(std::fabs(determinant(m)) > kMatrixTolerance)) return "The transform is singular";
    return {};
}

bool sameMatrix(const Matrix &a, const Matrix &b)
{
    for (int i = 0; i < 16; ++i) {
        const double x = a[i] / a[15], y = b[i] / b[15];
        if (std::fabs(x - y) > kMatrixTolerance * std::max(1.0, std::max(std::fabs(x), std::fabs(y)))) return false;
    }
    return true;
}

QString addTransforms(Source &source, const QJsonObject &display)
{
    source.transforms.clear();
    source.transformCount = display.value("view_transform_matrix_count").toVariant().toInt();
    source.transformsTruncated = display.value("view_transform_matrices_truncated").toBool();
    for (const auto &row : display.value("view_transform_matrices").toArray()) {
        const auto a = row.toArray();
        if (a.size() != 16) return QString("View transform %1 has %2 entries; STL export needs 4x4 (3-D) matrices").arg(source.transforms.size()).arg(a.size());
        Matrix m{};
        for (int i = 0; i < 16; ++i)
            if (!parseReal(a[i], &m[i])) return QString("View transform %1 has an unreadable entry").arg(source.transforms.size());
        source.transforms.append(m);
    }
    if (source.transforms.size() < source.transformCount) source.transformsTruncated = true;
    return {};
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
        f.noTransform = e.value("no_transform").toBool();
        for (const auto &b : {f.front, f.back})
            if (!b.isEmpty() && !source.bodies.contains(b)) source.bodies.append(b);
        source.facets.append(f);
    }
    std::sort(source.bodies.begin(), source.bodies.end(), [](const QString &a, const QString &b) {
        return a.toLongLong() < b.toLongLong();
    });
    return {};
}

QJsonObject ElementWalk::query() const
{
    constexpr int idsPerQuery = 64, offsetLimit = 200;   // the engine's own limits
    if (!base) return {{"type", kind}, {"offset", QString::number(next)}, {"limit", QString::number(offsetLimit)}};
    QJsonArray ids;
    for (int k = 0; k < idsPerQuery; ++k) ids.append(QString::number(base + quint64(next + k)));
    return {{"type", kind}, {"ids", ids}};
}

bool ElementWalk::take(const QJsonObject &page)
{
    const auto elements = page.value("elements").toArray();
    bool pastEnd = false, ok = false;
    for (const auto &value : elements) {
        const auto e = value.toObject();
        pastEnd |= e.value("out_of_range").toBool();
        found += e.value("valid").toBool();
    }
    const bool more = page.value("more").toBool();
    const qint64 index = page.value("next_offset").toString().toLongLong(&ok);
    const qint64 before = next;
    if (page.value("by_id").toBool()) {
        next += elements.size();
        finished = pastEnd || found >= page.value("total").toString().toLongLong();
        return next > before;
    }
    finished = !more;
    if (finished) return true;
    if (!ok || index <= before) return false;
    next = index;
    // A packed ID is the type, a valid bit and the index, so the others follow from one.
    const auto last = elements.isEmpty() ? QJsonObject() : elements.last().toObject();
    bool idOk = false, ordinalOk = false;
    const quint64 id = last.value("id").toString().toULongLong(&idOk);
    const quint64 ordinal = last.value("ordinal").toString().toULongLong(&ordinalOk);
    if (idOk && ordinalOk && ordinal >= 1 && id >= ordinal) base = id - (ordinal - 1);
    return true;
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

    // Copies (D-EXP-4): each has a matrix, the facets it carries, and whether
    // its determinant reverses the winding (graphgen.c view_transform_det).
    enum class Carry { All, Transformable, Fixed };
    struct Copy { Matrix m; Carry carry; bool reverse; };
    QVector<Copy> copies;
    const bool viewOp = options.operation == Operation::ViewTransform || options.operation == Operation::AllViewTransforms;
    if (options.operation != Operation::None && (options.copies < 1 || options.copies > kMaxCopies)) {
        out.problem = QString("Copies must be 1 to %1").arg(kMaxCopies);
        return out;
    }
    if (viewOp && source.transforms.isEmpty()) { out.problem = "This model has no view transforms, or the engine does not publish them"; return out; }
    if (viewOp && source.transformsTruncated) { out.problem = "The engine published only part of the view transform list; it is too large to export"; return out; }
    auto addCopy = [&](const Matrix &m, Carry carry, const QString &what) {
        if (const QString why = matrixProblem(m); !why.isEmpty()) { out.problem = what + ": " + why; return; }
        if (carry != Carry::Fixed)
            for (const auto &c : copies)
                if (c.carry != Carry::Fixed && sameMatrix(c.m, m)) { ++out.d.skippedCopies; return; }
        copies.append({m, carry, determinant(m) < 0});
    };
    switch (options.operation) {
    case Operation::None: addCopy(identity(), Carry::All, "Original"); break;
    case Operation::ReflectX: case Operation::ReflectY: case Operation::ReflectZ: {
        const Matrix r = reflection(int(options.operation) - int(Operation::ReflectX));
        Matrix m = identity();
        addCopy(m, Carry::All, "Original");
        for (int j = 1; j <= options.copies && out.problem.isEmpty(); ++j) { m = multiply(r, m); addCopy(m, Carry::All, QString("Copy %1").arg(j)); }
        break;
    }
    case Operation::ViewTransform: {
        if (options.transformIndex < 0 || options.transformIndex >= source.transforms.size()) {
            out.problem = QString("View transform %1 does not exist (the model has %2)").arg(options.transformIndex).arg(source.transforms.size());
            return out;
        }
        const Matrix t = source.transforms[options.transformIndex];
        Matrix m = identity();
        addCopy(m, Carry::All, "Original");
        for (int j = 1; j <= options.copies && out.problem.isEmpty(); ++j) {
            m = multiply(t, m);
            addCopy(m, Carry::Transformable, QString("View transform %1 applied %2 time(s)").arg(options.transformIndex).arg(j));
        }
        break;
    }
    case Operation::AllViewTransforms:
        for (int i = 0; i < source.transforms.size() && out.problem.isEmpty(); ++i)
            addCopy(source.transforms[i], Carry::Transformable, QString("View transform %1").arg(i));
        if (std::any_of(picks.begin(), picks.end(), [](const Pick &p) { return p.f->noTransform; }))
            addCopy(identity(), Carry::Fixed, "Original");
        break;
    }
    if (!out.problem.isEmpty()) return out;
    auto carries = [](const Copy &c, const Facet &f) {
        return c.carry == Carry::All || (c.carry == Carry::Transformable) != f.noTransform;
    };
    qint64 expected = 0;
    for (const auto &c : copies)
        for (const auto &pick : picks)
            if (carries(c, *pick.f)) expected += pick.f->vertices.size() - 2;
    if (expected > kMaxTriangles) {
        out.problem = QString("%1 triangles exceed the export limit of %2; use fewer copies").arg(expected).arg(kMaxTriangles);
        return out;
    }

    // Triangles with vertex identities (copy, engine ordinal); fan
    // triangulation for polygons.
    QVector<QHash<QString, int>> index(copies.size());
    QVector<Vec3> points;
    QVector<int> pointCopy;
    QVector<bool> pointConstraint;
    auto vertexIndex = [&](int c, const QString &ordinal, bool *ok) {
        if (auto it = index[c].constFind(ordinal); it != index[c].constEnd()) return *it;
        const auto p = source.vertices.constFind(ordinal);
        if (p == source.vertices.constEnd()) { *ok = false; return -1; }
        const Vec3 q = c == 0 && copies[c].carry == Carry::All ? *p : transformPoint(copies[c].m, *p);
        points.append({q[0] * options.scale, q[1] * options.scale, q[2] * options.scale});
        pointCopy.append(c);
        pointConstraint.append(source.onConstraint.value(ordinal));
        index[c].insert(ordinal, points.size() - 1);
        return int(points.size() - 1);
    };
    QVector<std::array<int, 3>> tris;
    QVector<int> triCopy;
    for (int c = 0; c < copies.size(); ++c)
        for (const auto &pick : picks) {
            if (!carries(copies[c], *pick.f)) continue;
            QVector<int> ring;
            bool ok = true;
            for (const auto &v : pick.f->vertices) ring.append(vertexIndex(c, v, &ok));
            if (!ok) { out.problem = "Facet " + pick.f->ordinal + " refers to a vertex that was not read"; return out; }
            const bool reverse = pick.reverse != copies[c].reverse;
            if (reverse) std::reverse(ring.begin(), ring.end());
            if (ring.size() > 3) ++out.d.fanned;
            if (reverse) ++out.d.reversed;
            for (int i = 1; i + 1 < ring.size(); ++i) { tris.append({ring[0], ring[i], ring[i + 1]}); triCopy.append(c); }
        }
    Vec3 lo{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    Vec3 hi{-lo[0], -lo[1], -lo[2]};
    for (const auto &t : tris)
        for (int k : t)
            for (int i = 0; i < 3; ++i) { lo[i] = std::min(lo[i], points[k][i]); hi[i] = std::max(hi[i], points[k][i]); }
    const Vec3 span = sub(hi, lo);
    const double floor = kDegenerateRelative * dot(span, span);

    // Seam weld (Seam::Merge): a vertex of a later copy within the tolerance
    // of an earlier copy's vertex takes that vertex's identity and coordinates.
    QVector<int> rep(points.size());
    std::iota(rep.begin(), rep.end(), 0);
    const double diagonal = std::sqrt(dot(span, span));
    const bool merge = options.seam == Seam::Merge && copies.size() > 1;
    if (merge && diagonal > 0) {
        const double tol = kWeldRelative * diagonal;
        out.d.weldTolerance = tol;
        using Cell = std::array<qint64, 3>;
        struct CellHash { size_t operator()(const Cell &k) const { return size_t(qHashMulti(0, k[0], k[1], k[2])); } };
        std::unordered_map<Cell, QVector<int>, CellHash> grid;
        for (int i = 0; i < points.size(); ++i) {
            const Cell cell{qint64(std::floor(points[i][0] / tol)), qint64(std::floor(points[i][1] / tol)), qint64(std::floor(points[i][2] / tol))};
            int found = -1;
            for (int dx = -1; dx <= 1 && found < 0; ++dx)
                for (int dy = -1; dy <= 1 && found < 0; ++dy)
                    for (int dz = -1; dz <= 1 && found < 0; ++dz) {
                        const auto it = grid.find({cell[0] + dx, cell[1] + dy, cell[2] + dz});
                        if (it == grid.end()) continue;
                        for (int j : it->second) {
                            const Vec3 e = sub(points[i], points[j]);
                            if (pointCopy[j] != pointCopy[i] && std::sqrt(dot(e, e)) <= tol) { found = j; break; }
                        }
                    }
            if (found >= 0) {
                rep[i] = found;
                points[i] = points[found];
                pointConstraint[found] = pointConstraint[found] || pointConstraint[i];
                ++out.d.weldedVertices;
            } else {
                grid[cell].append(i);
            }
        }
        for (auto &t : tris) for (int &k : t) k = rep[k];
    }

    // Degenerate triangles, then coincident faces from different copies.
    QVector<std::array<int, 3>> kept;
    QVector<int> keptCopy;
    for (int n = 0; n < tris.size(); ++n) {
        const auto &t = tris[n];
        const Vec3 nrm = cross(sub(points[t[1]], points[t[0]]), sub(points[t[2]], points[t[0]]));
        if (!(std::sqrt(dot(nrm, nrm)) > floor) || t[0] == t[1] || t[1] == t[2] || t[0] == t[2]) { ++out.d.degenerate; continue; }
        kept.append(t);
        keptCopy.append(triCopy[n]);
    }
    out.d.trianglesBeforeSeam = kept.size();
    QVector<int> perCopy(copies.size(), 0);
    for (int c : keptCopy) ++perCopy[c];
    out.d.trianglesPerCopy = std::all_of(perCopy.begin(), perCopy.end(), [&](int n) { return n == perCopy.first(); }) ? perCopy.first() : -1;
    QVector<bool> removed(kept.size(), false);
    if (merge) {
        using Key = std::array<int, 3>;
        struct KeyHash { size_t operator()(const Key &k) const { return size_t(qHashMulti(0, k[0], k[1], k[2])); } };
        std::unordered_map<Key, QVector<int>, KeyHash> faces;
        for (int n = 0; n < kept.size(); ++n) {
            Key k = kept[n];
            std::sort(k.begin(), k.end());
            faces[k].append(n);
        }
        // Positive when the written order is a rotation of the sorted order.
        auto positive = [&](int n) {
            const auto &t = kept[n];
            const int m = int(std::min_element(t.begin(), t.end()) - t.begin());
            return t[(m + 1) % 3] < t[(m + 2) % 3];
        };
        for (const auto &[key, group] : faces) {
            if (group.size() < 2) continue;
            // Opposite orientations from different copies: an interior wall, both removed.
            for (int a : group)
                for (int b : group)
                    if (!removed[a] && !removed[b] && keptCopy[a] != keptCopy[b] && positive(a) != positive(b)) {
                        removed[a] = removed[b] = true;
                        out.d.seamFacesRemoved += 2;
                    }
            // Same orientation from different copies: keep the first.
            int first = -1;
            for (int a : group) {
                if (removed[a]) continue;
                if (first < 0) first = a;
                else if (keptCopy[a] != keptCopy[first]) { removed[a] = true; ++out.d.seamFacesRemoved; }
            }
        }
    }

    // Edge use, keyed by the unordered vertex pair; direction counts winding.
    struct Use { int forward = 0, backward = 0; int copy = -1; bool seam = false; };
    QHash<quint64, Use> edges;
    auto key = [](int a, int b) { return (quint64(quint32(std::min(a, b))) << 32) | quint32(std::max(a, b)); };
    for (int n = 0; n < kept.size(); ++n) {
        if (removed[n]) continue;
        const auto &t = kept[n];
        std::array<Vec3, 3> p{points[t[0]], points[t[1]], points[t[2]]};
        out.triangles.append(p);
        out.triangleCopy.append(keptCopy[n]);
        out.d.signedVolume += dot(p[0], cross(p[1], p[2])) / 6.0;
        for (int i = 0; i < 3; ++i) {
            const int a = t[i], b = t[(i + 1) % 3];
            Use &u = edges[key(a, b)];
            (a < b ? u.forward : u.backward) += 1;
            if (u.copy >= 0 && u.copy != keptCopy[n]) u.seam = true;
            u.copy = keptCopy[n];
        }
    }
    out.d.triangles = out.triangles.size();
    out.d.copies = copies.size();
    for (const auto &c : copies) {
        out.copyMatrices.append(c.m);
        if (c.reverse) ++out.d.reflectedCopies;
    }
    if (out.d.triangles == 0) {
        out.problem = out.d.seamFacesRemoved ? "Every face is an interior seam wall between copies" : "Every selected facet is degenerate";
        return out;
    }
    out.d.lo = lo;
    out.d.hi = hi;

    // Boundary loops: connected components of the boundary edge graph.
    QVector<int> parent(points.size());
    std::iota(parent.begin(), parent.end(), 0);
    std::function<int(int)> find = [&](int x) { while (parent[x] != x) x = parent[x] = parent[parent[x]]; return x; };
    QSet<int> boundaryVertices;
    for (auto it = edges.constBegin(); it != edges.constEnd(); ++it) {
        const int uses = it->forward + it->backward;
        if (uses > 2) ++out.d.nonManifoldEdges;
        if (uses == 2 && (it->forward == 2 || it->backward == 2)) ++out.d.inconsistentEdges;
        const int a = int(it.key() >> 32), b = int(it.key() & 0xffffffffu);
        if (it->seam) out.seamSegments.append({points[a], points[b]});
        if (uses == 1) {
            ++out.d.boundaryEdges;
            out.boundarySegments.append({points[a], points[b]});
            if (pointConstraint[a] && pointConstraint[b]) ++out.d.wallEdges;
            boundaryVertices.insert(a);
            boundaryVertices.insert(b);
            parent[find(a)] = find(b);
        }
    }
    QSet<int> roots;
    for (int v : boundaryVertices) roots.insert(find(v));
    out.d.openLoops = roots.size();
    if (out.d.skippedCopies) out.notes << QString("%1 copy(ies) repeat an earlier copy's transform and were skipped").arg(out.d.skippedCopies);
    if (out.d.reflectedCopies) out.notes << QString("%1 copy(ies) have a negative determinant; their winding was reversed so normals stay outward").arg(out.d.reflectedCopies);
    if (out.d.weldedVertices) out.notes << QString("%1 seam vertex(es) welded within %2").arg(out.d.weldedVertices).arg(out.d.weldTolerance, 0, 'g', 3);
    if (out.d.seamFacesRemoved) out.notes << QString("%1 coincident seam face(s) removed").arg(out.d.seamFacesRemoved);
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
    // SE-FIT E2 (D-EXP-4): what was copied and how the seams were treated.
    QJsonArray matrices, determinants;
    for (const auto &m : plan.copyMatrices) { matrices.append(matrixJson(m)); determinants.append(determinant(m)); }
    QJsonObject transformJson{
        {"operation", operationWord(options.operation)},
        {"view_transform_index", options.operation == Operation::ViewTransform ? QJsonValue(options.transformIndex) : QJsonValue()},
        {"copies_requested", options.operation == Operation::None ? 0 : options.copies},
        {"copies_written", d.copies}, {"copies_skipped", d.skippedCopies}, {"reflected_copies", d.reflectedCopies},
        {"matrix_convention", "row-major 4x4 homogeneous, applied to (x, y, z, 1) in model units before scaling, normalised by the last component; a negative determinant reverses the winding"},
        {"matrices", matrices}, {"determinants", determinants},
        {"seam", options.seam == Seam::Merge ? "merge" : "keep"},
        {"weld_rule", QString("vertices of different copies within %1 x bounding-box diagonal welded onto the earlier copy; coincident faces from different copies: same orientation keeps one, opposite orientation removes both").arg(kWeldRelative)},
        {"weld_tolerance", d.weldTolerance}, {"welded_vertices", d.weldedVertices},
        {"seam_faces_removed", d.seamFacesRemoved}, {"triangles_before_seam", d.trianglesBeforeSeam},
        {"triangles_per_copy", d.trianglesPerCopy}};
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
        {"transform", transformJson},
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
    // FIX-453: both or neither, so a new STL never stands beside an earlier sidecar.
    return AtomicWrite::replaceTogether({{path, stl}, {path + ".json", json}}, true, problem, write);
}

}
