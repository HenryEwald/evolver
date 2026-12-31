#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <array>

// One decoded v2/v3 primitive snapshot (protocol v1, D-026/D-029,
// D-056/D-197). V3 separates display-only constraint surfaces from model IDs.
//
// This is a reader, never a second geometry implementation. The coordinates
// are already in model display space: graphgen applied torus wrapping or
// clipping, symmetry copy expansion, slice and clip planes, tessellation and
// the homogeneous normalization, and the manifest names what it did. The only
// thing left for this client is its camera, which the snapshot also carries.
// Nothing here is authoritative: every number the GUI displays or edits comes
// from the phase-07 state route instead.
struct Snapshot
{
    struct Edge {
        double point[2][3];
        quint64 vertexId[2];
        quint64 edgeId;
        qint32 color;
        qint32 type;            // the engine's edge-type bits for this segment
        qint32 flags;           // graphgen's per-primitive flags, label bits included
        qint32 transformIndex;
    };
    struct Facet {
        int constraintNumber = -1; // v3 display-only surface; never a model selection
        double point[3][3];
        double normal[3][3];
        quint64 vertexId[3];
        qint32 edgeColor[3];    // colour of the facet edge leaving that corner
        qint32 edgeType[3];     // its edge-type bits
        quint64 edgeId[3];      // its packed source edge ID, or 0 when synthetic
        quint64 facetId;
        qint32 color, backColor;
        qint32 flags;
        qint32 transformIndex;
    };

    QVector<Edge> edges;
    QVector<Facet> facets;
    QVector<Facet> constraintFacets;
    quint32 spaceDimension = 0, coordinatesEmitted = 0, flags = 0, dropped = 0;
    bool truncated = false;
    // D-301: the engine merged vertices to fit the ceiling. `sourceFacets`
    // is what the drawn facets stand for; detailRegion (a.x <= b, empty for
    // the whole model) is where detail went, whole when regionExact.
    bool simplified = false, regionExact = false;
    quint64 sourceFacets = 0, sourceEdges = 0;
    QVector<std::array<double,4>> detailRegion;

    // The engine's interactive camera at capture time, row major, exactly as
    // the manifest published it. Empty when the engine had no view matrix.
    int viewDimension = 0;
    QVector<double> view;

    bool valid = false;
    QString error;          // why decoding failed; shown, never swallowed

    // Model-display-space bounding box over every published corner.
    bool bounds(double low[3], double high[3]) const;
    int primitiveCount() const { return int(edges.size() + facets.size()); }

    // Decodes and validates against the manifest's declared sizes rather than
    // against hard-coded ones, so a size the reader cannot handle is reported
    // instead of silently misread. An invalid result carries `error`.
    static Snapshot decode(const QByteArray &bytes, const QJsonObject &manifest);
};

// Evolver's 16 named colour indices (src/variable.c rgb_colors[]), so a
// captured colour index means the same thing here as on the legacy display.
// CLEAR (-1) is invisible and UNSHOWN (-2) means the facet is not painted at
// all; both are engine spellings, not client conventions.
bool evolverColor(qint32 index, float rgb[3]);

// The engine's own display constants, repeated here so this client tests the
// same bits `src/extern.h` defines rather than inventing equivalents.
namespace EvolverDisplay {
constexpr qint32 clear = -1;            // CLEAR
constexpr qint32 unshown = -2;          // UNSHOWN
constexpr qint32 edgeTypeBits = 0xFF;   // EBITS
constexpr qint32 invisibleEdge = 0;     // INVISIBLE_EDGE
constexpr qint32 labelEdge = 0x100;     // LABEL_EDGE
constexpr qint32 labelHead = 0x200;     // LABEL_HEAD
constexpr qint32 labelTail = 0x400;     // LABEL_TAIL
constexpr qint32 labelFacet = 0x800;    // LABEL_FACET
constexpr qint32 labelReversed = 0x1000;// LABEL_REVERSED
constexpr qint32 tripleEdge = 0x2;      // TRIPLE_EDGE (valence 3 or more)
constexpr qint32 singleEdge = 0x4;      // SINGLE_EDGE (valence 1)
constexpr qint32 boundaryEdge = 0x8;    // BOUNDARY_EDGE
constexpr qint32 fixedEdge = 0x10;      // FIXED_EDGE
constexpr qint32 constraintEdge = 0x20; // CONSTRAINT_EDGE
constexpr qint32 bareEdge = 0x40;       // BARE_EDGE
}
