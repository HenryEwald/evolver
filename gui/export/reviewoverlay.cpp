// SE-FIT E5 (D-EXP-8): see reviewoverlay.h for the declared conventions.
#include "reviewoverlay.h"
#include "../fluid/designscene.h"
#include <QPair>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace ReviewOverlay {
namespace {

using Edge = QPair<QString, QString>;

Vec3 sub(const Vec3 &a, const Vec3 &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec3 cross(const Vec3 &a, const Vec3 &b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double dot(const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
double norm(const Vec3 &a) { return std::sqrt(dot(a, a)); }

bool sameCoordinate(double a, double b) { return std::abs(a - b) <= 1e-12 * (1.0 + std::abs(a) + std::abs(b)); }

// Fan triangles of a vertex list, in its own orientation.
QVector<std::array<QString, 3>> fan(const QStringList &v, bool reversed = false)
{
    QVector<std::array<QString, 3>> out;
    for (int i = 1; i + 1 < v.size(); ++i) {
        if (reversed) out.append({v[0], v[i + 1], v[i]});
        else out.append({v[0], v[i], v[i + 1]});
    }
    return out;
}

QByteArray coordinateKey(const Vec3 &p)
{
    QByteArray k(int(sizeof(double) * 3), Qt::Uninitialized);
    std::memcpy(k.data(), p.data(), sizeof(double) * 3);
    return k;
}

bool parseNumber(const QByteArray &word, double *out)
{
    bool ok = false;
    *out = word.toDouble(&ok);
    return ok && std::isfinite(*out);
}

}

QString overlayCommand(const QString &path)
{
    QString p = path;
    p.replace('\\', '/');
    return QString("{ foreach vertex vv do printf \"v %d %.17g %.17g %.17g %.17g %.17g %.17g %.17g\\n\", vv.id, "
                   "vv.mean_curvature, vv.vertexnormal[1], vv.vertexnormal[2], vv.vertexnormal[3], vv.x, vv.y, vv.z; "
                   "foreach body bb do printf \"b %d %.17g %.17g\\n\", bb.id, bb.volume, bb.density } >>> \"%1\"")
        .arg(p);
}

QString parseFrameRead(const QByteArray &text, FrameRead *out)
{
    *out = FrameRead{};
    int line = 0;
    for (const QByteArray &raw : text.split('\n')) {
        ++line;
        const QByteArray l = raw.trimmed();
        if (l.isEmpty()) continue;
        const QList<QByteArray> w = l.simplified().split(' ');
        if (w[0] == "v" && w.size() == 9) {
            VertexRead v;
            double n[7];
            for (int i = 0; i < 7; ++i)
                if (!parseNumber(w[i + 2], &n[i])) return QString("Line %1: vertex %2 has an unreadable or non-finite value").arg(line).arg(QString(w[1]));
            v.h = n[0];
            v.normal = {n[1], n[2], n[3]};
            v.x = {n[4], n[5], n[6]};
            out->vertices.insert(QString(w[1]), v);
        } else if (w[0] == "b" && w.size() == 4) {
            BodyRead b;
            b.body = QString(w[1]);
            if (!parseNumber(w[2], &b.volume) || !parseNumber(w[3], &b.density))
                return QString("Line %1: body %2 has an unreadable value").arg(line).arg(b.body);
            out->bodies.append(b);
        } else {
            return QString("Line %1 is not a vertex or body record").arg(line);
        }
    }
    if (out->vertices.isEmpty()) return "The reader wrote no vertex records";
    return {};
}

Curvature curvature(const StlExport::Source &source, const FrameRead &read)
{
    Curvature c;
    const QString model = source.modelType.toLower();
    if (model.contains("quadratic") || model.contains("lagrange")) {
        c.problem = "Unsupported: mean curvature is shown for linear soap-film frames only (this frame is " + source.modelType + ")";
        return c;
    }
    if (source.representation.toLower() != "soapfilm") {
        c.problem = "Unsupported: mean curvature needs a soap-film (2-D surface) frame";
        return c;
    }
    QHash<Edge, int> directed;
    QHash<QString, Vec3> meshNormal;
    for (const auto &f : source.facets)
        for (const auto &t : fan(f.vertices)) {
            if (!source.vertices.contains(t[0]) || !source.vertices.contains(t[1]) || !source.vertices.contains(t[2])) continue;
            const Vec3 &a = source.vertices[t[0]], &b = source.vertices[t[1]], &d = source.vertices[t[2]];
            const Vec3 n = cross(sub(b, a), sub(d, a));   // twice the area, oriented
            for (int i = 0; i < 3; ++i) {
                Vec3 &m = meshNormal[t[i]];
                for (int k = 0; k < 3; ++k) m[k] += n[k];
                directed[{t[i], t[(i + 1) % 3]}] += 1;
            }
        }
    // A vertex is unsupported when any edge at it is not shared by exactly two
    // oppositely oriented triangles.
    QSet<QString> bad;
    for (auto it = directed.cbegin(); it != directed.cend(); ++it) {
        const int back = directed.value({it.key().second, it.key().first});
        if (it.value() != 1 || back != 1) { bad.insert(it.key().first); bad.insert(it.key().second); }
    }
    int mismatched = 0;
    double sum = 0;
    for (auto it = meshNormal.cbegin(); it != meshNormal.cend(); ++it) {
        const auto r = read.vertices.constFind(it.key());
        const Vec3 &p = source.vertices[it.key()];
        if (r == read.vertices.constEnd() || !sameCoordinate(r->x[0], p[0]) || !sameCoordinate(r->x[1], p[1]) ||
            !sameCoordinate(r->x[2], p[2])) { ++mismatched; continue; }
        if (bad.contains(it.key())) { ++c.unsupported; continue; }
        const double nm = norm(it.value()), ne = norm(r->normal);
        const double cosine = nm > 0 && ne > 0 ? dot(it.value(), r->normal) / (nm * ne) : 0;
        if (!(std::abs(cosine) >= 0.5)) { ++c.unsupported; continue; }
        const double h = cosine > 0 ? r->h : -r->h;
        c.vertex.insert(it.key(), h);
        c.low = c.vertex.size() == 1 ? h : std::min(c.low, h);
        c.high = c.vertex.size() == 1 ? h : std::max(c.high, h);
        sum += h;
    }
    if (mismatched > 0) {
        Curvature refused;
        refused.problem = QString("The reader's vertex records do not match the frame (%1 vertices); no curvature is shown").arg(mismatched);
        return refused;
    }
    if (c.vertex.isEmpty()) {
        c.problem = "Unsupported: no vertex has a supported mean curvature (every vertex is on an open, non-manifold or ambiguous edge)";
        return c;
    }
    c.mean = sum / c.vertex.size();
    double sq = 0;
    for (double h : c.vertex) sq += (h - c.mean) * (h - c.mean);
    c.rmsDeviation = std::sqrt(sq / c.vertex.size());
    return c;
}

QVector<double> triangleValues(const StlExport::Plan &plan, const StlExport::Source &source, const Curvature &field)
{
    const double none = std::numeric_limits<double>::quiet_NaN();
    QVector<double> out(plan.triangles.size(), none);
    if (!field.problem.isEmpty()) return out;
    QHash<QByteArray, QString> byPoint;
    for (auto it = source.vertices.cbegin(); it != source.vertices.cend(); ++it) byPoint.insert(coordinateKey(it.value()), it.key());
    for (int n = 0; n < plan.triangles.size(); ++n) {
        double s = 0;
        int k = 0;
        for (const Vec3 &p : plan.triangles[n]) {
            const auto v = byPoint.constFind(coordinateKey(p));
            if (v == byPoint.constEnd()) continue;
            const auto h = field.vertex.constFind(*v);
            if (h == field.vertex.constEnd()) continue;
            s += *h;
            ++k;
        }
        if (k > 0) out[n] = s / k;
    }
    return out;
}

QVector<Centroid> volumeCentroids(const StlExport::Source &source, const FrameRead &read)
{
    QVector<Centroid> out;
    for (const QString &body : source.bodies) {
        Centroid c;
        c.body = body;
        bool engineKnown = false;
        for (const auto &b : read.bodies)
            if (b.body == body) { c.engineVolume = b.volume; c.density = b.density; engineKnown = true; }
        QHash<Edge, int> directed;
        double v6 = 0;
        Vec3 m{0, 0, 0};
        for (const auto &f : source.facets) {
            const bool front = f.front == body, back = f.back == body;
            if (front == back) continue;   // not on this body, or on both sides
            for (const auto &t : fan(f.vertices, back)) {
                if (!source.vertices.contains(t[0]) || !source.vertices.contains(t[1]) || !source.vertices.contains(t[2])) continue;
                const Vec3 &a = source.vertices[t[0]], &b = source.vertices[t[1]], &d = source.vertices[t[2]];
                const double det = dot(a, cross(b, d));
                v6 += det;
                for (int k = 0; k < 3; ++k) m[k] += det * (a[k] + b[k] + d[k]) / 4.0;
                for (int i = 0; i < 3; ++i) directed[{t[i], t[(i + 1) % 3]}] += 1;
            }
        }
        int open = 0;
        for (auto it = directed.cbegin(); it != directed.cend(); ++it)
            if (it.value() != 1 || directed.value({it.key().second, it.key().first}) != 1) ++open;
        c.volume = v6 / 6.0;
        if (directed.isEmpty()) c.problem = "Unavailable - the body has no facets";
        else if (open > 0) c.problem = QString("Unavailable - open surface (%1 unmatched edges; the body is closed by a constraint or wall)").arg(open);
        else if (!(c.volume > 0)) c.problem = "Unavailable - the body's facets enclose no positive volume";
        else {
            c.available = true;
            for (int k = 0; k < 3; ++k) c.c[k] = m[k] / v6;
            if (!engineKnown) c.note = "The engine volume was not read";
            else if (std::abs(c.volume - c.engineVolume) > 1e-6 * std::max(1.0, std::abs(c.engineVolume)))
                c.note = QString("Engine volume %1 differs from the facet volume %2 (constraint content or volconst)")
                             .arg(c.engineVolume, 0, 'g', 10).arg(c.volume, 0, 'g', 10);
        }
        out.append(c);
    }
    return out;
}

MassCenter massCenter(const QVector<Centroid> &bodies)
{
    MassCenter mc;
    double mass = 0;
    Vec3 m{0, 0, 0};
    int closed = 0;
    for (const auto &b : bodies) {
        if (!b.available) continue;
        ++closed;
        if (!(b.density > 0)) { mc.problem = "Unavailable - no density"; return mc; }
        mass += b.density * b.volume;
        for (int k = 0; k < 3; ++k) m[k] += b.density * b.volume * b.c[k];
    }
    if (closed == 0) { mc.problem = "Unavailable - no closed body"; return mc; }
    mc.available = true;
    mc.mass = mass;
    for (int k = 0; k < 3; ++k) mc.c[k] = m[k] / mass;
    return mc;
}

QColor ramp(double t)
{
    if (!std::isfinite(t)) t = 0;
    t = std::clamp(t, 0.0, 1.0);
    static const QColor stops[3] = {QColor(0x38, 0xc6, 0xe4), QColor(0x34, 0xc4, 0x6a), QColor(0xd9, 0xe1, 0x3a)};
    const double s = t * 2;
    const int i = std::min(1, int(s));
    const double f = s - i;
    const QColor &a = stops[i], &b = stops[i + 1];
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * f), float(a.greenF() + (b.greenF() - a.greenF()) * f),
                            float(a.blueF() + (b.blueF() - a.blueF()) * f));
}

bool colourScene(Fluid::DesignScene &scene, const QVector<double> &values, double low, double high, const QColor &noData)
{
    if (scene.triangles.size() != values.size()) return false;
    const double span = high - low;
    for (int n = 0; n < values.size(); ++n) {
        const QColor q = std::isfinite(values[n]) ? ramp(span > 0 ? (values[n] - low) / span : 0.5) : noData;
        auto &rgba = scene.triangles[n].rgba;
        rgba[0] = q.redF(); rgba[1] = q.greenF(); rgba[2] = q.blueF(); rgba[3] = 1.f;
    }
    return true;
}

}
