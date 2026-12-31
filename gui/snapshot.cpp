#include "snapshot.h"
#include <QJsonArray>
#include <QtEndian>
#include <cmath>
#include <cstring>
#include <limits>

namespace {

// Layout constants of the frozen encoding. They are checked against the
// manifest and the snapshot header rather than assumed.
constexpr int kHeaderBytes = 64;
constexpr int kEdgeBytes = 88;
constexpr int kFacetBytes = 240;

quint32 u32(const uchar *p) { return qFromBigEndian<quint32>(p); }
quint64 u64(const uchar *p) { return qFromBigEndian<quint64>(p); }
double f64(const uchar *p)
{
    const quint64 bits = qFromBigEndian<quint64>(p);
    double value;
    static_assert(sizeof(value) == sizeof(bits), "IEEE binary64 expected");
    memcpy(&value, &bits, sizeof(value));
    return value;
}

quint64 declared(const QJsonObject &manifest, const char *key, bool *ok)
{
    bool parsed = false;
    const quint64 value = manifest.value(QLatin1String(key)).toString().toULongLong(&parsed);
    *ok = *ok && parsed;
    return value;
}

} // namespace

bool evolverColor(qint32 index, float rgb[3])
{
    static const float table[16][3] = {
        {0.f,0.f,0.f}, {0.f,0.f,1.f}, {0.f,1.f,0.f}, {0.f,1.f,1.f},
        {1.f,0.f,0.f}, {1.f,0.f,1.f}, {1.f,.5f,0.f}, {.6f,.6f,.6f},
        {.3f,.3f,.3f}, {.3f,.8f,1.f}, {.5f,1.f,.5f}, {.5f,1.f,1.f},
        {1.f,.5f,.5f}, {1.f,.5f,1.f}, {1.f,1.f,0.f}, {1.f,1.f,1.f}
    };
    if (index < 0 || index > 15) return false;   // CLEAR, or an RGBA packing
    for (int k = 0; k < 3; ++k) rgb[k] = table[index][k];
    return true;
}

bool Snapshot::bounds(double low[3], double high[3]) const
{
    bool any = false;
    for (int k = 0; k < 3; ++k) { low[k] = 0; high[k] = 0; }
    auto include = [&](const double *p) {
        for (int k = 0; k < 3; ++k) {
            if (!any || p[k] < low[k]) low[k] = p[k];
            if (!any || p[k] > high[k]) high[k] = p[k];
        }
        any = true;
    };
    for (const auto &e : edges) { include(e.point[0]); include(e.point[1]); }
    for (const auto &f : facets)
        for (int i = 0; i < 3; ++i) include(f.point[i]);
    for (const auto &f : constraintFacets)
        for (int i = 0; i < 3; ++i) include(f.point[i]);
    return any;
}

