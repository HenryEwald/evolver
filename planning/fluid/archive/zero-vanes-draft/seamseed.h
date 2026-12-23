#pragma once
#include "mesher.h"
#include "vaneset.h"
#include <QMap>
#include <QPair>
#include <optional>
namespace Fluid {
// D-207: the seed decides which vane windows the bubble crosses. keep[k]
// keeps sector k, between copies k and k+1; open[k] makes the crossing at
// copy k, between sectors k-1 and k, a seam. A closed crossing gives each
// kept neighbour its own flat cap on the vane plane.
struct SeedState {
    QVector<bool> keep;
    QVector<bool> open;
};
struct SeedVariant {
    QString name;
    SeedState state;
    bool sweep = true;
};
struct SeedSummary {
    bool valid = false;
    QString name;                      // "W4 ring", "W3", "W2", "W1" for count 4; "custom" otherwise
    QString why;                       // empty when valid
    int kept = 0;
    int crossings = 0;
    int components = 0;
    int euler = 2;
    QVector<bool> effectiveOpen;       // open and both neighbours kept
    double volumeFraction = 0;         // kept / count
};
SeedState ringState(int count);
QVector<SeedVariant> standardSeeds(int count);
SeedSummary summarizeSeed(const SeedState &, int count);
QString seedStateText(const SeedState &);                    // "keep=1101;open=1100"
std::optional<SeedState> parseSeedState(const QString &, int count);
QString seedVariantsText(const QVector<SeedVariant> &);      // one "name|state|0 or 1" per line
QVector<SeedVariant> parseSeedVariants(const QString &, int count);
struct SeamSeed {
    SurfaceMesh mesh;                                     // model units
    QVector<QStringList> vertexConstraints;               // per mesh vertex
    QVector<QStringList> triangleConstraints;             // per mesh triangle
    QMap<QPair<int, int>, QStringList> edgeConstraints;   // key: (lower, higher) vertex index
    QVector<int> triangleSector;
    QVector<bool> triangleCap;
    QVector<QVector<QPointF>> sectorPolygons;             // per sector, (u, v) on e1/e2, counter-clockwise
    QVector<double> innerRadius;                          // per copy
    QVector<double> outerRadius;                          // per copy
    double volume = 0;
    int edges = 0;
    int euler = 0;
    QStringList errors;
};
// outer and hole: closed loops, any orientation, on a plane perpendicular to
// set.axis. t0 < t1: the extrusion ends along set.axis, measured from set.point.
SeamSeed seamSeed(const VaneSet &, const VaneConstraints &, const QVector<Vec3> &outer, const QVector<Vec3> &hole,
                  double t0, double t1, const SeedState &);
}
