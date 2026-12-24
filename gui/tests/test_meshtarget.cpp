#include "fluid/meshtarget.h"
#include "unit.h"
#include <QJsonArray>
#include <cmath>

// SE-FIT C1: resolution rule, facet budget and energy test are separate, and
// all come from one relaxed final state.
namespace {
using namespace Fluid;
// Two triangles on a unit square; the diagonal is the longest edge.
QString listing(const QString &change = "0", int facets = 2, const QString &diagonal = "1.4142135623730951", int breakflag = 0)
{
    return "  1. area: 1.0 energy: 1.0 scale: 0.1\n"
           "mt_energy " + change + " 1e-08 7 " + QString::number(breakflag) + "\n"
           "mt_facets " + QString::number(facets) + " 2\n"
           "mt_edge 1 1 1 2\nmt_edge 2 1 2 3\nmt_edge 3 1 3 4\nmt_edge 4 1 4 1\nmt_edge 5 " + diagonal + " 1 3\n"
           "mt_end\n";
}
MeshTarget edgeRule(double length, int cap = 1000) { MeshTarget t; t.maxEdge = length; t.facetCap = cap; return t; }
MeshTarget countRule(int count, int cap = 1000) { MeshTarget t; t.rule = MeshRule::MinFreeVertices; t.minVertices = count; t.facetCap = cap; return t; }
QJsonObject state(QJsonArray constraints, int declared, QJsonArray boundaries = {})
{
    return {{"representation", "soapfilm"}, {"constraints", constraints}, {"boundaries", boundaries},
            {"counts", QJsonObject{{"constraints", QString::number(declared)}, {"boundaries", QString::number(boundaries.size())}}}};
}
QJsonObject constraint(int number, bool oneSided, bool global = false)
{
    return {{"number", QString::number(number)}, {"nonnegative", oneSided}, {"nonpositive", false}, {"global", global}};
}
}