Snapshot Snapshot::decode(const QByteArray &bytes, const QJsonObject &manifest)
{
    Snapshot result;
    auto fail = [&result](const QString &why) {
        result.valid = false; result.error = why; return result;
    };
    if (bytes.size() < kHeaderBytes) return fail("snapshot shorter than its header");
    const uchar *p = reinterpret_cast<const uchar *>(bytes.constData());
    const bool constraints=memcmp(p,"EVGEOMS3",8)==0;
    if (!constraints && memcmp(p, "EVGEOMS2", 8) != 0) return fail("wrong snapshot magic");

    const quint32 headerBytes = u32(p + 8);
    result.spaceDimension = u32(p + 12);
    result.coordinatesEmitted = u32(p + 16);
    result.flags = u32(p + 20);
    const quint32 edgeBytes = u32(p + 24), facetBytes = u32(p + 28);
    const quint32 edgeCount = u32(p + 32), facetCount = u32(p + 36);
    const quint32 edgeOffset = u32(p + 40), facetOffset = u32(p + 44);
    result.dropped = u32(p + 48);

    // The manifest is the declared shape; the header repeats it so a reader
    // holding only the bytes still knows. They must agree.
    bool ok = true;
    const quint64 mHeader = declared(manifest, "header_bytes", &ok);
    const quint64 mEdgeBytes = declared(manifest, "edge_record_bytes", &ok);
    const quint64 mFacetBytes = declared(manifest, "facet_record_bytes", &ok);
    const quint64 mEdges = declared(manifest, "edge_count", &ok);
    const quint64 mFacets = declared(manifest, "facet_count", &ok);
    if (!ok) return fail("manifest is missing a declared size or count");
    if (mHeader != headerBytes || mEdgeBytes != edgeBytes ||
        mFacetBytes != facetBytes || mEdges != edgeCount || mFacets != facetCount)
        return fail("snapshot header disagrees with its manifest");
    if (headerBytes != kHeaderBytes || edgeBytes != kEdgeBytes || facetBytes != (constraints?256:kFacetBytes))
        return fail("record sizes this client cannot decode");
    if (edgeOffset != headerBytes)
        return fail("edge section must follow the header");
    if (facetOffset != quint64(headerBytes) + quint64(edgeCount) * edgeBytes)
        return fail("facet section does not follow the edges");
    if (quint64(bytes.size()) != quint64(facetOffset) + quint64(facetCount) * facetBytes)
        return fail("snapshot size does not match its counts");
    if (result.coordinatesEmitted != qMin(result.spaceDimension, 3u))
        return fail("coordinates_emitted disagrees with the space dimension");

    result.edges.reserve(int(edgeCount));
    for (quint32 i = 0; i < edgeCount; ++i) {
        const uchar *r = p + edgeOffset + qsizetype(i) * edgeBytes;
        Edge e;
        for (int c = 0; c < 2; ++c) {
            for (int k = 0; k < 3; ++k) e.point[c][k] = f64(r + c * 32 + k * 8);
            e.vertexId[c] = u64(r + c * 32 + 24);
        }
        e.edgeId = u64(r + 64);
        e.color = qint32(u32(r + 72));
        e.type = qint32(u32(r + 76));
        e.flags = qint32(u32(r + 80));
        e.transformIndex = qint32(u32(r + 84));
        result.edges.append(e);
    }
    result.facets.reserve(int(facetCount));
    for (quint32 i = 0; i < facetCount; ++i) {
        const uchar *r = p + facetOffset + qsizetype(i) * facetBytes;
        Facet f;
        for (int c = 0; c < 3; ++c) {
            const uchar *corner = r + c * 72;
            for (int k = 0; k < 3; ++k) f.point[c][k] = f64(corner + k * 8);
            for (int k = 0; k < 3; ++k) f.normal[c][k] = f64(corner + 24 + k * 8);
            f.vertexId[c] = u64(corner + 48);
            f.edgeColor[c] = qint32(u32(corner + 56));
            f.edgeType[c] = qint32(u32(corner + 60));
            f.edgeId[c] = u64(corner + 64);
        }
        f.facetId = u64(r + 216);
        f.color = qint32(u32(r + 224));
        f.backColor = qint32(u32(r + 228));
        f.flags = qint32(u32(r + 232));
        f.transformIndex = qint32(u32(r + 236));
        if(constraints) {
            const auto number=u64(r+240);
            if(number>quint64(std::numeric_limits<int>::max()) || u64(r+248)!=0)
                return fail("invalid constraint surface tag");
            if(number) {
                if(f.facetId || f.vertexId[0] || f.vertexId[1] || f.vertexId[2] || f.edgeId[0] || f.edgeId[1] || f.edgeId[2])
                    return fail("constraint surface must not carry model identities");
                for(int c=0;c<3;++c)for(int k=0;k<3;++k)
                    if(!std::isfinite(f.point[c][k]) || !std::isfinite(f.normal[c][k]))
                        return fail("nonfinite constraint surface coordinate");
                f.constraintNumber=int(number)-1;result.constraintFacets.append(f);continue;
            }
        }
        result.facets.append(f);
    }

    // The camera the engine did not apply (D-029). Missing or malformed view
    // data leaves the camera empty; the viewport then keeps its own and says so.
    result.viewDimension = manifest.value("view_dimension").toString().toInt();
    const auto rows = manifest.value("view_matrix").toArray();
    if (result.viewDimension > 0 && rows.size() == result.viewDimension) {
        QVector<double> values;
        values.reserve(result.viewDimension * result.viewDimension);
        for (const auto &row : rows) {
            const auto entries = row.toArray();
            if (entries.size() != result.viewDimension) { values.clear(); break; }
            for (const auto &entry : entries) {
                bool parsed = false;
                const double value = entry.toString().toDouble(&parsed);
                if (!parsed || !std::isfinite(value)) { values.clear(); break; }
                values.append(value);
            }
            if (values.isEmpty()) break;
        }
        if (values.size() == result.viewDimension * result.viewDimension)
            result.view = values;
        else
            result.viewDimension = 0;
    } else {
        result.viewDimension = 0;
    }

    result.truncated = manifest.value("truncated").toBool();
    const auto simplified = manifest.value("simplified").toObject();
    if (!simplified.isEmpty()) {
        result.simplified = true;
        result.regionExact = simplified.value("region_exact").toBool();
        result.sourceFacets = simplified.value("source_facet_count").toString().toULongLong();
        result.sourceEdges = simplified.value("source_edge_count").toString().toULongLong();
        for (const auto &row : simplified.value("region").toArray()) {
            const auto entries = row.toArray();
            std::array<double,4> plane{};
            for (int k = 0; k < 4; ++k) plane[k] = entries.at(k).toString().toDouble();
            result.detailRegion.append(plane);
        }
    }
    result.valid = true;
    return result;
}
