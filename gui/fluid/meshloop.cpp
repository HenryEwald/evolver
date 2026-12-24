#include "meshloop.h"
#include <QStringList>
#include <algorithm>
#include <array>
#include <vector>

namespace Fluid {
QString LoopLimits::problem(const MeshTarget &target, const CleanupRule &rule) const
{
    if (const auto why = target.problem(); !why.isEmpty()) return why;
    if (cycles < 1 || cycles > 50) return "max_cycles must be from 1 to 50";
    if (steps < 1 || steps > 1000000) return "max_steps must be from 1 to 1000000";
    if (cleanups < 0 || cleanups > 50) return "max_cleanups must be from 0 to 50";
    if (cleanups == 0) return {};
    if (trials < 1 || trials > 200) return "cleanup_trials must be from 1 to 200";
    if (const auto why = rule.problem(); !why.isEmpty()) return why;
    if (target.rule == MeshRule::MaxFreeEdge && rule.shortEdge >= target.maxEdge) return "The short-edge limit must be below the maximum free-edge length";
    return {};
}
LoopDecision decideMeshLoop(const MeshTarget &t, const MeshMeasure &m, const MeshVerdict &v, const LoopLimits &limits, const LoopState &s)
{
    const auto stop = [](const char *outcome, const char *cause, const QString &reason) { return LoopDecision{LoopAction::Stop, outcome, cause, reason}; };
    if (m.stopped) return stop("cancelled", "stopped", "The relaxation was stopped");
    if (v.energy != Pass::Yes) {
        if (v.energy == Pass::Unknown) return stop("incomplete", "energy", "The energy is not a finite number");
        if (s.alternating) return stop("incomplete", "oscillation", "The energy switches between two values from step to step and does not converge");
        if (s.stepsUsed >= limits.steps) return stop("incomplete", "iteration_budget", "The step limit was reached before the energy converged");
        return stop("incomplete", "energy", "The energy has not converged");
    }
    if (v.resolution == Pass::Unknown) return stop("unknown", "empty_selection", "The model has no free facets, so the mesh target cannot be checked");
    if (v.withinCap == Pass::No) return stop("incomplete", "facet_cap", QString("The mesh has %1 facets, over the cap of %2").arg(m.facets).arg(t.facetCap));
    if (s.period == 1) return stop("incomplete", "oscillation", "The last mesh change relaxed back to the mesh before it");
    if (s.period == 2) return stop("incomplete", "oscillation", "The mesh switches between two states from cycle to cycle");
    if (s.period > 2) return stop("incomplete", "oscillation", QString("The mesh returned to its state of %1 cycles before").arg(s.period));
    const bool resolved = v.resolution == Pass::Yes, passed = resolved && s.defects == 0;
    if (passed) return stop("complete", "", "The energy and the mesh target both pass on the final mesh");
    if (v.capBlocksRefinement) return stop("incomplete", "facet_cap", "Refining again would exceed the facet cap");
    // One cleanup, then a refinement while the mesh is too coarse, so cleanup
    // cannot use up the cycles.
    const bool clean = s.defects > 0 && s.cleanupsUsed < limits.cleanups && !s.cleanupSpent && !(s.cleanedLast && !resolved);
    // Both tests pass here; short edges or poor triangles left over are reported apart.
    if (resolved && (!clean || s.cycle >= limits.cycles || s.stepsUsed >= limits.steps))
        return stop("complete", "", "The energy and the mesh target both pass on the final mesh. Some short edges or poor triangles are left");
    // A change must leave room to relax and measure the new mesh.
    if (s.cycle >= limits.cycles) return stop("incomplete", "cycle_budget", "The mesh is too coarse and the cycle limit was reached");
    if (s.stepsUsed >= limits.steps) return stop("incomplete", "iteration_budget", "The mesh is too coarse and no relaxation steps are left");
    return {clean ? LoopAction::Clean : LoopAction::Refine, {}, {}, {}};
}
QString meshLoopCommand(const QString &wall, double tolerance, int maxSteps, const CleanModel *clean)
{
    const auto tol = QString::number(tolerance, 'g', 17);
    return "{ gui_converge_previous := total_energy; gui_converge_steps := 0; ml_older := 0; ml_alternations := 0; "
        "do { ml_older := gui_converge_previous; gui_converge_previous := total_energy; 'g'; gui_converge_steps := gui_converge_steps + 1; "
        "if gui_converge_steps > 1 and abs(ml_older - total_energy) <= " + tol + " and abs(gui_converge_previous - total_energy) > " + tol
        + " then { ml_alternations := ml_alternations + 1 } else { ml_alternations := 0 } } while (gui_converge_steps < " + QString::number(maxSteps)
        + " and abs(gui_converge_previous - total_energy) > " + tol + " and ml_alternations < " + QString::number(kAlternations) + " and breakflag == 0); "
        "printf \"ml_state %.17g %d\\n\", total_energy, ml_alternations; " + meshMeasureCommand(wall, tolerance)
        + (clean ? "; " + cleanListCommand(*clean) : QString()) + " }";
}
std::optional<LoopReading> parseMeshLoop(const QString &text, const CleanModel *clean, QString *why)
{
    const auto fail = [why](const QString &w) { if (why) *why = w; return std::nullopt; };
    LoopReading out; int states = 0;
    for (const auto &raw : text.split('\n')) {
        const auto line = raw.trimmed(); if (!line.startsWith("ml_")) continue;
        const auto p = line.split(' ', Qt::SkipEmptyParts); bool a = false, b = false;
        if (p.size() != 3 || p[0] != "ml_state") return fail("Unrecognized line in the mesh listing");
        out.energy = p[1].toDouble(&a); out.alternating = p[2].toInt(&b) >= kAlternations; if (!a) out.energy = NAN;
        if (!b) return fail("Invalid state line in the mesh listing");
        ++states;
    }
    if (states != 1) return fail("The mesh listing is incomplete");
    const auto m = parseMeshMeasure(text, why); if (!m) return std::nullopt;
    out.measure = *m;
    if (!clean || !std::isfinite(out.energy)) return out;
    out.mesh = parseCleanMesh(text, *clean, why); if (!out.mesh) return std::nullopt;
    if (out.mesh->facets.size() != m->facets || !(std::abs(out.mesh->energy - out.energy) <= m->tolerance)) return fail("The two parts of the mesh listing describe different states");
    return out;
}
bool sameRelaxedMesh(const CleanMesh &a, const CleanMesh &b, double longest, double tolerance)
{
    if (a.vertices.size() != b.vertices.size() || a.edges.size() != b.edges.size() || a.facets.size() != b.facets.size()) return false;
    if (!(std::abs(a.energy - b.energy) <= std::max(10 * tolerance, 1e-6 * std::abs(a.energy)))) return false;
    for (int i = 0; i < a.vertices.size(); ++i) {
        const auto *p = a.vertices[i].p, *q = b.vertices[i].p;
        if (!(std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]) <= 1e-3 * longest)) return false;
    }
    const auto triangles = [](const CleanMesh &m) {
        QHash<qint64, int> at; for (int i = 0; i < m.vertices.size(); ++i) at.insert(m.vertices[i].id, i);
        std::vector<std::array<int, 3>> out;
        for (const auto &f : m.facets) { std::array<int, 3> t{at.value(f.v[0], -1), at.value(f.v[1], -1), at.value(f.v[2], -1)}; std::sort(t.begin(), t.end()); out.push_back(t); }
        std::sort(out.begin(), out.end()); return out;
    };
    return triangles(a) == triangles(b);
}
}
