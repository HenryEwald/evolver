#include "meshdistribution.h"
#include <QJsonArray>
#include <QStringList>
#include <algorithm>

namespace Fluid {
QString meshSampleName(MeshSample k) { return k == MeshSample::FreeEdgeLength ? "free_edge_length" : "free_facet_area"; }
std::optional<MeshSample> meshSampleKind(const QString &name)
{
    for (auto k : {MeshSample::FreeEdgeLength, MeshSample::FreeFacetArea}) if (name == meshSampleName(k)) return k;
    return std::nullopt;
}
int Histogram::total() const { int n = outliers(); for (int c : counts) n += c; return n; }
QString meshSamplesCommand(const QString &wall)
{
    return "printf \"md_count %d %d %d\\n\", sum(facet, " + wall + "), sum(edge md_e, sum(md_e.facet, " + wall + ") > 0), sum(vertex md_v, sum(md_v.facet, " + wall + ") > 0); "
        "foreach edge md_e where sum(md_e.facet, " + wall + ") > 0 do printf \"md_edge %.17g\\n\", md_e.length; "
        "foreach facet md_f where " + wall + " do printf \"md_facet %.17g\\n\", md_f.area; "
        "printf \"md_end\\n\"";
}
std::optional<MeshSamples> parseMeshSamples(const QString &text, QString *why)
{
    const auto fail = [why](const QString &w) { if (why) *why = w; return std::nullopt; };
    MeshSamples s; bool counted = false, ended = false;
    for (const auto &raw : text.split('\n')) {
        const auto line = raw.trimmed();
        if (!line.startsWith("md_")) continue;
        if (ended) return fail("The distribution listing has text after its end");
        const auto p = line.split(' ', Qt::SkipEmptyParts); bool a = false, b = false, c = false;
        if (p[0] == "md_count" && p.size() == 4 && !counted) {
            s.freeFacets = p[1].toInt(&a); s.freeEdges = p[2].toInt(&b); s.freeVertices = p[3].toInt(&c);
            if (!a || !b || !c) return fail("Invalid count line in the distribution listing");
            counted = true;
        } else if ((p[0] == "md_edge" || p[0] == "md_facet") && p.size() == 2) {
            double x = p[1].toDouble(&a);
            if (!a) {
                // The C library's spellings: nan, -nan, nan(ind), inf, -1.#IND.
                if (!p[1].contains("nan", Qt::CaseInsensitive) && !p[1].contains("inf", Qt::CaseInsensitive) && !p[1].contains('#')) return fail("Invalid value in the distribution listing");
                x = NAN;
            }
            (p[0] == "md_edge" ? s.lengths : s.areas) << x;
        } else if (p[0] == "md_end" && p.size() == 1) ended = true;
        else return fail("Unrecognized line in the distribution listing");
    }
    if (!ended || !counted) return fail("The distribution listing is incomplete");
    if (s.lengths.size() != s.freeEdges || s.areas.size() != s.freeFacets) return fail("The distribution listing disagrees with the engine's counts");
    return s;
}
QString binProblem(const QVector<double> &edges)
{
    if (edges.size() < 2 || edges.size() > kMaxBins + 1) return QString("Give 2 to %1 bin edges").arg(kMaxBins + 1);
    for (int i = 0; i < edges.size(); ++i) {
        if (!std::isfinite(edges[i])) return "Bin edges must be finite numbers";
        if (i > 0 && edges[i] <= edges[i - 1]) return "Bin edges must increase";
    }
    return {};
}
QVector<double> defaultBins(const QVector<double> &values, double factor, int bins)
{
    double most = 0; for (double x : values) if (std::isfinite(x)) most = std::max(most, x);
    const double shown = most * factor;
    if (!(shown > 0) || !std::isfinite(shown) || bins < 1) return {};
    const double power = std::pow(10.0, std::floor(std::log10(shown))); double top = 0;
    for (double f : {1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 8.0, 10.0, 15.0}) if (f * power / factor >= most) { top = f * power / factor; break; }
    QVector<double> edges; for (int i = 0; i <= bins; ++i) edges << top * i / bins;
    return binProblem(edges).isEmpty() ? edges : QVector<double>();
}
Histogram binValues(const QVector<double> &values, const QVector<double> &edges)
{
    Histogram h; h.edges = edges; if (!binProblem(edges).isEmpty()) return h;
    h.counts.fill(0, edges.size() - 1);
    for (double x : values) {
        if (!std::isfinite(x)) ++h.notFinite;
        else if (x < edges.first()) ++h.below;
        else if (x > edges.last()) ++h.above;
        else if (x == edges.last()) ++h.counts.last();
        else ++h.counts[int(std::upper_bound(edges.begin(), edges.end(), x) - edges.begin()) - 1];
    }
    return h;
}
SampleStatistics sampleStatistics(const QVector<double> &values)
{
    SampleStatistics s; double sum = 0;
    for (double x : values) if (std::isfinite(x)) { s.min = s.count ? std::min(s.min, x) : x; s.max = s.count ? std::max(s.max, x) : x; sum += x; ++s.count; }
    if (s.count) { s.sum = sum; s.mean = sum / s.count; }
    return s;
}
QJsonObject distributionJson(MeshSample kind, const MeshSamples &s, const Histogram &h)
{
    const bool edge = kind == MeshSample::FreeEdgeLength; const auto &values = s.values(kind); const auto t = sampleStatistics(values);
    const auto number = [](double x) { return std::isfinite(x) ? QJsonValue(x) : QJsonValue(QJsonValue::Null); };
    QJsonArray edges, counts; for (double x : h.edges) edges << x; for (int n : h.counts) counts << n;
    return {{"quantity", meshSampleName(kind)}, {"units", edge ? "model_length" : "model_length^2"}, {"selected", edge ? s.freeEdges : s.freeFacets},
        {"scope", QJsonObject{{"definition", QString(edge ? "edges of free facets; edges shared with a wall and fixed rims are included" : "free facets") + "; a facet is free when it is not fixed, not on a parametric boundary and not on an equality constraint"},
            {"free_facets", s.freeFacets}, {"free_edges", s.freeEdges}, {"free_vertices", s.freeVertices}}},
        {"bins", QJsonObject{{"edges", edges}, {"counts", counts}, {"rule", "each bin holds its lower edge and not its upper edge; the last bin holds both"}}},
        {"outliers", QJsonObject{{"below", h.below}, {"above", h.above}, {"not_finite", h.notFinite}, {"total", h.outliers()}}}, {"total", h.total()},
        {"statistics", QJsonObject{{"count", t.count}, {"min", number(t.min)}, {"max", number(t.max)}, {"mean", number(t.mean)}, {"sum", number(t.sum)}}}};
}
}
