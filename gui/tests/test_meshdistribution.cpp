#include "fluid/meshdistribution.h"
#include "unit.h"
#include <QJsonArray>
#include <cmath>
#include <limits>

// SE-FIT C5: fixed bins, outliers that are counted, and a listing that must
// agree with the engine's own counts.
UNIT_SUITE(meshDistribution)
{
    using namespace Fluid; QString why;
    const QVector<double> bins{0, 0.25, 0.5, 1};
    const auto after = [](double x) { return std::nextafter(x, 10.0); }; const auto before = [](double x) { return std::nextafter(x, -10.0); };
    auto h = binValues({0, before(0.25), 0.25, before(0.5), 0.5, 1, after(1), before(0), NAN, std::numeric_limits<double>::infinity()}, bins);
    u.check(h.counts == QVector<int>{2, 2, 2}, "C5: a value on an inner edge is in the upper bin; the last bin holds its upper edge");
    u.check(h.below == 1 && h.above == 1 && h.notFinite == 2 && h.outliers() == 4 && h.total() == 10, "C5: outliers one ulp outside and values that are not finite are counted");
    h = binValues({}, bins);
    u.check(h.total() == 0 && h.counts == QVector<int>{0, 0, 0}, "C5: an empty selection keeps its bins at zero");
    h = binValues({5, 6}, bins);
    u.check(h.counts == QVector<int>{0, 0, 0} && h.above == 2, "C5: bins never move to fit new values");
    u.check(binProblem(bins).isEmpty() && !binProblem({}).isEmpty() && !binProblem({1}).isEmpty() && !binProblem({0, 0}).isEmpty() && !binProblem({1, 0}).isEmpty() && !binProblem({0, NAN}).isEmpty(), "C5: bin edges must be finite and increase");
    u.check(!binProblem(QVector<double>(kMaxBins + 2, 0)).isEmpty(), "C5: the number of bins is limited");

    const auto d = defaultBins({0.2, 0.61, NAN});
    u.check(d.size() == 11 && d.first() == 0 && d.last() == 0.8, "C5: default bins run from 0 to a round number");
    u.check(defaultBins({1}).last() == 1 && binValues({1}, defaultBins({1})).above == 0, "C5: the largest value may be the last edge");
    for (double x : {1e-9, 0.3, 0.7071067811865476, 1.4142135623730951, 9.99, 10.0, 12345.0}) for (double f : {1.0, 0.37, 1000.0})
        u.check(binValues({x}, defaultBins({x}, f)).outliers() == 0, QString("C5: default bins hold their largest value, %1 times %2").arg(x).arg(f));
    u.check(defaultBins({}).isEmpty() && defaultBins({0, 0}).isEmpty() && defaultBins({NAN}).isEmpty(), "C5: no bins without a positive value");

    const QString listing = "noise\nmd_count 2 5 4\nmd_edge 1\nmd_edge 1\nmd_edge 1\nmd_edge 1\nmd_edge 1.4142135623730951\nmd_facet 0.5\nmd_facet 0.5\nmd_end\n";
    const auto s = parseMeshSamples(listing, &why);
    u.check(s && s->freeFacets == 2 && s->freeEdges == 5 && s->freeVertices == 4 && s->lengths.last() == std::sqrt(2.0), "C5: the listing is read exactly " + why);
    if (!s) return;
    const auto t = sampleStatistics(s->lengths);
    u.check(t.count == 5 && t.min == 1 && t.max == std::sqrt(2.0) && std::abs(t.mean - (4 + std::sqrt(2.0)) / 5) < 1e-15, "C5: statistics of the selection");
    const auto j = distributionJson(MeshSample::FreeEdgeLength, *s, binValues(s->lengths, bins));
    u.check(j["units"] == "model_length" && j["selected"] == 5 && j["total"] == 5 && j["outliers"].toObject()["above"] == 1 && j["bins"].toObject().value("counts").toArray() == QJsonArray{0, 0, 4} && j["bins"].toObject()["edges"].toArray().size() == 4, "C5: the record states units, bins, outliers and totals");
    u.check(distributionJson(MeshSample::FreeFacetArea, *s, binValues(s->areas, bins))["units"] == "model_length^2", "C5: areas have area units");
    const auto broken = parseMeshSamples("md_count 1 1 1\nmd_edge -nan(ind)\nmd_facet nan\nmd_end\n", &why);
    u.check(broken && binValues(broken->lengths, bins).notFinite == 1 && binValues(broken->areas, bins).notFinite == 1, "C5: values that are not finite stay in the count");
    const auto none = parseMeshSamples("md_count 0 0 0\nmd_end\n", &why);
    u.check(none && distributionJson(MeshSample::FreeEdgeLength, *none, binValues({}, bins))["statistics"].toObject()["mean"].isNull(), "C5: an empty selection has no mean");
    auto cut = listing; cut.remove("md_facet 0.5\nmd_facet");
    for (const auto &bad : {QString(), listing.chopped(7), QString(listing).replace("md_count 2 5", "md_count 2 6"), QString(listing).replace("md_count 2 5", "md_count 3 5"), QString(listing).replace("md_edge 1\n", "md_edge x\n"), listing + "md_edge 1\n", cut})
        u.check(!parseMeshSamples(bad, &why) && !why.isEmpty(), "C5: a listing that is cut or disagrees with the engine's counts is refused");
    for (auto k : {MeshSample::FreeEdgeLength, MeshSample::FreeFacetArea}) u.check(meshSampleKind(meshSampleName(k)) == k, "C5: quantity names round trip");
    u.check(meshSamplesCommand("fixed == 0").count("fixed == 0") == 5, "C5: every part uses the same selection");
}