UNIT_SUITE(meshTarget)
{
    QString why;
    const auto m = parseMeshMeasure(listing(), &why);
    u.check(m && m->facets == 2 && m->freeFacets == 2 && m->freeEdges == 5 && m->freeVertices == 4, "C1: counts of the free selection " + why);
    if (!m) return;
    u.check(m->maxEdge == std::sqrt(2.0) && m->maxEdgeText == "1.4142135623730951" && m->longestEdge == "5", "C1: longest free edge keeps the engine decimal and id");

    // Each rule alone: a coarse mesh misses both, a reachable target passes both.
    auto v = judgeMesh(edgeRule(0.5), *m);
    u.check(v.energy == Pass::Yes && v.resolution == Pass::No && v.outcome == "incomplete" && v.cause == "resolution", "C1: converged energy on a coarse mesh is incomplete");
    v = judgeMesh(countRule(5), *m);
    u.check(v.resolution == Pass::No && v.outcome == "incomplete" && v.cause == "resolution", "C1: four vertices miss a minimum of five");
    u.check(judgeMesh(edgeRule(2), *m).outcome == "complete" && judgeMesh(countRule(3), *m).outcome == "complete", "C1: each target passes independently");

    // Exact boundaries, and the next double on the wrong side.
    u.check(judgeMesh(edgeRule(std::sqrt(2.0)), *m).outcome == "complete", "C1: maximum edge equal to the target passes");
    u.check(judgeMesh(edgeRule(std::nextafter(std::sqrt(2.0), 0.0)), *m).resolution == Pass::No, "C1: one ulp over the target fails");
    u.check(judgeMesh(countRule(4), *m).outcome == "complete", "C1: vertex count equal to the minimum passes");
    u.check(judgeMesh(edgeRule(2, 2), *m).outcome == "complete", "C1: a facet count equal to the cap is within budget");
    const auto edge = parseMeshMeasure(listing("1e-08"), &why);
    u.check(edge && judgeMesh(edgeRule(2), *edge).energy == Pass::Yes, "C1: energy change equal to the tolerance passes");

    // The cap is a budget. It blocks a missed target and never satisfies one.
    v = judgeMesh(edgeRule(0.5, 7), *m);
    u.check(v.energy == Pass::Yes && v.withinCap == Pass::Yes && v.capBlocksRefinement && v.outcome == "incomplete" && v.cause == "facet_cap", "C1: hard cap is incomplete with converged energy");
    u.check(!judgeMesh(edgeRule(0.5, 8), *m).capBlocksRefinement, "C1: a refinement that lands exactly on the cap is allowed");
    v = judgeMesh(edgeRule(2, 1), *m);
    u.check(v.resolution == Pass::Yes && v.withinCap == Pass::No && v.outcome == "incomplete" && v.cause == "facet_cap", "C1: a mesh over the cap is incomplete although its target passes");
    u.check(judgeMesh(countRule(5, 2), *m).cause == "facet_cap", "C1: reaching the cap does not satisfy the vertex rule");

    // Relaxation evidence.
    const auto moving = parseMeshMeasure(listing("2e-08"), &why), broken = parseMeshMeasure(listing("0", 2, "1.4142135623730951", 1), &why), bad = parseMeshMeasure(listing("nan"), &why);
    u.check(moving && judgeMesh(edgeRule(2), *moving).cause == "energy", "C1: good resolution with unconverged energy is incomplete");
    u.check(broken && judgeMesh(edgeRule(2), *broken).cause == "stopped" && judgeMesh(edgeRule(2), *broken).energy == Pass::Unknown, "C1: a stopped relaxation certifies nothing");
    u.check(bad && judgeMesh(edgeRule(2), *bad).energy == Pass::Unknown && judgeMesh(edgeRule(2), *bad).outcome == "incomplete", "C1: a non-finite energy change is never a pass");

    // An empty selection is unknown under both rules, not a pass or a zero.
    const auto empty = parseMeshMeasure("mt_energy 0 1e-08 1 0\nmt_facets 12 0\nmt_end\n", &why);
    for (const auto &t : {edgeRule(0.5), countRule(1), edgeRule(0.5, 5)}) {
        const auto e = empty ? judgeMesh(t, *empty) : MeshVerdict();
        u.check(e.outcome == "unknown" && e.cause == "empty_selection" && e.resolution == Pass::Unknown, "C1: empty free selection is unknown");
    }
    if (empty) {
        const auto json = meshTargetJson(edgeRule(0.5), *empty, judgeMesh(edgeRule(0.5), *empty));
        u.check(json["resolution"].toObject()["actual"].isNull() && json["selection"].toObject()["longest_edge"].isNull(), "C1: an unknown actual value is null");
    }

    // Report shape: actual, requested and cap are separate; the cap is a budget.
    const auto json = meshTargetJson(edgeRule(0.5, 7), *m, judgeMesh(edgeRule(0.5, 7), *m));
    const auto resolution = json["resolution"].toObject(), cap = json["facet_cap"].toObject();
    u.check(resolution["actual"] == "1.4142135623730951" && resolution["requested"] == "0.5" && resolution["result"] == "fail" && resolution["units"] == "model_length", "C1: actual and requested reported apart");
    u.check(cap["role"] == "budget" && cap["cap"] == 7 && cap["facets"] == 2 && cap["blocks_refinement"] == true && !resolution.contains("cap"), "C1: cap reported as a budget");

    // Invalid targets and incomplete listings.
    u.check(!edgeRule(0).problem().isEmpty() && !edgeRule(NAN).problem().isEmpty() && !countRule(0).problem().isEmpty() && !edgeRule(1, 0).problem().isEmpty() && edgeRule(1).problem().isEmpty(), "C1: invalid targets refused");
    u.check(judgeMesh(edgeRule(0), *m).outcome == "unknown", "C1: an invalid target never completes");
    u.check(!parseMeshMeasure(listing().chopped(7), &why) && why.contains("incomplete"), "C1: truncated listing refused");
    u.check(!parseMeshMeasure(listing("0", 2, "nan"), &why) && why.contains("free edge 5"), "C1: non-finite length refused");
    u.check(!parseMeshMeasure("mt_energy 0 1e-08 1 0\nmt_facets 12 4\nmt_end\n", &why), "C1: free facets without edges refused");

    // Free selection from the published model.
    auto wall = meshWallCondition(state({constraint(1, false), constraint(2, true), constraint(3, false, true)}, 3, {QJsonObject{{"number", "4"}}}), &why);
    u.check(wall == QString("fixed == 0 and not on_constraint 1 and not on_boundary 4"), "C1: equality constraints and boundaries are walls; one-sided and global constraints are not");
    u.check(!meshWallCondition(state({constraint(1, false)}, 2), &why) && why.contains("incomplete"), "C1: a truncated constraint list is refused");
    auto strings = state({}, 0); strings["representation"] = "string";
    u.check(!meshWallCondition(strings, &why) && !meshWallCondition({}, &why), "C1: string models and missing states refused");
    const auto command = meshTargetCommand("fixed == 0", 1e-8, 50);
    u.check(command.contains(" 'g'; ") && command.indexOf(" 'g'; ") < command.indexOf("mt_facets") && !command.contains(" r;") && command.contains("breakflag == 0"), "C1: one command relaxes first, then lists, and never refines");
}
