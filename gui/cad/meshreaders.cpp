#include "meshreaders.h"
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QtEndian>
#include <cmath>
#include <cstring>

namespace Cad {
using Fluid::Vec3;
namespace {
constexpr int PollEvery = 4096;
bool cancelled(const ReadLimits &limits) { return limits.cancelled && limits.cancelled(); }
std::optional<TriMesh> failure(QString *error, const QString &why)
{
    if (error)
        *error = why;
    return std::nullopt;
}
QString lineError(qint64 line, const QString &why) { return QString("line %1: %2").arg(line).arg(why); }
QString byteError(qint64 offset, const QString &why) { return QString("byte offset %1: %2").arg(offset).arg(why); }
bool sizeOk(QIODevice &device, const ReadLimits &limits, QString *error)
{
    if (device.isSequential()) {
        if (error)
            *error = "The mesh must be read from a file, not a stream";
        return false;
    }
    if (device.size() > limits.maxBytes) {
        if (error)
            *error = QString("The file is %1 bytes; the limit is %2 bytes").arg(device.size()).arg(limits.maxBytes);
        return false;
    }
    return true;
}
QString tooMany(const ReadLimits &limits) { return QString("more than %1 triangles (the limit)").arg(limits.maxTriangles); }
// Splits a text line on blanks without allocating per character.
QList<QByteArray> tokens(const QByteArray &line) { return line.simplified().split(' '); }
bool number(const QByteArray &token, double *out)
{
    bool ok = false;
    *out = token.toDouble(&ok);
    return ok && std::isfinite(*out);
}
// Exact-coordinate vertex sharing for formats that repeat corners (STL).
struct VertexPool {
    struct Key {
        quint64 a, b, c;
        bool operator==(const Key &o) const { return a == o.a && b == o.b && c == o.c; }
    };
    friend size_t qHash(const Key &k, size_t seed) { return qHashMulti(seed, k.a, k.b, k.c); }
    QHash<Key, int> index;
    int add(TriMesh &m, const Vec3 &p)
    {
        const auto word = [](double x) { quint64 w; x = x == 0 ? 0.0 : x; std::memcpy(&w, &x, sizeof w); return w; };
        const Key k{word(p.x), word(p.y), word(p.z)};
        auto it = index.constFind(k);
        if (it != index.cend())
            return it.value();
        m.v.append(p);
        return index.insert(k, m.v.size() - 1).value();
    }
};
// Appends a polygon as a fan; refuses past the triangle limit.
bool fan(TriMesh &m, const QVector<int> &polygon, const ReadLimits &limits)
{
    for (int k = 1; k + 1 < polygon.size(); ++k) {
        if (m.t.size() >= limits.maxTriangles)
            return false;
        m.t.append({polygon[0], polygon[k], polygon[k + 1]});
    }
    return true;
}

std::optional<TriMesh> readStlBinary(QIODevice &device, quint32 count, const ReadLimits &limits, QString *error)
{
    if (qint64(count) > limits.maxTriangles)
        return failure(error, byteError(80, QString("the header declares %1 triangles, %2").arg(count).arg(tooMany(limits))));
    TriMesh m;
    VertexPool pool;
    m.t.reserve(int(count));
    constexpr int Record = 50, Batch = 4096;
    qint64 offset = 84;
    device.seek(84);
    for (quint32 done = 0; done < count;) {
        if (cancelled(limits))
            return failure(error, "Cancelled");
        const quint32 n = std::min<quint32>(Batch, count - done);
        const QByteArray block = device.read(qint64(n) * Record);
        if (block.size() != qint64(n) * Record)
            return failure(error, byteError(offset + block.size(), "the file ends inside a triangle record"));
        for (quint32 i = 0; i < n; ++i) {
            const char *r = block.constData() + i * Record + 12;   // skip the normal
            int corner[3];
            for (int k = 0; k < 3; ++k) {
                float xyz[3];
                for (int c = 0; c < 3; ++c)
                    xyz[c] = qFromLittleEndian<float>(r + 12 * k + 4 * c);
                if (!std::isfinite(xyz[0]) || !std::isfinite(xyz[1]) || !std::isfinite(xyz[2]))
                    return failure(error, byteError(offset + i * Record + 12 + 12 * k, "a vertex coordinate is not a finite number"));
                corner[k] = pool.add(m, {xyz[0], xyz[1], xyz[2]});
            }
            m.t.append({corner[0], corner[1], corner[2]});
        }
        offset += qint64(n) * Record;
        done += n;
    }
    return m;
}

std::optional<TriMesh> readStlAscii(QIODevice &device, const ReadLimits &limits, QString *error)
{
    device.seek(0);
    TriMesh m;
    VertexPool pool;
    QVector<int> loop;
    bool inLoop = false, sawSolid = false;
    qint64 lineNo = 0;
    while (!device.atEnd()) {
        const QByteArray line = device.readLine(1 << 20);
        ++lineNo;
        if (line.size() >= (1 << 20) - 1 && !line.endsWith('\n'))
            return failure(error, lineError(lineNo, "the line is longer than 1 MB"));
        if (lineNo % PollEvery == 0 && cancelled(limits))
            return failure(error, "Cancelled");
        const auto t = tokens(line);
        const QByteArray word = t.value(0).toLower();
        if (word.isEmpty())
            continue;
        if (word == "solid") {
            sawSolid = true;
        } else if (word == "outer") {
            if (inLoop)
                return failure(error, lineError(lineNo, "'outer loop' inside another loop"));
            inLoop = true;
            loop.clear();
        } else if (word == "vertex") {
            if (!inLoop)
                return failure(error, lineError(lineNo, "'vertex' outside 'outer loop'"));
            double xyz[3];
            if (t.size() != 4 || !number(t[1], &xyz[0]) || !number(t[2], &xyz[1]) || !number(t[3], &xyz[2]))
                return failure(error, lineError(lineNo, "expected 'vertex x y z' with three finite numbers"));
            loop.append(pool.add(m, {xyz[0], xyz[1], xyz[2]}));
        } else if (word == "endloop") {
            if (!inLoop || loop.size() != 3)
                return failure(error, lineError(lineNo, QString("a facet loop has %1 vertices; STL facets have 3").arg(loop.size())));
            if (m.t.size() >= limits.maxTriangles)
                return failure(error, lineError(lineNo, tooMany(limits)));
            m.t.append({loop[0], loop[1], loop[2]});
            inLoop = false;
        } else if (word == "facet" || word == "endfacet" || word == "endsolid") {
            if (inLoop && word != "facet")
                return failure(error, lineError(lineNo, "'" + QString::fromLatin1(word) + "' before 'endloop'"));
        } else {
            return failure(error, lineError(lineNo, "unexpected '" + QString::fromLatin1(t[0].left(40)) + "'"));
        }
    }
    if (!sawSolid)
        return failure(error, lineError(1, "an ASCII STL file starts with 'solid'"));
    if (inLoop)
        return failure(error, lineError(lineNo, "the file ends inside a facet loop"));
    return m;
}

// PLY scalar types: size in bytes and whether they are floating point.
struct PlyType { int size = 0; bool real = false, sign = false; };
PlyType plyType(const QByteArray &name)
{
    static const QHash<QByteArray, PlyType> types{
        {"char", {1, false, true}}, {"int8", {1, false, true}}, {"uchar", {1, false, false}}, {"uint8", {1, false, false}},
        {"short", {2, false, true}}, {"int16", {2, false, true}}, {"ushort", {2, false, false}}, {"uint16", {2, false, false}},
        {"int", {4, false, true}}, {"int32", {4, false, true}}, {"uint", {4, false, false}}, {"uint32", {4, false, false}},
        {"float", {4, true, true}}, {"float32", {4, true, true}}, {"double", {8, true, true}}, {"float64", {8, true, true}}};
    return types.value(name);
}
struct PlyProperty { QByteArray name; PlyType type; bool list = false; PlyType count; };
struct PlyElement { QByteArray name; qint64 count = 0; QVector<PlyProperty> properties; };
double plyValue(const char *p, const PlyType &t, bool big)
{
    const auto read = [&](auto zero) {
        using T = decltype(zero);
        return big ? qFromBigEndian<T>(p) : qFromLittleEndian<T>(p);
    };
    if (t.real)
        return t.size == 4 ? double(read(float(0))) : read(double(0));
    switch (t.size) {
    case 1: return t.sign ? double(qint8(*p)) : double(quint8(*p));
    case 2: return t.sign ? double(read(qint16(0))) : double(read(quint16(0)));
    default: return t.sign ? double(read(qint32(0))) : double(read(quint32(0)));
    }
}
}

std::optional<TriMesh> readStl(QIODevice &device, const ReadLimits &limits, QString *error)
{
    if (!sizeOk(device, limits, error))
        return std::nullopt;
    const qint64 size = device.size();
    device.seek(0);
    const QByteArray head = device.read(84);
    if (head.size() == 84) {
        const quint32 count = qFromLittleEndian<quint32>(head.constData() + 80);
        if (84 + 50 * qint64(count) == size)
            return readStlBinary(device, count, limits, error);
    }
    if (head.trimmed().startsWith("solid"))
        return readStlAscii(device, limits, error);
    if (head.size() < 84)
        return failure(error, byteError(head.size(), "the file is too short for a binary STL header (84 bytes)"));
    const quint32 count = qFromLittleEndian<quint32>(head.constData() + 80);
    const qint64 expected = 84 + 50 * qint64(count);
    return failure(error, byteError(std::min(size, expected),
        QString("binary STL header declares %1 triangles (%2 bytes) but the file has %3 bytes").arg(count).arg(expected).arg(size)));
}

std::optional<TriMesh> readObj(QIODevice &device, const ReadLimits &limits, QString *error)
{
    if (!sizeOk(device, limits, error))
        return std::nullopt;
    device.seek(0);
    TriMesh m;
    qint64 lineNo = 0;
    QVector<int> polygon;
    while (!device.atEnd()) {
        QByteArray line = device.readLine(1 << 20);
        ++lineNo;
        if (line.size() >= (1 << 20) - 1 && !line.endsWith('\n'))
            return failure(error, lineError(lineNo, "the line is longer than 1 MB"));
        if (lineNo % PollEvery == 0 && cancelled(limits))
            return failure(error, "Cancelled");
        const int hash = line.indexOf('#');
        if (hash >= 0)
            line.truncate(hash);
        const auto t = tokens(line);
        const QByteArray &word = t.value(0);
        if (word.isEmpty())
            continue;
        if (word == "v") {
            double xyz[3];
            if (t.size() < 4 || t.size() > 7 || !number(t[1], &xyz[0]) || !number(t[2], &xyz[1]) || !number(t[3], &xyz[2]))
                return failure(error, lineError(lineNo, "expected 'v x y z' with three finite numbers"));
            m.v.append({xyz[0], xyz[1], xyz[2]});
        } else if (word == "f") {
            if (t.size() < 4)
                return failure(error, lineError(lineNo, "a face needs at least three vertices"));
            polygon.clear();
            for (int k = 1; k < t.size(); ++k) {
                bool ok = false;
                const qint64 raw = t[k].left(t[k].indexOf('/') < 0 ? t[k].size() : t[k].indexOf('/')).toLongLong(&ok);
                const qint64 index = raw < 0 ? m.v.size() + raw : raw - 1;
                if (!ok || raw == 0 || index < 0 || index >= m.v.size())
                    return failure(error, lineError(lineNo, "face vertex '" + QString::fromLatin1(t[k].left(40)) + "' does not name a vertex defined above"));
                polygon.append(int(index));
            }
            if (!fan(m, polygon, limits))
                return failure(error, lineError(lineNo, tooMany(limits)));
        }
        // vt, vn, vp, g, o, s, l, usemtl, mtllib and other statements carry no surface.
    }
    if (m.t.isEmpty())
        return failure(error, lineError(lineNo, "the file has no faces"));
    return m;
}

std::optional<TriMesh> readPly(QIODevice &device, const ReadLimits &limits, QString *error)
{
    if (!sizeOk(device, limits, error))
        return std::nullopt;
    device.seek(0);
    qint64 lineNo = 0;
    const auto header = [&]() { ++lineNo; return device.readLine(4096).trimmed(); };
    if (header() != "ply")
        return failure(error, lineError(1, "a PLY file starts with 'ply'"));
    QByteArray format;
    QVector<PlyElement> elements;
    for (;;) {
        if (device.atEnd())
            return failure(error, lineError(lineNo, "the header has no 'end_header'"));
        if (lineNo > 10000)
            return failure(error, lineError(lineNo, "the header is longer than 10000 lines"));
        const QByteArray line = header();
        const auto t = tokens(line);
        const QByteArray &word = t.value(0);
        if (word == "end_header")
            break;
        if (word.isEmpty() || word == "comment" || word == "obj_info")
            continue;
        if (word == "format") {
            format = t.value(1);
            if (format != "ascii" && format != "binary_little_endian" && format != "binary_big_endian")
                return failure(error, lineError(lineNo, "unknown format '" + QString::fromLatin1(format.left(40)) + "'"));
        } else if (word == "element") {
            bool ok = false;
            const qint64 count = t.value(2).toLongLong(&ok);
            if (t.size() != 3 || !ok || count < 0)
                return failure(error, lineError(lineNo, "expected 'element name count'"));
            elements.append({t[1], count, {}});
        } else if (word == "property") {
            if (elements.isEmpty())
                return failure(error, lineError(lineNo, "'property' before any 'element'"));
            PlyProperty p;
            if (t.value(1) == "list") {
                p.list = true;
                p.count = plyType(t.value(2));
                p.type = plyType(t.value(3));
                p.name = t.value(4);
                if (t.size() != 5 || !p.count.size || p.count.real || !p.type.size)
                    return failure(error, lineError(lineNo, "expected 'property list <count type> <item type> name'"));
            } else {
                p.type = plyType(t.value(1));
                p.name = t.value(2);
                if (t.size() != 3 || !p.type.size)
                    return failure(error, lineError(lineNo, "expected 'property <type> name' with a known type"));
            }
            elements.last().properties.append(p);
        } else {
            return failure(error, lineError(lineNo, "unexpected '" + QString::fromLatin1(word.left(40)) + "' in the header"));
        }
    }
    if (format.isEmpty())
        return failure(error, lineError(lineNo, "the header has no 'format' line"));
    int vertexElement = -1, faceElement = -1, xyz[3] = {-1, -1, -1}, indices = -1;
    for (int e = 0; e < elements.size(); ++e) {
        const auto &el = elements[e];
        if (el.name == "vertex") {
            vertexElement = e;
            for (int p = 0; p < el.properties.size(); ++p)
                for (int c = 0; c < 3; ++c)
                    if (el.properties[p].name == QByteArray(1, "xyz"[c]) && !el.properties[p].list)
                        xyz[c] = p;
        } else if (el.name == "face") {
            faceElement = e;
            for (int p = 0; p < el.properties.size(); ++p)
                if (el.properties[p].list && (el.properties[p].name == "vertex_indices" || el.properties[p].name == "vertex_index"))
                    indices = p;
        }
    }
    if (vertexElement < 0 || xyz[0] < 0 || xyz[1] < 0 || xyz[2] < 0)
        return failure(error, lineError(lineNo, "the header has no vertex element with x, y and z"));
    if (faceElement < 0 || indices < 0)
        return failure(error, lineError(lineNo, "the header has no face element with vertex_indices"));
    if (elements[faceElement].count > limits.maxTriangles)
        return failure(error, lineError(lineNo, QString("the header declares %1 faces, %2").arg(elements[faceElement].count).arg(tooMany(limits))));
    if (elements[vertexElement].count > 3LL * limits.maxTriangles + 3)
        return failure(error, lineError(lineNo, QString("the header declares %1 vertices, over the limit").arg(elements[vertexElement].count)));
    TriMesh m;
    QVector<int> polygon;
    const qint64 vertexCount = elements[vertexElement].count;
    const auto addFace = [&](const QVector<double> &list, QString *why) {
        polygon.clear();
        if (list.size() < 3) {
            *why = "a face needs at least three vertices";
            return false;
        }
        for (double x : list) {
            if (x < 0 || x >= vertexCount || std::floor(x) != x) {
                *why = QString("face vertex %1 is not a vertex index").arg(x);
                return false;
            }
            polygon.append(int(x));
        }
        if (!fan(m, polygon, limits)) {
            *why = tooMany(limits);
            return false;
        }
        return true;
    };
    if (format == "ascii") {
        for (int e = 0; e < elements.size(); ++e) {
            const auto &el = elements[e];
            for (qint64 i = 0; i < el.count; ++i) {
                if (device.atEnd())
                    return failure(error, lineError(lineNo + 1, QString("the file ends before %1 %2 elements").arg(el.count).arg(QString::fromLatin1(el.name))));
                const QByteArray line = device.readLine(1 << 20);
                ++lineNo;
                if (lineNo % PollEvery == 0 && cancelled(limits))
                    return failure(error, "Cancelled");
                const auto t = tokens(line);
                int at = 0;
                QVector<double> values, list;
                for (const auto &p : el.properties) {
                    double x;
                    if (at >= t.size() || !number(t[at++], &x))
                        return failure(error, lineError(lineNo, "missing or invalid value for '" + QString::fromLatin1(p.name) + "'"));
                    if (!p.list) {
                        values.append(x);
                        continue;
                    }
                    if (x < 0 || x > 1000 || std::floor(x) != x)
                        return failure(error, lineError(lineNo, "invalid list length"));
                    list.clear();
                    for (int k = 0; k < int(x); ++k) {
                        double y;
                        if (at >= t.size() || !number(t[at++], &y))
                            return failure(error, lineError(lineNo, "the list ends early"));
                        list.append(y);
                    }
                    values.append(0);
                    if (e == faceElement && &p == &el.properties[indices]) {
                        QString why;
                        if (!addFace(list, &why))
                            return failure(error, lineError(lineNo, why));
                    }
                }
                if (e == vertexElement)
                    m.v.append({values[xyz[0]], values[xyz[1]], values[xyz[2]]});
            }
        }
    } else {
        const bool big = format == "binary_big_endian";
        const qint64 start = device.pos();
        const QByteArray data = device.readAll();
        const char *p = data.constData();
        qint64 at = 0;
        const auto need = [&](qint64 n) { return at + n <= data.size(); };
        for (int e = 0; e < elements.size(); ++e) {
            const auto &el = elements[e];
            for (qint64 i = 0; i < el.count; ++i) {
                if (i % PollEvery == 0 && cancelled(limits))
                    return failure(error, "Cancelled");
                double coords[3] = {0, 0, 0};
                for (int q = 0; q < el.properties.size(); ++q) {
                    const auto &prop = el.properties[q];
                    if (!prop.list) {
                        if (!need(prop.type.size))
                            return failure(error, byteError(start + at, "the file ends inside a " + QString::fromLatin1(el.name) + " element"));
                        const double x = plyValue(p + at, prop.type, big);
                        if (e == vertexElement)
                            for (int c = 0; c < 3; ++c)
                                if (q == xyz[c]) {
                                    if (!std::isfinite(x))
                                        return failure(error, byteError(start + at, "a vertex coordinate is not a finite number"));
                                    coords[c] = x;
                                }
                        at += prop.type.size;
                        continue;
                    }
                    if (!need(prop.count.size))
                        return failure(error, byteError(start + at, "the file ends inside a list length"));
                    const double n = plyValue(p + at, prop.count, big);
                    const qint64 listAt = start + at;
                    at += prop.count.size;
                    if (n < 0 || n > 1000)
                        return failure(error, byteError(listAt, "invalid list length"));
                    if (!need(qint64(n) * prop.type.size))
                        return failure(error, byteError(start + at, "the file ends inside a list"));
                    if (e == faceElement && q == indices) {
                        QVector<double> list;
                        for (int k = 0; k < int(n); ++k)
                            list.append(plyValue(p + at + k * prop.type.size, prop.type, big));
                        QString why;
                        if (!addFace(list, &why))
                            return failure(error, byteError(listAt, why));
                    }
                    at += qint64(n) * prop.type.size;
                }
                if (e == vertexElement)
                    m.v.append({coords[0], coords[1], coords[2]});
            }
        }
    }
    if (m.t.isEmpty())
        return failure(error, lineError(lineNo, "the file has no faces"));
    return m;
}

QStringList meshFormats() { return {"stl", "obj", "ply"}; }

std::optional<TriMesh> readMesh(const QString &path, const ReadLimits &limits, QString *format, QString *error)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (format)
        *format = suffix;
    if (!meshFormats().contains(suffix))
        return failure(error, "Unsupported mesh format '." + suffix + "' (STL, OBJ and PLY are read)");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return failure(error, "Cannot open " + QFileInfo(path).fileName() + ": " + file.errorString());
    QString why;
    std::optional<TriMesh> mesh = suffix == "stl" ? readStl(file, limits, &why) : suffix == "obj" ? readObj(file, limits, &why) : readPly(file, limits, &why);
    if (!mesh)
        return failure(error, why == "Cancelled" ? why : QFileInfo(path).fileName() + ", " + why);
    return mesh;
}
}
