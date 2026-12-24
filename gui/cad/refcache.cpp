#include "refcache.h"
#include "../atomicwrite.h"
#include <QCborArray>
#include <QCborMap>
#include <QCborStreamReader>
#include <QCborValue>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtEndian>
#include <cmath>
#include <cstring>

namespace Cad {
using Fluid::SurfaceType;
using Fluid::Vec3;
namespace {
constexpr qint64 MaxCacheBytes = 4LL << 30;
const QStringList surfaceNames{"plane", "cylinder", "sphere", "cone", "torus", "freeform"};   // SurfaceType order
QString surfaceName(SurfaceType t) { return int(t) < surfaceNames.size() ? surfaceNames[int(t)] : QString(); }
// Packed little-endian arrays keep large meshes compact.
QByteArray packDoubles(const QVector<double> &values)
{
    QByteArray out(values.size() * 8, Qt::Uninitialized);
    for (int i = 0; i < values.size(); ++i)
        qToLittleEndian<double>(values[i], out.data() + 8 * i);
    return out;
}
QByteArray packInts(const QVector<int> &values)
{
    QByteArray out(values.size() * 4, Qt::Uninitialized);
    for (int i = 0; i < values.size(); ++i)
        qToLittleEndian<qint32>(values[i], out.data() + 4 * i);
    return out;
}
bool unpackDoubles(const QCborValue &v, QVector<double> *out)
{
    if (!v.isByteArray() || v.toByteArray().size() % 8)
        return false;
    const QByteArray b = v.toByteArray();
    out->resize(b.size() / 8);
    for (int i = 0; i < out->size(); ++i) {
        (*out)[i] = qFromLittleEndian<double>(b.constData() + 8 * i);
        if (!std::isfinite((*out)[i]))
            return false;
    }
    return true;
}
bool unpackInts(const QCborValue &v, QVector<int> *out)
{
    if (!v.isByteArray() || v.toByteArray().size() % 4)
        return false;
    const QByteArray b = v.toByteArray();
    out->resize(b.size() / 4);
    for (int i = 0; i < out->size(); ++i)
        (*out)[i] = qFromLittleEndian<qint32>(b.constData() + 4 * i);
    return true;
}
QCborArray vec(const Vec3 &p) { return {p.x, p.y, p.z}; }
bool readVec(const QCborValue &v, Vec3 *out)
{
    const auto a = v.toArray();
    if (!v.isArray() || a.size() != 3)
        return false;
    for (int i = 0; i < 3; ++i)
        if (!a[i].isDouble() && !a[i].isInteger())
            return false;
    *out = {a[0].toDouble(), a[1].toDouble(), a[2].toDouble()};
    return std::isfinite(out->x) && std::isfinite(out->y) && std::isfinite(out->z);
}
QVector<double> flatten(const QVector<Vec3> &points)
{
    QVector<double> out;
    out.reserve(points.size() * 3);
    for (const auto &p : points)
        out << p.x << p.y << p.z;
    return out;
}
QVector<Vec3> points(const QVector<double> &flat)
{
    QVector<Vec3> out;
    for (int i = 0; i + 2 < flat.size(); i += 3)
        out.append({flat[i], flat[i + 1], flat[i + 2]});
    return out;
}
}

QStringList cacheCandidates(const QString &designPath, const QString &designId, const QString &cache)
{
    const QString name = QFileInfo(cache).fileName();
    if (name.isEmpty())
        return {};
    QStringList out;
    if (!designPath.isEmpty()) {
        const QFileInfo info(designPath);
        out << info.absolutePath() + "/" + info.completeBaseName() + ".refs/" + name;
        out << info.absoluteDir().absoluteFilePath(cache);
    }
    out << QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/evolver-refs/" + designId + "/" + name;
    return out;
}

QString resolveCachePath(const QString &designPath, const QString &designId, const QString &cache)
{
    for (const auto &c : cacheCandidates(designPath, designId, cache))
        if (QFileInfo(c).isFile())
            return QFileInfo(c).absoluteFilePath();
    return {};
}

bool commitReferenceCaches(QVector<ReferenceCopy> &copies, QString *why)
{
    QStringList failed;
    for (auto &c : copies) {
        c.written = c.existed = false;
        c.previous.clear();
        QDir().mkpath(QFileInfo(c.to).absolutePath());
        if (QFileInfo::exists(c.to)) {
            QFile existing(c.to);
            if (!existing.open(QIODevice::ReadOnly)) {
                failed << c.name + ": " + QDir::toNativeSeparators(c.to) + " cannot be read (" + existing.errorString() + ")";
                break;
            }
            c.previous = existing.readAll();
            c.existed = true;
            if (c.previous == c.bytes)
                continue;
        }
        // Written beside the destination and renamed over it: a failure keeps
        // the previous file (the old code removed it before copying).
        QString problem;
        if (!AtomicWrite::replace(c.to, c.bytes, &problem)) {
            failed << c.name + ": " + problem;
            break;
        }
        c.written = true;
        QFile back(c.to);
        if (!back.open(QIODevice::ReadOnly) || back.readAll() != c.bytes) {
            failed << c.name + ": " + QDir::toNativeSeparators(c.to) + " does not hold the bytes written";
            break;
        }
    }
    if (failed.isEmpty())
        return true;
    QString undo;
    if (!rollbackReferenceCaches(copies, &undo))
        failed << "these could not be put back: " + undo;
    if (why)
        *why = failed.join("; ");
    return false;
}

bool rollbackReferenceCaches(QVector<ReferenceCopy> &copies, QString *why)
{
    QStringList failed;
    for (auto &c : copies) {
        if (!c.written)
            continue;
        QString problem = c.to + ": cannot be removed";
        if (c.existed ? AtomicWrite::replace(c.to, c.previous, &problem) : QFile::remove(c.to))
            c.written = false;
        else
            failed << c.name + ": " + problem;
    }
    if (why)
        *why = failed.join("; ");
    return failed.isEmpty();
}

double metresPerUnit(const QString &units)
{
    static const QHash<QString, double> table{{"m", 1}, {"cm", 0.01}, {"mm", 0.001}, {"um", 1e-6}, {"in", 0.0254}, {"ft", 0.3048}};
    return table.value(units, 0);
}

QByteArray encodeCache(const RefData &d)
{
    QCborMap root;
    root[QStringLiteral("format")] = QStringLiteral("evolver-ref");
    root[QStringLiteral("version")] = RefCacheVersion;
    root[QStringLiteral("units")] = d.units;
    root[QStringLiteral("source_format")] = d.format;
    root[QStringLiteral("sha256")] = d.sha256;
    QVector<int> triangles;
    triangles.reserve(d.mesh.t.size() * 3);
    for (const auto &t : d.mesh.t)
        triangles << t[0] << t[1] << t[2];
    QCborMap mesh;
    mesh[QStringLiteral("vertices")] = packDoubles(flatten(d.mesh.v));
    mesh[QStringLiteral("triangles")] = packInts(triangles);
    if (!d.mesh.faceOf.isEmpty())
        mesh[QStringLiteral("face_of")] = packInts(d.mesh.faceOf);
    root[QStringLiteral("mesh")] = mesh;
    QCborArray faces;
    for (const auto &f : d.faces) {
        QCborMap face;
        face[QStringLiteral("index")] = f.index;
        QCborMap surface;
        surface[QStringLiteral("type")] = surfaceName(f.surface.type);
        surface[QStringLiteral("point")] = vec(f.surface.point);
        surface[QStringLiteral("axis")] = vec(f.surface.axis);
        surface[QStringLiteral("radius")] = f.surface.radius;
        surface[QStringLiteral("k")] = f.surface.k;
        surface[QStringLiteral("s0")] = f.surface.s0;
        surface[QStringLiteral("minor")] = f.surface.minor;
        face[QStringLiteral("surface")] = surface;
        QCborArray loops;
        for (const auto &l : f.loops)
            loops.append(QCborMap{{QStringLiteral("points"), packDoubles(flatten(l.points))},
                                  {QStringLiteral("kinds"), packInts(l.curveKind)},
                                  {QStringLiteral("sampled"), l.sampled}});
        face[QStringLiteral("loops")] = loops;
        face[QStringLiteral("triangles")] = packInts(f.triangles);
        face[QStringLiteral("residual")] = f.residual;
        face[QStringLiteral("area")] = f.area;
        face[QStringLiteral("exact")] = f.exact;
        face[QStringLiteral("freeform")] = f.freeform;
        face[QStringLiteral("fingerprint")] = f.fingerprint;
        faces.append(face);
    }
    root[QStringLiteral("faces")] = faces;
    const auto &r = d.report;
    QCborMap report{{QStringLiteral("vertices"), r.vertices}, {QStringLiteral("triangles"), r.triangles},
                    {QStringLiteral("open_edges"), r.openEdges}, {QStringLiteral("non_manifold_edges"), r.nonManifoldEdges},
                    {QStringLiteral("flipped"), r.flipped}, {QStringLiteral("components"), r.components},
                    {QStringLiteral("watertight"), r.watertight}, {QStringLiteral("box_min"), vec(r.boxMin)},
                    {QStringLiteral("box_max"), vec(r.boxMax)},
                    {QStringLiteral("warnings"), QCborArray::fromStringList(r.warnings)}};
    root[QStringLiteral("report")] = report;
    return QCborValue(root).toCbor();
}

std::optional<RefData> decodeCache(const QByteArray &bytes, QString *error)
{
    const auto fail = [&](const QString &why) -> std::optional<RefData> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    QCborParserError parse;
    const QCborValue value = QCborValue::fromCbor(bytes, &parse);
    if (parse.error != QCborError::NoError)
        return fail(QString("byte offset %1: %2").arg(parse.offset).arg(parse.errorString()));
    const QCborMap root = value.toMap();
    if (!value.isMap() || root.value(QStringLiteral("format")).toString() != "evolver-ref")
        return fail("Not an evolver reference cache");
    const QCborValue version = root.value(QStringLiteral("version"));
    if (!version.isInteger() || version.toInteger() != RefCacheVersion)
        return fail(QString("Reference cache version %1; this build reads version %2")
                        .arg(version.isInteger() ? QString::number(version.toInteger()) : QStringLiteral("missing")).arg(RefCacheVersion));
    RefData d;
    d.units = root.value(QStringLiteral("units")).toString();
    d.format = root.value(QStringLiteral("source_format")).toString();
    d.sha256 = root.value(QStringLiteral("sha256")).toString();
    const QCborMap mesh = root.value(QStringLiteral("mesh")).toMap();
    QVector<double> flat;
    QVector<int> triangles;
    if (!unpackDoubles(mesh.value(QStringLiteral("vertices")), &flat) || flat.size() % 3)
        return fail("Malformed cache: mesh vertices");
    if (!unpackInts(mesh.value(QStringLiteral("triangles")), &triangles) || triangles.size() % 3)
        return fail("Malformed cache: mesh triangles");
    d.mesh.v = points(flat);
    for (int i = 0; i < triangles.size(); i += 3) {
        for (int k = 0; k < 3; ++k)
            if (triangles[i + k] < 0 || triangles[i + k] >= d.mesh.v.size())
                return fail(QString("Malformed cache: triangle %1 names vertex %2").arg(i / 3).arg(triangles[i + k]));
        d.mesh.t.append({triangles[i], triangles[i + 1], triangles[i + 2]});
    }
    if (mesh.contains(QStringLiteral("face_of"))) {
        if (!unpackInts(mesh.value(QStringLiteral("face_of")), &d.mesh.faceOf) || d.mesh.faceOf.size() != d.mesh.t.size())
            return fail("Malformed cache: face_of");
    }
    const QCborArray faces = root.value(QStringLiteral("faces")).toArray();
    for (int i = 0; i < faces.size(); ++i) {
        const QCborMap f = faces[i].toMap();
        const QString where = QString("Malformed cache: face %1 ").arg(i);
        RefFace face;
        face.index = int(f.value(QStringLiteral("index")).toInteger(i));
        const QCborMap s = f.value(QStringLiteral("surface")).toMap();
        const int type = surfaceNames.indexOf(s.value(QStringLiteral("type")).toString());
        if (type < 0)
            return fail(where + "surface type");
        face.surface.type = SurfaceType(type);
        if (!readVec(s.value(QStringLiteral("point")), &face.surface.point) || !readVec(s.value(QStringLiteral("axis")), &face.surface.axis))
            return fail(where + "surface point or axis");
        face.surface.radius = s.value(QStringLiteral("radius")).toDouble();
        face.surface.k = s.value(QStringLiteral("k")).toDouble();
        face.surface.s0 = s.value(QStringLiteral("s0")).toDouble();
        face.surface.minor = s.value(QStringLiteral("minor")).toDouble();
        for (const auto &l : f.value(QStringLiteral("loops")).toArray()) {
            Fluid::Loop loop;
            QVector<double> lp;
            if (!unpackDoubles(l.toMap().value(QStringLiteral("points")), &lp) || lp.size() % 3
                || !unpackInts(l.toMap().value(QStringLiteral("kinds")), &loop.curveKind))
                return fail(where + "loop");
            loop.points = points(lp);
            loop.sampled = l.toMap().value(QStringLiteral("sampled")).toBool();
            face.loops.append(loop);
        }
        if (!unpackInts(f.value(QStringLiteral("triangles")), &face.triangles))
            return fail(where + "triangles");
        for (int t : face.triangles)
            if (t < 0 || t >= d.mesh.t.size())
                return fail(where + QString("names triangle %1").arg(t));
        face.residual = f.value(QStringLiteral("residual")).toDouble();
        face.area = f.value(QStringLiteral("area")).toDouble();
        face.exact = f.value(QStringLiteral("exact")).toBool();
        face.freeform = f.value(QStringLiteral("freeform")).toBool();
        face.fingerprint = f.value(QStringLiteral("fingerprint")).toByteArray();
        d.faces.append(face);
    }
    const QCborMap r = root.value(QStringLiteral("report")).toMap();
    d.report.vertices = int(r.value(QStringLiteral("vertices")).toInteger());
    d.report.triangles = int(r.value(QStringLiteral("triangles")).toInteger());
    d.report.openEdges = int(r.value(QStringLiteral("open_edges")).toInteger());
    d.report.nonManifoldEdges = int(r.value(QStringLiteral("non_manifold_edges")).toInteger());
    d.report.flipped = int(r.value(QStringLiteral("flipped")).toInteger());
    d.report.components = int(r.value(QStringLiteral("components")).toInteger());
    d.report.watertight = r.value(QStringLiteral("watertight")).toBool();
    readVec(r.value(QStringLiteral("box_min")), &d.report.boxMin);
    readVec(r.value(QStringLiteral("box_max")), &d.report.boxMax);
    for (const auto &w : r.value(QStringLiteral("warnings")).toArray())
        d.report.warnings << w.toString();
    return d;
}

bool writeCache(const QString &path, const RefData &d, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(encodeCache(d)) < 0 || !file.commit()) {
        if (error)
            *error = "Cannot write " + QFileInfo(path).fileName() + ": " + file.errorString();
        return false;
    }
    return true;
}

std::optional<RefData> readCache(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = "Cannot open " + QFileInfo(path).fileName() + ": " + file.errorString();
        return std::nullopt;
    }
    if (file.size() > MaxCacheBytes) {
        if (error)
            *error = QString("%1 is over the cache limit of %2 bytes").arg(QFileInfo(path).fileName()).arg(MaxCacheBytes);
        return std::nullopt;
    }
    QString why;
    auto d = decodeCache(file.readAll(), &why);
    if (!d && error)
        *error = QFileInfo(path).fileName() + ": " + why;
    return d;
}
}
