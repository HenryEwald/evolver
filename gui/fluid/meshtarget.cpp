#include "meshtarget.h"
#include <QJsonArray>
#include <QSet>
#include <QStringList>

namespace Fluid {
namespace {
// One refinement splits every triangle into four.
constexpr qint64 kRefineFactor = 4;
QString exact(double x) { return QString::number(x, 'g', 17); }
const char *passName(Pass p) { return p == Pass::Yes ? "pass" : p == Pass::No ? "fail" : "unknown"; }
}
QString MeshTarget::problem() const
{
    if (rule == MeshRule::MaxFreeEdge && !(std::isfinite(maxEdge) && maxEdge > 0)) return "The maximum free-edge length must be positive";
    if (rule == MeshRule::MinFreeVertices && minVertices < 1) return "The minimum vertex count must be at least 1";
    if (facetCap < 1) return "The facet cap must be at least 1";
    return {};
}
std::optional<QString> meshWallCondition(const QJsonObject &state, QString *why)
{
    const auto fail = [why](const QString &w) { if (why) *why = w; return std::nullopt; };
    if (!state.value("model_present").toBool(true)) return fail("Load a model first");
    if (state.value("representation").toString() != "soapfilm") return fail("Mesh targets require a surface (soapfilm) model");
    const auto constraints = state.value("constraints"), boundaries = state.value("boundaries");
    if (!constraints.isArray() || !boundaries.isArray()) return fail("The engine did not publish its constraints; the free selection is unknown");
    bool ok = false;
    const auto counts = state.value("counts").toObject();
    const int declared = counts.value("constraints").toString().toInt(&ok);
    if (!ok || declared != constraints.toArray().size()) return fail("The published constraint list is incomplete; the free selection is unknown");
    const int bounds = counts.value("boundaries").toString().toInt(&ok);
    if (!ok || bounds != boundaries.toArray().size()) return fail("The published boundary list is incomplete; the free selection is unknown");
    QStringList terms{"fixed == 0"};
    for (const auto &v : constraints.toArray()) {
        const auto c = v.toObject();
        if (!c.value("nonnegative").isBool() || !c.value("nonpositive").isBool() || !c.value("global").isBool()) return fail("A constraint's kind is not published");
        if (c.value("nonnegative").toBool() || c.value("nonpositive").toBool() || c.value("global").toBool()) continue;
        const int number = c.value("number").toString().toInt(&ok);
        if (!ok) return fail("A constraint's number is not published");
        terms << "not on_constraint " + QString::number(number);
    }
    for (const auto &v : boundaries.toArray()) {
        const int number = v.toObject().value("number").toString().toInt(&ok);
        if (!ok) return fail("A boundary's number is not published");
        terms << "not on_boundary " + QString::number(number);
    }
    return terms.join(" and ");
}
QString meshMeasureCommand(const QString &wall, double tolerance)
{
    return "printf \"mt_energy %.17g %.17g %d %d\\n\", abs(gui_converge_previous - total_energy), " + exact(tolerance) + ", gui_converge_steps, breakflag; "
        "printf \"mt_facets %d %d\\n\", facet_count, sum(facet, " + wall + "); "
        "foreach edge mt_e where sum(mt_e.facet, " + wall + ") > 0 do printf \"mt_edge %d %.17g %d %d\\n\", mt_e.id, mt_e.length, mt_e.vertex[1].id, mt_e.vertex[2].id; "
        "printf \"mt_end\\n\"";
}
QString meshTargetCommand(const QString &wall, double tolerance, int maxSteps, const QString &more)
{
    return "{ gui_converge_previous := 0; gui_converge_steps := 0; do { gui_converge_previous := total_energy; 'g'; gui_converge_steps := gui_converge_steps + 1 } while (gui_converge_steps < "
        + QString::number(maxSteps) + " and abs(gui_converge_previous - total_energy) > " + exact(tolerance) + " and breakflag == 0); "
        + meshMeasureCommand(wall, tolerance) + (more.isEmpty() ? QString() : "; " + more) + " }";
}
std::optional<MeshMeasure> parseMeshMeasure(const QString &text, QString *why)
{
    const auto fail = [why](const QString &w) { if (why) *why = w; return std::nullopt; };
    MeshMeasure m; QSet<QString> vertices; bool energy = false, facets = false, ended = false;
    for (const auto &raw : text.split('\n')) {
        const auto line = raw.trimmed();
        if (!line.startsWith("mt_")) continue;      // iteration output
        if (ended) return fail("The mesh listing has text after its end");
        const auto p = line.split(' ', Qt::SkipEmptyParts);
        bool a = false, b = false, c = false, d = false;
        if (p[0] == "mt_energy" && p.size() == 5 && !energy) {
            m.energyChange = p[1].toDouble(&a); m.tolerance = p[2].toDouble(&b); m.steps = p[3].toInt(&c); m.stopped = p[4].toInt(&d) != 0;
            if (!b || !c || !d) return fail("Invalid energy line in the mesh listing");
            if (!a) m.energyChange = NAN;           // the engine printed nan or inf
            energy = true;
        } else if (p[0] == "mt_facets" && p.size() == 3 && !facets) {
            m.facets = p[1].toInt(&a); m.freeFacets = p[2].toInt(&b);
            if (!a || !b) return fail("Invalid facet line in the mesh listing");
            facets = true;
        } else if (p[0] == "mt_edge" && p.size() == 5) {
            const double length = p[2].toDouble(&a);
            if (!a || !std::isfinite(length) || length < 0) return fail("Non-finite length at free edge " + p[1]);
            // The first edge in engine order wins ties, so repeated reads agree.
            if (m.freeEdges == 0 || length > m.maxEdge) { m.maxEdge = length; m.maxEdgeText = p[2]; m.longestEdge = p[1]; }
            ++m.freeEdges; vertices.insert(p[3]); vertices.insert(p[4]);
        } else if (p[0] == "mt_end" && p.size() == 1) ended = true;
        else return fail("Unrecognized line in the mesh listing");
    }
    if (!ended || !energy || !facets) return fail("The mesh listing is incomplete");
    if ((m.freeFacets == 0) != (m.freeEdges == 0)) return fail("The mesh listing's free facets and free edges disagree");
    m.freeVertices = int(vertices.size());
    return m;
}
MeshVerdict judgeMesh(const MeshTarget &t, const MeshMeasure &m)
{
    MeshVerdict v;
    if (const auto why = t.problem(); !why.isEmpty()) { v.outcome = "unknown"; v.cause = "invalid_target"; v.reason = why + "."; return v; }
    if (!m.stopped && std::isfinite(m.energyChange) && std::isfinite(m.tolerance)) v.energy = m.energyChange <= m.tolerance ? Pass::Yes : Pass::No;
    v.withinCap = m.facets <= t.facetCap ? Pass::Yes : Pass::No;
    if (m.freeEdges == 0) {
        v.outcome = "unknown"; v.cause = "empty_selection"; v.reason = "The model has no free facets, so the mesh target cannot be checked.";
        return v;
    }
    v.resolution = (t.rule == MeshRule::MaxFreeEdge ? m.maxEdge <= t.maxEdge : m.freeVertices >= t.minVertices) ? Pass::Yes : Pass::No;
    v.capBlocksRefinement = v.resolution == Pass::No && kRefineFactor * m.facets > t.facetCap;
    v.outcome = "incomplete";
    if (v.withinCap == Pass::No) { v.cause = "facet_cap"; v.reason = QString("The mesh has %1 facets, over the cap of %2.").arg(m.facets).arg(t.facetCap); }
    else if (v.capBlocksRefinement) { v.cause = "facet_cap"; v.reason = "Refining again would exceed the facet cap."; }
    else if (m.stopped) { v.cause = "stopped"; v.reason = "The relaxation was stopped."; }
    else if (v.energy != Pass::Yes) { v.cause = "energy"; v.reason = "The energy has not converged."; }
    else if (v.resolution == Pass::No) { v.cause = "resolution"; v.reason = "The mesh is too coarse. Refine it and check again."; }
    else { v.outcome = "complete"; v.reason = "The energy and the mesh target both pass."; }
    return v;
}
QJsonObject meshTargetJson(const MeshTarget &t, const MeshMeasure &m, const MeshVerdict &v)
{
    const bool edge = t.rule == MeshRule::MaxFreeEdge, empty = m.freeEdges == 0;
    const QJsonValue none(QJsonValue::Null);
    return {{"outcome", v.outcome}, {"cause", v.cause}, {"reason", v.reason},
        {"resolution", QJsonObject{{"rule", edge ? "max_free_edge" : "min_free_vertices"}, {"result", passName(v.resolution)}, {"units", edge ? "model_length" : "1"},
            {"actual", empty ? none : edge ? QJsonValue(m.maxEdgeText) : QJsonValue(m.freeVertices)},
            {"requested", edge ? QJsonValue(exact(t.maxEdge)) : QJsonValue(t.minVertices)}}},
        {"facet_cap", QJsonObject{{"role", "budget"}, {"result", passName(v.withinCap)}, {"facets", m.facets}, {"cap", t.facetCap}, {"blocks_refinement", v.capBlocksRefinement}}},
        {"energy", QJsonObject{{"result", passName(v.energy)}, {"change", std::isfinite(m.energyChange) ? QJsonValue(exact(m.energyChange)) : none},
            {"tolerance", exact(m.tolerance)}, {"steps", m.steps}, {"criterion", "absolute energy change of the last step; not mesh convergence"}}},
        {"selection", QJsonObject{{"free_facets", m.freeFacets}, {"free_edges", m.freeEdges}, {"free_vertices", m.freeVertices}, {"longest_edge", empty ? none : QJsonValue(m.longestEdge)},
            {"definition", "facets that are not fixed, on a parametric boundary or on an equality constraint; their edges and end points, contact lines and fixed rims included"}}}};
}
}
