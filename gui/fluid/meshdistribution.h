#pragma once
// SE-FIT C5: distributions of free-edge length and free-facet area over fixed
// bins. The engine selects the elements, computes every length and area and
// counts the selection; this file only sorts the listed values into bins.
//
// The engine's own histogram(...) takes its 20 bins from the smallest and
// largest value of each call, so two calls cannot be compared bin by bin.
//
// Bins are [e0,e1), [e1,e2), ... with the last one closed, [en-1,en]. A value
// outside e0..en is an outlier below or above, and a value that is not a finite
// number is an outlier of its own. The bins and outliers add up to the selection.
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <cmath>
#include <optional>

namespace Fluid {
enum class MeshSample { FreeEdgeLength, FreeFacetArea };
QString meshSampleName(MeshSample);                      // "free_edge_length" or "free_facet_area"
std::optional<MeshSample> meshSampleKind(const QString &name);
struct MeshSamples {
    int freeFacets = 0, freeEdges = 0, freeVertices = 0;  // the engine's own counts
    QVector<double> lengths, areas;                       // one value for each selected element, possibly not finite
    const QVector<double> &values(MeshSample k) const { return k == MeshSample::FreeEdgeLength ? lengths : areas; }
};
struct Histogram {
    QVector<double> edges; QVector<int> counts; int below = 0, above = 0, notFinite = 0;
    int outliers() const { return below + above + notFinite; }
    int total() const;                                    // bins and outliers
};
struct SampleStatistics { int count = 0; double min = NAN, max = NAN, mean = NAN, sum = NAN; };   // finite values only
// Statements without braces; `wall` is meshWallCondition().
QString meshSamplesCommand(const QString &wall);
// Fails when the listing is incomplete or disagrees with the engine's counts.
std::optional<MeshSamples> parseMeshSamples(const QString &text, QString *why);
constexpr int kMaxBins = 200;
QString binProblem(const QVector<double> &edges);         // empty when valid
// Equal bins from 0 to the first round number (in units of value * factor) that
// holds the largest value. Empty when there is no positive finite value.
QVector<double> defaultBins(const QVector<double> &values, double factor = 1, int bins = 10);
Histogram binValues(const QVector<double> &values, const QVector<double> &edges);
SampleStatistics sampleStatistics(const QVector<double> &values);
// Scope, units, rule, bins, outliers and statistics. The caller adds stage and revision.
QJsonObject distributionJson(MeshSample, const MeshSamples &, const Histogram &);
}
