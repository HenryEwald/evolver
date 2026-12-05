#include "junctionchecks.h"
#include "constraintrole.h"
#include "evaluator.h"
#include "vecmath.h"
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>
namespace Fluid {
QString MaterialJunction::label() const { return name[0] + " / " + name[1] + " / " + name[2]; }

double declaredPrecision(const QString &expression, double value)
{
    // Only a plain decimal literal declares its own precision: half a unit in
    // its last written digit, scaled by any exponent.
    static const QRegularExpression literal("^\\s*[+-]?(\\d*)(?:\\.(\\d*))?(?:[eE]([+-]?\\d+))?\\s*$");
    const auto m = literal.match(expression);
    if (m.hasMatch() && (!m.captured(1).isEmpty() || !m.captured(2).isEmpty())) {
        const int decimals = m.captured(2).size();
        const int exponent = m.captured(3).isEmpty() ? 0 : m.captured(3).toInt();
        return 0.5 * std::pow(10.0, exponent - decimals);
    }
    return std::isfinite(value) ? 1e-12 * std::fabs(value) : 0;
}

namespace {
struct Phase { Id fluid; QString name; };
FluidDesign withOverrides(const FluidDesign &d, const QMap<QString, QString> &overrides)
{
    if (overrides.isEmpty()) return d;
    auto copy = d;
    for (auto &p : copy.parameters) if (overrides.contains(p.name)) p.expression = overrides.value(p.name);
    return copy;
}
void classify(MaterialJunction &j)
{
    for (double s : j.sigma) if (!std::isfinite(s) || !(s > 0)) {
        if (j.why.isEmpty()) j.why = std::isfinite(s) ? "a tension is not positive" : "a tension is missing or not finite";
        j.kind = MaterialJunction::Unresolved;
        return;
    }
    const double precision = j.precision[0] + j.precision[1] + j.precision[2];
    bool spreading = false, marginal = false;
    for (int i = 0; i < 3; ++i) {
        const int a = (i + 1) % 3, b = (i + 2) % 3;
        j.spreading[i] = j.sigma[i] - j.sigma[a] - j.sigma[b];
        if (j.spreading[i] > precision) spreading = true;
        else if (j.spreading[i] >= -precision) marginal = true;
    }
    if (spreading) { j.kind = MaterialJunction::Spreading; return; }
    if (marginal) { j.kind = MaterialJunction::Marginal; return; }
    j.kind = MaterialJunction::Triangle;
    for (int i = 0; i < 3; ++i) {
        const int a = (i + 1) % 3, b = (i + 2) % 3;
        const double c = (j.sigma[i] * j.sigma[i] - j.sigma[a] * j.sigma[a] - j.sigma[b] * j.sigma[b]) / (2 * j.sigma[a] * j.sigma[b]);
        j.neumann[i] = std::acos(std::clamp(c, -1.0, 1.0)) * 180 / M_PI;
    }
}
}

QVector<MaterialJunction> materialJunctions(const FluidDesign &design, const QMap<QString, QString> &overrides)
{
    const auto d = withOverrides(design, overrides);
    QVector<MaterialJunction> out;
    const auto *ambient = d.ambient();
    QVector<Id> used;
    for (const auto &f : d.features)
        if (!f.suppressed && (f.role == Role::Liquid || f.role == Role::Gas) && !f.fluid.isEmpty() && !used.contains(f.fluid)
            && !(ambient && f.fluid == ambient->id)) used << f.fluid;
    Evaluator e(d);
    // Tension between two phases as {value, precision}; ambient pairs use the
    // other fluid's own tension (its interface with the ambient phase).
    auto tension = [&](const Id &a, const Id &b, QString *why) -> QPair<double, double> {
        QString text;
        bool found = false;
        if (ambient && (a == ambient->id || b == ambient->id)) {
            const auto *other = d.fluid(a == ambient->id ? b : a);
            if (other) { text = other->tension; found = true; }
        } else
            for (const auto &t : d.tensions)
                if ((t.a == a && t.b == b) || (t.a == b && t.b == a)) { text = t.tension; found = true; }
        if (!found || text.trimmed().isEmpty()) {
            if (why && why->isEmpty()) *why = "no tension between " + (d.fluid(a) ? d.fluid(a)->name : a) + " and " + (d.fluid(b) ? d.fluid(b)->name : b);
            return {NAN, 0};
        }
        QString problem;
        const auto v = e.value(text, &problem);
        if (!v) {
            if (why && why->isEmpty()) *why = "tension " + text + " cannot be evaluated" + (problem.isEmpty() ? QString() : ": " + problem);
            return {NAN, 0};
        }
        return {*v, declaredPrecision(text, *v)};
    };
    auto make = [&](const QVector<Phase> &p) {
        MaterialJunction j;
        for (int i = 0; i < 3; ++i) { j.fluid[i] = p[i].fluid; j.name[i] = p[i].name; }
        for (int i = 0; i < 3; ++i) {
            const auto t = tension(p[(i + 1) % 3].fluid, p[(i + 2) % 3].fluid, &j.why);
            j.sigma[i] = t.first; j.precision[i] = t.second;
        }
        if (!ambient && j.why.isEmpty()) j.why = "the design has no ambient fluid";
        classify(j);
        for (const auto &old : out) {
            bool same = true;
            for (int i = 0; i < 3; ++i) same &= old.fluid[i] == j.fluid[i];
            if (same) return;
        }
        out << j;
    };
    auto phase = [&](const Id &id) { const auto *f = d.fluid(id); return Phase{id, f ? f->name : id}; };
    const Phase air = ambient ? Phase{ambient->id, ambient->name} : Phase{Id(), "ambient"};
    // A declared interface between two used fluids (or a film inside one
    // fluid) meets the ambient phase wherever it reaches a free surface.
    for (const auto &t : d.tensions) {
        if (!used.contains(t.a) || !used.contains(t.b)) continue;
        auto first = phase(t.a), second = phase(t.b);
        if (t.a == t.b) second.name += " (second body)";
        make({first, second, air});
    }
    // Three distinct non-ambient fluids with all three declared interfaces.
    auto declared = [&](const Id &a, const Id &b) {
        return std::any_of(d.tensions.cbegin(), d.tensions.cend(), [&](const InterfaceTension &t) { return (t.a == a && t.b == b) || (t.a == b && t.b == a); });
    };
    for (int a = 0; a < used.size(); ++a)
        for (int b = a + 1; b < used.size(); ++b)
            for (int c = b + 1; c < used.size(); ++c)
                if (declared(used[a], used[b]) && declared(used[a], used[c]) && declared(used[b], used[c]))
                    make({phase(used[a]), phase(used[b]), phase(used[c])});
    return out;
}

QVector<MaterialJunction> sweepJunctions(const FluidDesign &d)
{
    QVector<MaterialJunction> out;
    if (d.sweep.body.isEmpty() || d.sweep.variable == "fill") return out;
    const auto parameter = std::find_if(d.parameters.cbegin(), d.parameters.cend(), [&](const DesignParameter &p) { return p.name == d.sweep.variable; });
    if (parameter == d.parameters.cend()) return out;
    Evaluator e(d);
    const auto from = e.value(d.sweep.from, nullptr), to = e.value(d.sweep.to, nullptr), step = e.value(d.sweep.step, nullptr);
    if (!from || !to || !step || !(std::fabs(*step) > 0)) return out;
    const auto base = materialJunctions(d);
    const double delta = (*to >= *from ? 1 : -1) * std::fabs(*step);
    const int count = std::min(1000, int(std::floor(std::fabs(*to - *from) / std::fabs(*step) + 1e-9)) + 1);
    QVector<double> values;
    for (int k = 0; k < count; ++k) values << *from + k * delta;
    if (std::fabs(values.last() - *to) > 1e-12 * std::max(1.0, std::fabs(*to))) values << *to;
    for (double v : values) {
        const auto text = QString::number(v, 'g', 17);
        const auto at = materialJunctions(d, {{parameter->name, text}});
        for (auto j : at) {
            bool changed = true;
            for (const auto &b : base) {
                bool same = true;
                for (int i = 0; i < 3; ++i) same &= b.fluid[i] == j.fluid[i];
                if (!same) continue;
                changed = b.kind != j.kind;
                for (int i = 0; i < 3 && !changed; ++i)
                    changed = !(std::fabs(b.sigma[i] - j.sigma[i]) <= 0);
            }
            if (changed) { j.sweepValue = text; out << j; }
        }
    }
    return out;
}

SeedJunctions seedJunctionSectors(const FluidDesign &d, const GeneratedStudy &s)
{
    SeedJunctions out;
    if (!s.errors.isEmpty() || s.model.vertices.isEmpty() || s.model.facets.isEmpty()) return out;
    out.available = true;
    const auto *ambient = d.ambient();
    QHash<QString, Vec3> position;
    for (const auto &v : s.model.vertices)
        position[v.authorId] = {v.coordinates.value(0).toDouble(), v.coordinates.value(1).toDouble(), v.coordinates.value(2).toDouble()};
    QHash<QString, QPair<QString, QString>> ends;
    for (const auto &e : s.model.edges) ends[e.authorId] = {e.tail, e.head};
    // Each facet separates the bodies that list it; one body means ambient.
    QHash<QString, QStringList> sides;
    for (const auto &b : s.model.bodies)
        for (const auto &r : b.boundary) sides[r.target] << b.sourceLabel;
    auto fluidOf = [&](const QString &body) -> Id {
        if (body.isEmpty()) return ambient ? ambient->id : Id();
        const auto *f = d.feature(s.bodyFeatures.value(body));
        return f ? f->fluid : Id();
    };
    auto nameOf = [&](const QString &body) -> QString {
        if (body.isEmpty()) return ambient ? ambient->name : QString("ambient");
        return s.bodyNames.value(body, "body " + body);
    };
    Evaluator e(d);
    auto sigma = [&](const QString &x, const QString &y) -> double {
        const auto a = fluidOf(x), b = fluidOf(y);
        QString text;
        if (ambient && (a == ambient->id || b == ambient->id)) {
            const auto *other = d.fluid(a == ambient->id ? b : a);
            if (other) text = other->tension;
        } else
            for (const auto &t : d.tensions)
                if ((t.a == a && t.b == b) || (t.a == b && t.b == a)) text = t.tension;
        return text.isEmpty() ? NAN : e.value(text, nullptr).value_or(NAN);
    };
    struct Incidence { QString facet; QPair<QString, QString> phases; };
    QHash<QString, QVector<Incidence>> atEdge;
    QHash<QString, QSet<QString>> facetVertices;
    for (const auto &f : s.model.facets) {
        const auto who = sides.value(f.authorId);
        if (who.isEmpty() || who.size() > 2) continue;
        QPair<QString, QString> phases{who.value(0), who.size() == 2 ? who.value(1) : QString()};
        for (const auto &r : f.boundary) {
            atEdge[r.target] << Incidence{f.authorId, phases};
            facetVertices[f.authorId] << ends.value(r.target).first << ends.value(r.target).second;
        }
    }
    QMap<QString, int> index; // sorted body triple -> junction
    for (auto it = atEdge.cbegin(); it != atEdge.cend(); ++it) {
        if (it->size() != 3) continue;
        const auto edge = ends.value(it.key());
        const Vec3 tail = position.value(edge.first), head = position.value(edge.second);
        const double length = norm(head - tail);
        if (!(length > 0)) { ++out.unresolvedEdges; continue; }
        const Vec3 t = unit(head - tail);
        QSet<QString> phases;
        for (const auto &inc : *it) phases << inc.phases.first << inc.phases.second;
        if (phases.size() != 3) { ++out.unresolvedEdges; continue; }
        struct Ray { double azimuth; Vec3 u; int k; };
        QVector<Ray> rays;
        Vec3 e1, e2;
        bool ok = true;
        for (int k = 0; k < 3; ++k) {
            auto vertices = facetVertices.value((*it)[k].facet);
            vertices.remove(edge.first); vertices.remove(edge.second);
            if (vertices.size() != 1) { ok = false; break; }
            const Vec3 p = position.value(*vertices.begin()) - tail;
            const Vec3 r = p - t * dot(p, t);
            if (!(norm(r) > 0)) { ok = false; break; }
            const Vec3 u = unit(r);
            if (k == 0) { e1 = u; e2 = cross(t, e1); }
            double a = std::atan2(dot(u, e2), dot(u, e1));
            if (a < 0) a += 2 * M_PI;
            rays << Ray{a, u, k};
        }
        if (!ok) { ++out.unresolvedEdges; continue; }
        std::sort(rays.begin(), rays.end(), [](const Ray &a, const Ray &b) { return a.azimuth < b.azimuth; });
        QStringList key(phases.cbegin(), phases.cend());
        std::sort(key.begin(), key.end());
        const auto joined = key.join("|");
        if (!index.contains(joined)) {
            SeedJunction j;
            for (int i = 0; i < 3; ++i) { j.body[i] = key[i]; j.name[i] = nameOf(key[i]); j.fluid[i] = fluidOf(key[i]); }
            index[joined] = out.junctions.size();
            out.junctions << j;
        }
        auto &j = out.junctions[index[joined]];
        double sector[3] = {NAN, NAN, NAN};
        for (int m = 0; m < 3; ++m) {
            const auto &a = rays[m], &b = rays[(m + 1) % 3];
            double angle = b.azimuth - a.azimuth;
            if (m == 2) angle += 2 * M_PI;
            const auto pa = (*it)[a.k].phases, pb = (*it)[b.k].phases;
            QString common;
            for (const auto &x : {pa.first, pa.second}) if (x == pb.first || x == pb.second) common = x;
            const int owner = key.indexOf(common);
            if (owner < 0 || std::isfinite(sector[owner])) { ok = false; break; }
            sector[owner] = angle * 180 / M_PI;
        }
        if (!ok) { ++out.unresolvedEdges; continue; }
        Vec3 force{0, 0, 0};
        double total = 0;
        for (const auto &ray : rays) {
            const auto p = (*it)[ray.k].phases;
            const double s = sigma(p.first, p.second);
            force = force + ray.u * s;
            total += s;
        }
        const double imbalance = total > 0 ? norm(force) / total : NAN;
        ++j.edges;
        for (int i = 0; i < 3; ++i) {
            j.mean[i] += length * sector[i];
            j.minimum[i] = std::min(j.minimum[i], sector[i]);
            j.maximum[i] = std::max(j.maximum[i], sector[i]);
        }
        j.imbalance += length * imbalance;
        j.maxImbalance = std::max(j.maxImbalance, imbalance);
        j.length += length;
    }
    for (auto &j : out.junctions) {
        for (double &m : j.mean) m /= j.length;
        j.imbalance /= j.length;
    }
    return out;
}

QStringList seedJunctionWarnings(const FluidDesign &d, const GeneratedStudy &s, double tolerance)
{
    QStringList out;
    const auto seed = seedJunctionSectors(d, s);
    if (!seed.available) return out;
    const auto materials = materialJunctions(d);
    for (const auto &j : seed.junctions) {
        // Match the measured phases to a material junction by fluid identity.
        const MaterialJunction *match = nullptr;
        int order[3] = {-1, -1, -1};
        for (const auto &m : materials) {
            int map[3] = {-1, -1, -1};
            QVector<bool> taken(3, false);
            bool all = true;
            for (int i = 0; i < 3 && all; ++i) {
                bool found = false;
                for (int k = 0; k < 3 && !found; ++k)
                    if (!taken[k] && m.fluid[k] == j.fluid[i]) { map[i] = k; taken[k] = true; found = true; }
                all = found;
            }
            if (all) { match = &m; std::copy(map, map + 3, order); break; }
        }
        if (!match || match->kind != MaterialJunction::Triangle) continue;
        double worst = 0;
        QStringList parts;
        for (int i = 0; i < 3; ++i) {
            const double target = match->neumann[order[i]];
            worst = std::max({worst, std::fabs(j.mean[i] - target), std::fabs(j.minimum[i] - target), std::fabs(j.maximum[i] - target)});
            parts << QString("%1 %2° (%3–%4°, Neumann %5°)").arg(j.name[i]).arg(j.mean[i], 0, 'f', 2).arg(j.minimum[i], 0, 'f', 2).arg(j.maximum[i], 0, 'f', 2).arg(target, 0, 'f', 2);
        }
        if (worst > tolerance)
            out << QString("Seed junction %1 is far from its equilibrium angles: %2; normalized force imbalance %3 (largest %4) over %5 edges. Expect a long solve.")
                       .arg(j.name[0] + " / " + j.name[1] + " / " + j.name[2], parts.join(", "))
                       .arg(j.imbalance, 0, 'f', 3).arg(j.maxImbalance, 0, 'f', 3).arg(j.edges);
    }
    return out;
}

QVector<WettedSeam> wettedSeams(const FluidDesign &d, const QVector<Solid> &solids)
{
    QVector<WettedSeam> out;
    Evaluator e(d);
    for (const auto &liquid : solids) {
        if (liquid.role != Role::Liquid) continue;
        const auto *feature = d.feature(liquid.feature);
        if (!feature) continue;
        double extent = 0;
        Vec3 centre{0, 0, 0};
        int count = 0;
        for (const auto &f : liquid.faces) for (const auto &l : f.loops) for (auto p : l.points) { centre = centre + p; ++count; }
        if (!count) continue;
        centre = centre * (1.0 / count);
        for (const auto &f : liquid.faces) for (const auto &l : f.loops) for (auto p : l.points) extent = std::max(extent, norm(p - centre));
        const double tolerance = std::max(extent, 1e-12) * 1e-8;
        // Planar liquid faces lying wholly on one planar wall face.
        struct Wetted { const Face *face; const Face *wall; Id wallFeature; Vec3 outward; };
        QVector<Wetted> wetted;
        for (const auto &f : liquid.faces) {
            if (f.surface.type != SurfaceType::Plane || f.loops.isEmpty()) continue;
            for (const auto &wall : solids) {
                if (wall.role != Role::Wall) continue;
                for (const auto &w : wall.faces) {
                    if (w.surface.type != SurfaceType::Plane) continue;
                    bool on = true;
                    for (const auto &l : f.loops) for (auto p : l.points) on &= onConstraintFace(p, w, tolerance);
                    if (!on) continue;
                    Vec3 n = unit(f.outward);
                    if (dot(centre - f.loops[0].points.value(0), n) > 0) n = n * -1; // away from the liquid
                    wetted << Wetted{&f, &w, wall.feature, n};
                    break;
                }
                if (!wetted.isEmpty() && wetted.last().face == &f) break;
            }
        }
        for (int a = 0; a < wetted.size(); ++a)
            for (int b = a + 1; b < wetted.size(); ++b) {
                const auto &x = wetted[a], &y = wetted[b];
                if (x.wall == y.wall) continue;
                const double c = dot(x.outward, y.outward);
                if (std::fabs(c) > 1 - 1e-12) continue; // parallel faces: no seam, or a smooth continuation
                // The two liquid faces must share an edge: two common loop points.
                QVector<Vec3> shared;
                for (const auto &l : x.face->loops) for (auto p : l.points) {
                    bool found = false;
                    for (const auto &m : y.face->loops) for (auto q : m.points) found |= norm(p - q) <= tolerance;
                    bool repeated = false;
                    for (auto s : shared) repeated |= norm(s - p) <= tolerance;
                    if (found && !repeated) shared << p;
                }
                if (shared.size() < 2) continue;
                WettedSeam s;
                s.liquid = liquid.feature; s.fluid = feature->fluid;
                const Id walls[2] = {x.wallFeature, y.wallFeature};
                bool known = true;
                for (int k = 0; k < 2; ++k) {
                    s.wall[k] = walls[k];
                    const auto *w = d.feature(walls[k]);
                    s.wallName[k] = w ? w->name : walls[k];
                    const auto angle = std::find_if(d.angles.cbegin(), d.angles.cend(), [&](const ContactAngle &a) { return a.fluid == feature->fluid && a.wall == walls[k]; });
                    if (angle == d.angles.cend()) { known = false; break; }
                    const auto v = e.value(angle->degrees, nullptr);
                    if (!v || !std::isfinite(*v)) { known = false; break; }
                    s.theta[k] = *v;
                    s.precision += declaredPrecision(angle->degrees, *v);
                }
                if (!known) continue; // an unidentified phase-wall pair
                s.opening = 180 - std::acos(std::clamp(c, -1.0, 1.0)) * 180 / M_PI;
                s.margin = s.theta[0] + s.theta[1] + s.opening - 180;
                s.precision += 1e-9;
                s.from = shared[0]; s.to = shared[1];
                out << s;
            }
    }
    return out;
}
}
