#include "meshcleanup.h"
#include "meshtarget.h"
#include <QJsonArray>
#include <QMap>
#include <QStringList>
#include <algorithm>
#include <array>
#include <limits>

namespace Fluid {
namespace {
constexpr double kDegrees = 180 / 3.14159265358979323846;
template<class T> QHash<qint64, int> indexById(const QVector<T> &items)
{
    QHash<qint64, int> out; out.reserve(items.size());
    for (int i = 0; i < items.size(); ++i) out.insert(items[i].id, i);
    return out;
}
QVector<QVector<int>> facetsOfEdges(const CleanMesh &m, const QHash<qint64, int> &edge)
{
    QVector<QVector<int>> out(m.edges.size());
    for (int f = 0; f < m.facets.size(); ++f) for (const auto e : m.facets[f].e) out[edge.value(e)] << f;
    return out;
}
// Smallest angle in degrees, from the engine's lengths and area.
double smallestAngle(const CleanMesh &m, const CleanMesh::Facet &f, const QHash<qint64, int> &edge)
{
    std::array<double, 3> l; for (int k = 0; k < 3; ++k) l[k] = m.edges[edge.value(f.e[k])].length;
    std::sort(l.begin(), l.end());
    const double product = l[1] * l[2];
    return product > 0 ? std::asin(std::clamp(2 * f.area / product, 0.0, 1.0)) * kDegrees : 0;
}
std::array<double, 3> normal(const CleanMesh &m, const CleanMesh::Facet &f, const QHash<qint64, int> &vertex)
{
    const auto *a = m.vertices[vertex.value(f.v[0])].p, *b = m.vertices[vertex.value(f.v[1])].p, *c = m.vertices[vertex.value(f.v[2])].p;
    const double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, w[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    return {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
}
// Signed edges left over when each body's oriented facets are added up. It is
// zero around a closed body and names the open rim otherwise.
QMap<QPair<qint64, qint64>, int> bodyRims(const CleanMesh &m, const QHash<qint64, int> &edge)
{
    QMap<QPair<qint64, qint64>, int> sum;
    for (const auto &f : m.facets) for (int k = 0; k < 3; ++k) {
        const auto &e = m.edges[edge.value(f.e[k])];
        int sign = 0;
        for (int j = 0; j < 3; ++j) {
            if (f.v[j] == e.v[0] && f.v[(j + 1) % 3] == e.v[1]) sign = 1;
            if (f.v[j] == e.v[1] && f.v[(j + 1) % 3] == e.v[0]) sign = -1;
        }
        if (f.front) sum[{f.front, e.id}] += sign;
        if (f.back) sum[{f.back, e.id}] -= sign;
    }
    for (auto i = sum.begin(); i != sum.end();) i = i.value() == 0 ? sum.erase(i) : std::next(i);
    return sum;
}
double relative(double value, double target) { return std::abs(value - target) / (target != 0 ? std::abs(target) : 1); }
bool sameTargets(const CleanMesh &a, const CleanMesh &b)
{
    return std::equal(a.quantities.begin(), a.quantities.end(), b.quantities.begin(), b.quantities.end(), [](const auto &x, const auto &y) { return x.name == y.name && x.target == y.target; });
}
QString text(double x) { return QString::number(x, 'g', 6); }
}
QString CleanupRule::problem() const
{
    if (std::isnan(shortEdge) && std::isnan(poorAngle)) return "Give a short-edge length, a poor-triangle angle or both";
    if (!std::isnan(shortEdge) && !(std::isfinite(shortEdge) && shortEdge > 0)) return "The short-edge length must be positive";
    if (!std::isnan(poorAngle) && !(poorAngle > 0 && poorAngle < 60)) return "The poor-triangle angle must be between 0 and 60 degrees";
    if (!collapse && !swap) return "Approve at least one operation";
    if (!(collapse && !std::isnan(shortEdge)) && !(swap && !std::isnan(poorAngle))) return "Collapse needs a short-edge length and swap needs a poor-triangle angle";
    if (!(std::isfinite(volumeTolerance) && volumeTolerance > 0 && std::isfinite(constraintTolerance) && constraintTolerance > 0)) return "The tolerances must be positive";
    return {};
}
QString convergenceReset(const QJsonObject &state)
{
    static const QStringList names{"fluid_relax_converged", "fluid_window_count", "gui_converge_steps"};
    QString out;
    for (const auto &v : state.value("parameters").toArray()) {
        const auto name = v.toObject().value("name").toString();
        if (names.contains(name)) out += "; " + name + " := 0";
    }
    return out;
}
// The snapshot budget can end the quantity list early. The count includes deleted
// slots, which are never listed, so a shorter list is complete only if nothing was cut.
static bool allQuantitiesListed(const QJsonObject &state)
{
    const auto counts = state.value("counts").toObject(); const auto listed = state.value("quantities").toArray().size(); bool ok = false;
    const auto declared = counts.value("quantities").toString().toLongLong(&ok);
    return ok && (declared == listed || (declared > listed && state.value("detail_truncated").isBool() && !state.value("detail_truncated").toBool()));
}
std::optional<CleanModel> cleanModel(const QJsonObject &state, QString *why)
{
    const auto fail = [why](const QString &w) { if (why) *why = w; return std::nullopt; };
    CleanModel m;
    const auto free = meshWallCondition(state, why);   // also checks that both lists are complete
    if (!free) return std::nullopt;
    m.freeFacet = *free;
    if (state.value("model_type").toString() != "linear") return fail("Mesh cleanup requires a linear model");
    if (state.value("space_dimension").toString() != "3") return fail("Mesh cleanup requires three space dimensions");
    const auto caps = state.value("capabilities").toObject();
    if (!caps.value("torus").isBool() || !caps.value("symmetry_group").isBool()) return fail("The engine did not publish whether the model is periodic");
    if (caps.value("torus").toBool() || caps.value("symmetry_group").toBool()) return fail("Mesh cleanup does not support periodic or symmetry-group models");
    for (const auto &v : state.value("constraints").toArray()) {
        const auto c = v.toObject();
        m.constraints << CleanConstraint{c.value("number").toString().toInt(), c.value("nonnegative").toBool(), c.value("nonpositive").toBool(), c.value("global").toBool()};
    }
    for (const auto &v : state.value("boundaries").toArray()) m.boundaries << v.toObject().value("number").toString().toInt();
    if (!state.value("quantities").isArray()) return fail("The engine did not publish its quantities");
    if (!allQuantitiesListed(state)) return fail("The published quantity list is incomplete; a fixed quantity could be missed");
    for (const auto &v : state.value("quantities").toArray()) if (v.toObject().value("kind").toString() == "fixed") m.fixedQuantities << v.toObject().value("name").toString();
    m.invalidate = convergenceReset(state);
    return m;
}
QString cleanListCommand(const CleanModel &m)
{
    QStringList held{"mc_e.fixed != 0"};
    for (const auto &c : m.constraints) if (c.global || (!c.nonnegative && !c.nonpositive)) held << "mc_e.on_constraint " + QString::number(c.number);
    for (const int b : m.boundaries) held << "mc_e.on_boundary " + QString::number(b);
    QString out = "{ recalc; printf \"mc_begin %.17g\\n\", total_energy; "
                  "foreach vertex mc_v do printf \"mc_v %d %.17g %.17g %.17g %d\\n\", mc_v.id, mc_v.x, mc_v.y, mc_v.z, mc_v.fixed != 0; ";
    for (const auto &c : m.constraints) {
        const auto n = QString::number(c.number);
        out += "foreach vertex mc_v" + (c.global ? QString() : " where mc_v.on_constraint " + n) + " do printf \"mc_c %d " + n + " %.17g %d\\n\", mc_v.id, mc_v.value_of_constraint " + n + ", mc_v.hit_constraint " + n + "; ";
    }
    for (const int b : m.boundaries) out += "foreach vertex mc_v where mc_v.on_boundary " + QString::number(b) + " do printf \"mc_b %d " + QString::number(b) + "\\n\", mc_v.id; ";
    out += "foreach edge mc_e do printf \"mc_e %d %d %d %.17g %d\\n\", mc_e.id, mc_e.vertex[1].id, mc_e.vertex[2].id, mc_e.length, (" + held.join(" or ") + "); "
           "foreach facet mc_f do printf \"mc_f %d %d %d %d %d %d %d %d %d %.17g\\n\", mc_f.id, mc_f.vertex[1].id, mc_f.vertex[2].id, mc_f.vertex[3].id, "
           "abs(mc_f.edge[1].id), abs(mc_f.edge[2].id), abs(mc_f.edge[3].id), mc_f.frontbody, mc_f.backbody, mc_f.area; "
           "foreach facet where " + m.freeFacet + " do printf \"mc_w %d\\n\", id; "
           "foreach body mc_o do printf \"mc_o %d %.17g %d %.17g %.17g\\n\", mc_o.id, mc_o.volume, mc_o.volfixed != 0, mc_o.target, mc_o.volconst; ";
    for (const auto &q : m.fixedQuantities) out += "printf \"mc_q " + q + " %.17g %.17g\\n\", " + q + ".value, " + q + ".target; ";
    return out + "printf \"mc_end\\n\" }";
}
std::optional<CleanMesh> parseCleanMesh(const QString &listing, const CleanModel &model, QString *why)
{
    const auto fail = [why](const QString &w) { if (why) *why = w; return std::nullopt; };
    CleanMesh m; bool begun = false, ended = false, good = true;
    QHash<qint64, int> vertex, edge, facet; QHash<int, CleanConstraint> kinds;
    for (const auto &c : model.constraints) kinds.insert(c.number, c);
    for (const auto &raw : listing.split('\n')) {
        const auto line = raw.trimmed();
        if (!line.startsWith("mc_")) continue;
        if (ended) return fail("The mesh listing has text after its end");
        const auto p = line.split(' ', Qt::SkipEmptyParts); const auto &tag = p[0];
        const auto real = [&](int i) { bool ok; const double x = p[i].toDouble(&ok); good = good && ok && std::isfinite(x); return x; };
        const auto whole = [&](int i) { bool ok; const qint64 x = p[i].toLongLong(&ok); good = good && ok; return x; };
        if (tag == "mc_begin" && p.size() == 2 && !begun) { m.energy = real(1); begun = true; }
        else if (!begun) return fail("The mesh listing has no beginning");
        else if (tag == "mc_v" && p.size() == 6) {
            CleanMesh::Vertex v; v.id = whole(1); for (int k = 0; k < 3; ++k) v.p[k] = real(2 + k);
            v.fixed = v.isProtected = whole(5) != 0; vertex.insert(v.id, int(m.vertices.size())); m.vertices << v;
        } else if (tag == "mc_c" && p.size() == 5) {
            const int at = vertex.value(whole(1), -1), number = int(whole(2)); const double value = real(3); const bool hit = whole(4) != 0;
            if (at < 0 || !kinds.contains(number)) return fail("The mesh listing names an unknown constraint or vertex");
            const auto &c = kinds[number]; auto &v = m.vertices[at]; v.on << number;
            if (c.global || (!c.nonnegative && !c.nonpositive)) v.isProtected = true;
            else if (hit) v.isProtected = true;
            if (hit && (c.nonnegative || c.nonpositive)) v.hits << number;
            m.violation = std::max(m.violation, c.nonnegative ? -value : c.nonpositive ? value : std::abs(value));
        } else if (tag == "mc_b" && p.size() == 3) {
            const int at = vertex.value(whole(1), -1), number = int(whole(2)); if (at < 0 || !model.boundaries.contains(number)) return fail("The mesh listing names an unknown boundary or vertex");
            m.vertices[at].isProtected = true; m.vertices[at].boundaries << number;
        } else if (tag == "mc_e" && p.size() == 6) {
            CleanMesh::Edge e; e.id = whole(1); e.v[0] = whole(2); e.v[1] = whole(3); e.length = real(4); e.isProtected = whole(5) != 0;
            if (!vertex.contains(e.v[0]) || !vertex.contains(e.v[1])) return fail("An edge in the mesh listing has an unknown vertex");
            edge.insert(e.id, int(m.edges.size())); m.edges << e;
        } else if (tag == "mc_f" && p.size() == 11) {
            CleanMesh::Facet f; f.id = whole(1);
            for (int k = 0; k < 3; ++k) { f.v[k] = whole(2 + k); f.e[k] = whole(5 + k); if (!vertex.contains(f.v[k]) || !edge.contains(f.e[k])) return fail("A facet in the mesh listing has an unknown vertex or edge"); }
            f.front = whole(8); f.back = whole(9); f.area = real(10); facet.insert(f.id, int(m.facets.size())); m.facets << f;
        } else if (tag == "mc_w" && p.size() == 2) {
            const int at = facet.value(whole(1), -1); if (at < 0) return fail("The mesh listing names an unknown facet");
            m.facets[at].free = true;
        } else if (tag == "mc_o" && p.size() == 6) { CleanMesh::Body b; b.id = whole(1); b.volume = real(2); b.fixed = whole(3) != 0; b.target = b.fixed ? real(4) : 0; b.offset = real(5); m.bodies << b; }
        else if (tag == "mc_q" && p.size() == 4) m.quantities << CleanMesh::Quantity{p[1], real(2), real(3)};
        else if (tag == "mc_end" && p.size() == 1) ended = true;
        else return fail("Unrecognized line in the mesh listing");
        if (!good) return fail("Invalid number in the mesh listing: " + line.left(80));
    }
    if (!begun || !ended || m.quantities.size() != model.fixedQuantities.size()) return fail("The mesh listing is incomplete");
    return m;
}
CleanupMetric cleanupMetric(const CleanMesh &m, const CleanupRule &rule)
{
    CleanupMetric out; const auto edge = indexById(m.edges); QSet<qint64> seen;
    for (const auto &f : m.facets) if (f.free) {
        const double angle = smallestAngle(m, f, edge);
        if (std::isnan(out.minAngle) || angle < out.minAngle) out.minAngle = angle;
        if (angle < rule.poorAngle) ++out.poorTriangles;
        for (const auto id : f.e) {
            if (seen.contains(id)) continue;
            seen.insert(id); const double length = m.edges[edge.value(id)].length;
            if (std::isnan(out.shortestEdge) || length < out.shortestEdge) out.shortestEdge = length;
            if (length < rule.shortEdge) ++out.shortEdges;
        }
    }
    return out;
}
QVector<int> cleanupCandidates(const CleanMesh &m, const CleanupRule &rule, CleanupOp op, const QSet<int> &rejected, int limit)
{
    if (op == CleanupOp::Collapse ? !rule.collapse || std::isnan(rule.shortEdge) : !rule.swap || std::isnan(rule.poorAngle)) return {};
    const auto vertex = indexById(m.vertices), edge = indexById(m.edges); const auto facets = facetsOfEdges(m, edge);
    QVector<QSet<int>> near(m.vertices.size()); QVector<bool> interior(m.vertices.size());
    for (int i = 0; i < m.vertices.size(); ++i) interior[i] = !m.vertices[i].isProtected;
    const auto usable = [&](int i) { return !m.edges[i].isProtected && facets[i].size() == 2 && m.facets[facets[i][0]].free && m.facets[facets[i][1]].free; };
    for (int i = 0; i < m.edges.size(); ++i) {
        const int a = vertex.value(m.edges[i].v[0]), b = vertex.value(m.edges[i].v[1]);
        near[a].insert(b); near[b].insert(a);
        if (!usable(i)) interior[a] = interior[b] = false;
    }
    const auto opposite = [&](int i, int f) { for (const auto v : m.facets[f].v) if (v != m.edges[i].v[0] && v != m.edges[i].v[1]) return vertex.value(v); return -1; };
    QVector<QPair<double, int>> order;
    for (int i = 0; i < m.edges.size(); ++i) {
        if (rejected.contains(i) || !usable(i)) continue;
        const auto &e = m.edges[i]; const int a = vertex.value(e.v[0]), b = vertex.value(e.v[1]), c = opposite(i, facets[i][0]), d = opposite(i, facets[i][1]);
        if (a == b || c < 0 || d < 0 || c == d) continue;
        if (op == CleanupOp::Collapse) {
            if (!(e.length < rule.shortEdge) || !interior[a] || !interior[b]) continue;
            // A third common neighbour would leave two facets on the same vertices.
            auto common = near[a]; common.intersect(near[b]);
            if (common.size() == 2) order << qMakePair(e.length, i);
        } else {
            // A swap changes the edges at all four corners.
            const auto held = [&](int v) { return m.vertices[v].isProtected; };
            if (near[c].contains(d) || held(a) || held(b) || held(c) || held(d)) continue;
            double worst = 180, cosines = 0;
            for (const int f : facets[i]) {
                worst = std::min(worst, smallestAngle(m, m.facets[f], edge));
                double product = 1, squares = -e.length * e.length;
                for (const auto id : m.facets[f].e) if (id != e.id) { const double l = m.edges[edge.value(id)].length; product *= l; squares += l * l; }
                cosines += product > 0 ? squares / product : 0;
            }
            // The engine's own equiangulation test; it repeats it before swapping.
            if (worst < rule.poorAngle && cosines < -0.001) order << qMakePair(worst, i);
        }
    }
    std::sort(order.begin(), order.end());
    QVector<int> out; QSet<int> claimed;
    for (const auto &[key, i] : order) {
        if (out.size() >= limit) break;
        const int a = vertex.value(m.edges[i].v[0]), b = vertex.value(m.edges[i].v[1]);
        QSet<int> region{a, b, opposite(i, facets[i][0]), opposite(i, facets[i][1])};
        if (op == CleanupOp::Collapse) region.unite(near[a]).unite(near[b]);
        if (claimed.intersects(region)) continue;
        claimed.unite(region); out << i;
    }
    return out;
}
QString cleanupCommand(const CleanMesh &m, CleanupOp op, const QVector<int> &edges)
{
    QStringList out;
    for (const int i : edges) out << QString(op == CleanupOp::Collapse ? "delete" : "equiangulate") + " edge[" + QString::number(m.edges[i].id) + "]";
    return "{ " + out.join("; ") + " }";
}
double cleanVolumeError(const CleanMesh &m, const CleanMesh &first)
{
    double worst = 0; const auto was = indexById(first.bodies);
    for (const auto &b : m.bodies) {
        if (b.fixed) worst = std::max(worst, relative(b.volume, b.target));
        else if (was.contains(b.id)) worst = std::max(worst, relative(b.volume, first.bodies[was.value(b.id)].volume));
        else return INFINITY;   // no baseline to compare with
    }
    for (const auto &q : m.quantities) worst = std::max(worst, relative(q.value, q.target));
    return worst;
}
void followBodies(CleanMesh &first, const CleanMesh &saved, const CleanMesh &restored)
{
    const auto at = indexById(saved.bodies);
    for (auto &b : first.bodies) if (const int i = at.value(b.id, -1); i >= 0 && i < restored.bodies.size()) b.id = restored.bodies[i].id;
}
QString cleanToleranceProblem(const CleanMesh &m, const CleanMesh &first, const CleanupRule &rule)
{
    if (const double v = cleanVolumeError(m, first); !(v <= rule.volumeTolerance)) return "Volume or fixed-quantity error " + text(v) + " exceeds " + text(rule.volumeTolerance);
    if (!(m.violation <= rule.constraintTolerance)) return "Constraint error " + text(m.violation) + " exceeds " + text(rule.constraintTolerance);
    return {};
}
CleanupVerdict judgeCleanup(const CleanMesh &before, const CleanMesh &after, const CleanMesh &first, const CleanupRule &rule)
{
    const auto no = [](const char *cause, const QString &reason) { return CleanupVerdict{false, cause, reason}; };
    const auto v0 = indexById(before.vertices), v1 = indexById(after.vertices), e0 = indexById(before.edges), e1 = indexById(after.edges), f0 = indexById(before.facets);
    const auto euler = [](const CleanMesh &m) { return m.vertices.size() - m.edges.size() + m.facets.size(); };
    if (euler(before) != euler(after)) return no("topology", "The Euler characteristic changed");
    for (const auto &v : before.vertices) if (v.isProtected) {
        const int at = v1.value(v.id, -1);
        if (at < 0 || !std::equal(v.p, v.p + 3, after.vertices[at].p) || v.fixed != after.vertices[at].fixed || v.hits != after.vertices[at].hits || v.boundaries != after.vertices[at].boundaries) return no("protected", "Protected vertex " + QString::number(v.id) + " changed");
    }
    for (const auto &e : before.edges) if (e.isProtected) {
        const int at = e1.value(e.id, -1);
        if (at < 0 || !after.edges[at].isProtected || !std::equal(e.v, e.v + 2, after.edges[at].v)) return no("protected", "Protected edge " + QString::number(e.id) + " changed");
    }
    for (const auto &v : after.vertices) {
        const int at = v0.value(v.id, -1);
        if (at < 0) return no("topology", "A new vertex appeared");
        if (before.vertices[at].on != v.on || before.vertices[at].boundaries != v.boundaries || before.vertices[at].fixed != v.fixed) return no("constraints", "The constraints of vertex " + QString::number(v.id) + " changed");
    }
    for (const auto &e : after.edges) {
        const int at = e0.value(e.id, -1);
        if (at < 0) return no("topology", "A new edge appeared");
        if (before.edges[at].isProtected != e.isProtected) return no("constraints", "The constraints of edge " + QString::number(e.id) + " changed");
    }
    if (before.bodies.size() != after.bodies.size()) return no("bodies", "The number of bodies changed");
    for (int i = 0; i < before.bodies.size(); ++i) {
        const auto &a = before.bodies[i], &b = after.bodies[i];
        if (a.id != b.id || a.fixed != b.fixed || a.target != b.target || a.offset != b.offset) return no("bodies", "Body " + QString::number(a.id) + ", its target volume or its volume offset changed");
    }
    if (!sameTargets(before, after)) return no("constraints", "A fixed quantity or its target changed");
    QSet<qint64> kept;
    for (const auto &f : after.facets) {
        const int at = f0.value(f.id, -1);
        if (at < 0) return no("topology", "A new facet appeared");
        const auto &old = before.facets[at]; kept.insert(f.id);
        if (f.front != old.front || f.back != old.back) return no("bodies", "Facet " + QString::number(f.id) + " changed its bodies");
        if (f.free != old.free) return no("constraints", "Facet " + QString::number(f.id) + " changed its constraints");
        const auto n0 = normal(before, old, v0), n1 = normal(after, f, v1);
        if (!(f.area > 0) || !(n0[0] * n1[0] + n0[1] * n1[1] + n0[2] * n1[2] > 0)) return no("orientation", "Facet " + QString::number(f.id) + " was inverted or has no area");
    }
    for (const auto &f : before.facets) if (!f.free && !kept.contains(f.id)) return no("protected", "Constrained facet " + QString::number(f.id) + " was removed");
    if (bodyRims(before, e0) != bodyRims(after, e1)) return no("bodies", "The oriented facets of a body no longer match");
    if (const auto why = cleanToleranceProblem(after, first, rule); !why.isEmpty()) return no("tolerance", why);
    const auto a = cleanupMetric(before, rule), b = cleanupMetric(after, rule);
    const auto counts = QString("%1 short edges and %2 poor triangles, before %3 and %4").arg(b.shortEdges).arg(b.poorTriangles).arg(a.shortEdges).arg(a.poorTriangles);
    if (b.total() >= a.total() || b.shortEdges > a.shortEdges || b.poorTriangles > a.poorTriangles) return no("metric", "The mesh did not improve: " + counts);
    if (b.minAngle < a.minAngle) return no("metric", "The smallest angle fell from " + text(a.minAngle) + " to " + text(b.minAngle) + " degrees");
    return {true, {}, "Improved: " + counts};
}
bool unchangedMesh(const CleanMesh &before, const CleanMesh &after, const CleanMesh &first, const CleanupRule &rule)
{
    return identicalMesh(before, after) && restoreProblem(before, after).isEmpty() && cleanToleranceProblem(after, first, rule).isEmpty();
}
bool identicalMesh(const CleanMesh &a, const CleanMesh &b)
{
    return std::equal(a.vertices.begin(), a.vertices.end(), b.vertices.begin(), b.vertices.end(), [](const auto &x, const auto &y) { return x.id == y.id && std::equal(x.p, x.p + 3, y.p) && x.fixed == y.fixed && x.on == y.on && x.hits == y.hits && x.boundaries == y.boundaries; })
        && std::equal(a.edges.begin(), a.edges.end(), b.edges.begin(), b.edges.end(), [](const auto &x, const auto &y) { return x.id == y.id && std::equal(x.v, x.v + 2, y.v) && x.isProtected == y.isProtected; })
        && std::equal(a.facets.begin(), a.facets.end(), b.facets.begin(), b.facets.end(), [](const auto &x, const auto &y) { return x.id == y.id && std::equal(x.v, x.v + 3, y.v) && std::equal(x.e, x.e + 3, y.e) && x.front == y.front && x.back == y.back && x.free == y.free; })
        && std::equal(a.bodies.begin(), a.bodies.end(), b.bodies.begin(), b.bodies.end(), [](const auto &x, const auto &y) { return x.id == y.id && x.fixed == y.fixed && x.target == y.target && x.offset == y.offset; })
        && sameTargets(a, b);
}
QString restoreProblem(const CleanMesh &a, const CleanMesh &b)
{
    if (a.vertices.size() != b.vertices.size() || a.edges.size() != b.edges.size() || a.facets.size() != b.facets.size() || a.bodies.size() != b.bodies.size() || a.quantities.size() != b.quantities.size()) return "The restored element counts differ from the checkpoint";
    // Lengths are judged against the mesh's own size, which a translation keeps,
    // plus the roundoff of the coordinates. Half the longest side is never more
    // than the largest coordinate, so neither limit exceeds that of the extent.
    constexpr double kRoundoff = 4 * std::numeric_limits<double>::epsilon();
    double extent = 0, half = 0, area = 0;
    for (int k = 0; k < 3; ++k) {
        double low = INFINITY, high = -INFINITY;
        for (const auto &v : a.vertices) { low = std::min(low, v.p[k]); high = std::max(high, v.p[k]); extent = std::max(extent, std::abs(v.p[k])); }
        if (high > low) half = std::max(half, high / 2 - low / 2);
    }
    for (const auto &f : a.facets) area += f.area;
    for (int i = 0; i < a.vertices.size(); ++i) {
        const auto &x = a.vertices[i], &y = b.vertices[i];
        for (int k = 0; k < 3; ++k) if (!(std::abs(x.p[k] - y.p[k]) <= std::min(1e-12 * extent, 1e-12 * half + kRoundoff * std::abs(x.p[k])))) return "Restored vertex " + QString::number(i + 1) + " is not at its checkpoint position";
        if (x.fixed != y.fixed || x.on != y.on || x.boundaries != y.boundaries) return "Restored vertex " + QString::number(i + 1) + " has other constraints";
        if (x.hits != y.hits) return "Restored vertex " + QString::number(i + 1) + " touches other one-sided constraints";
    }
    const auto va = indexById(a.vertices), vb = indexById(b.vertices), ea = indexById(a.edges), eb = indexById(b.edges), ba = indexById(a.bodies), bb = indexById(b.bodies);
    for (int i = 0; i < a.edges.size(); ++i) {
        const auto &x = a.edges[i], &y = b.edges[i];
        if (va.value(x.v[0]) != vb.value(y.v[0]) || va.value(x.v[1]) != vb.value(y.v[1]) || x.isProtected != y.isProtected) return "Restored edge " + QString::number(i + 1) + " differs from the checkpoint";
    }
    for (int i = 0; i < a.facets.size(); ++i) {
        const auto &x = a.facets[i], &y = b.facets[i];
        bool same = x.free == y.free && ba.value(x.front, -1) == bb.value(y.front, -1) && ba.value(x.back, -1) == bb.value(y.back, -1);
        for (int k = 0; k < 3; ++k) same = same && va.value(x.v[k]) == vb.value(y.v[k]) && ea.value(x.e[k]) == eb.value(y.e[k]);
        if (!same) return "Restored facet " + QString::number(i + 1) + " differs from the checkpoint";
    }
    const auto close = [](double x, double y, double scale) { return std::abs(x - y) <= 1e-9 * std::max(std::abs(x), scale); };
    const auto volumeLimit = [&](double v) { return std::min(1e-9 * std::max(std::abs(v), extent * area), 1e-9 * std::max(std::abs(v), half * area) + kRoundoff * extent * area); };
    for (int i = 0; i < a.bodies.size(); ++i) {
        const auto &x = a.bodies[i], &y = b.bodies[i];
        if (!(std::abs(x.offset - y.offset) <= kRoundoff * std::abs(x.offset))) return "Restored body " + QString::number(i + 1) + " has another volume offset";
        if (x.fixed != y.fixed || !close(x.target, y.target, 0) || !(std::abs(x.volume - y.volume) <= volumeLimit(x.volume))) return "Restored body " + QString::number(i + 1) + " has another volume or target";
    }
    for (int i = 0; i < a.quantities.size(); ++i) if (a.quantities[i].name != b.quantities[i].name || !close(a.quantities[i].target, b.quantities[i].target, 0) || !close(a.quantities[i].value, b.quantities[i].value, std::abs(a.quantities[i].target))) return "Restored quantity " + a.quantities[i].name + " differs from the checkpoint";
    if (!close(a.energy, b.energy, area)) return "The restored energy differs from the checkpoint";
    return {};
}
QJsonObject cleanupMetricJson(const CleanMesh &m, const CleanMesh &first, const CleanupRule &rule)
{
    const auto q = cleanupMetric(m, rule); const QJsonValue none(QJsonValue::Null);
    const auto exact = [&](double x) { return std::isfinite(x) ? QJsonValue(QString::number(x, 'g', 17)) : none; };
    return {{"short_edges", std::isnan(rule.shortEdge) ? none : QJsonValue(q.shortEdges)}, {"poor_triangles", std::isnan(rule.poorAngle) ? none : QJsonValue(q.poorTriangles)},
        {"shortest_free_edge", exact(q.shortestEdge)}, {"smallest_free_angle_deg", exact(q.minAngle)}, {"facets", m.facets.size()}, {"energy", exact(m.energy)},
        {"volume_error", exact(cleanVolumeError(m, first))}, {"constraint_error", exact(m.violation)}};
}
}
