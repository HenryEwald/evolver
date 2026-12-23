#include "meshsheet.h"
#include "mcp/meshloop.h"
#include "fluid/generator.h"
#include "unit.h"
#include <QEventLoop>
#include <QTimer>

// SE-FIT C3: the decision after each measurement, the detection of repeated
// meshes and the loop on a scripted engine. The real engine is in
// se-fit-2/check-mesh-loop.py.
UNIT_SUITE(meshLoop)
{
    QString why; const auto a = mesh(irregular()); auto other = irregular(); other.p[A] = {1.4, 2.1, 0}; other.p[B] = {1.6, 2.1, 0}; const auto b = mesh(other);
    MeshTarget target; target.maxEdge = 3; target.facetCap = 1000; LoopLimits limits;

    // Decisions.
    const auto decide = [&](double change, double longest, int facets, LoopState s = {1, 5}, bool stopped = false) {
        MeshMeasure m; m.facets = facets; m.freeFacets = facets; m.freeEdges = 10; m.freeVertices = 8; m.maxEdge = longest; m.energyChange = change; m.tolerance = 1e-7; m.steps = 5; m.stopped = stopped;
        return decideMeshLoop(target, m, judgeMesh(target, m), limits, s);
    };
    const auto is = [](const LoopDecision &d, LoopAction action, const char *outcome, const char *cause) { return d.action == action && d.outcome == outcome && d.cause == cause; };
    u.check(is(decide(0, 2, 32), LoopAction::Stop, "complete", ""), "C3: both tests pass");
    u.check(is(decide(0, 4, 32), LoopAction::Refine, "", ""), "C3: flat energy on a coarse mesh refines");
    u.check(is(decide(0, 4, 32, {6, 5}), LoopAction::Stop, "incomplete", "cycle_budget"), "C3: flat energy on a coarse mesh fails at the cycle limit");
    u.check(is(decide(0, 4, 251), LoopAction::Stop, "incomplete", "facet_cap") && is(decide(0, 4, 250), LoopAction::Refine, "", ""), "C3: growth stops before the cap");
    u.check(is(decide(0, 2, 1001), LoopAction::Stop, "incomplete", "facet_cap"), "C3: a mesh over the cap is incomplete");
    u.check(is(decide(1, 2, 32, {1, 5000}), LoopAction::Stop, "incomplete", "iteration_budget"), "C3: good resolution with unconverged energy fails");
    u.check(is(decide(0, 4, 32, {1, 5000}), LoopAction::Stop, "incomplete", "iteration_budget"), "C3: no refinement without steps to relax it");
    u.check(is(decide(1, 2, 32, {1, 50, 0, 0, false, false, true}), LoopAction::Stop, "incomplete", "oscillation"), "C3: alternating energy is oscillation");
    u.check(is(decide(NAN, 2, 32), LoopAction::Stop, "incomplete", "energy"), "C3: a non-finite energy fails");
    u.check(is(decide(0, 2, 32, {1, 5}, true), LoopAction::Stop, "cancelled", "stopped"), "C3: an interrupted relaxation is cancelled");
    for (int period : {1, 2, 3}) u.check(is(decide(0, 2, 32, {4, 5, 2, 3, true, false, false, period}), LoopAction::Stop, "incomplete", "oscillation"), "C3: a returning mesh is oscillation");
    limits.cleanups = 2;
    u.check(is(decide(0, 4, 32, {1, 5, 0, 3}), LoopAction::Clean, "", "") && is(decide(0, 4, 32, {2, 5, 1, 3, true}), LoopAction::Refine, "", ""), "C3: a coarse mesh is cleaned once, then refined");
    u.check(is(decide(0, 2, 32, {2, 5, 1, 3, true}), LoopAction::Clean, "", "") && is(decide(0, 2, 32, {2, 5, 2, 3, true}), LoopAction::Stop, "complete", ""), "C3: the cleanup count is bounded");
    u.check(is(decide(0, 2, 32, {2, 5, 1, 3, true, true}), LoopAction::Stop, "complete", "") && is(decide(0, 2, 32, {6, 5, 0, 3}), LoopAction::Stop, "complete", ""), "C3: a fruitless cleanup is not repeated, and none starts in the last cycle");
    auto rule = shortRule(3); u.check(!limits.problem(target, rule).isEmpty() && limits.problem(target, shortRule()).isEmpty(), "C3: the short-edge limit must be below the target");
    for (auto bad : {LoopLimits{0}, LoopLimits{6, 0}, LoopLimits{6, 5, -1}, LoopLimits{6, 5, 1, 0}, LoopLimits{51}}) u.check(!bad.problem(target, shortRule()).isEmpty(), "C3: limits outside their range are refused");

    // Repeated meshes and the listing.
    auto near = a; near.vertices[7].p[0] += 1e-4; for (auto &v : near.vertices) v.id += 100; for (auto &f : near.facets) for (auto &v : f.v) v += 100;
    u.check(sameRelaxedMesh(a, near, 1.5, 1e-7), "C3: renumbering and a small shift are the same mesh");
    u.check(!sameRelaxedMesh(a, b, 1.5, 1e-7) && !sameRelaxedMesh(a, collapsed(a), 1.5, 1e-7), "C3: moved vertices or fewer facets are another mesh");
    auto flipped = a; flipped.facets[0].v[2] = 7 + 1; flipped.facets[0].v[1] = 9; u.check(!sameRelaxedMesh(a, flipped, 1.5, 1e-7), "C3: other connectivity is another mesh");
    auto energetic = a; energetic.energy += 1e-3; u.check(!sameRelaxedMesh(a, energetic, 1.5, 1e-7), "C3: another energy is another mesh");
    const auto text = loopListing({a}); const auto clean = model(); const auto read = parseMeshLoop(text, &clean, &why);
    u.check(read && read->mesh && read->measure.facets == 32 && !read->alternating, "C3: the listing parses " + why);
    auto apart = text; apart.replace("ml_state 16", "ml_state 17"); u.check(!parseMeshLoop(apart, &clean, &why) && !parseMeshLoop(text.section('\n', 1), &clean, &why), "C3: parts from different states are refused");
    const QJsonObject state{{"parameters", QJsonArray{QJsonObject{{"name", "fluid_relax_converged"}}, QJsonObject{{"name", "size"}}}}};
    u.check(convergenceReset(state) == "; fluid_relax_converged := 0" && convergenceReset({}).isEmpty(), "C3: only existing convergence flags are reset");

    // The loop on a scripted engine.
    struct Run { QJsonObject out; bool error = false; };
    const auto play = [&](ScriptedEngine &w, Mcp::MeshLoopRequest q, std::function<bool()> cancelled = [] { return false; }) {
        QTemporaryDir dir; Mcp::Policy policy; policy.addRoot(dir.path(), true); Mcp::EnginePool pool(policy, [] { return nullptr; }); Mcp::SessionManager sessions(pool, policy, dir.path());
        const auto id = sessions.addWorkspace(&w, "fake"); Run r; QEventLoop loop; bool replied = false; Mcp::ToolContext ctx; ctx.cancelled = cancelled;
        Mcp::runMeshLoop(sessions, id, q, ctx, [&](const Mcp::ToolResult &t) { r.out = t.structured; r.error = t.isError; replied = true; loop.quit(); });
        QTimer::singleShot(10000, &loop, &QEventLoop::quit); if (!replied) loop.exec();
        u.check(replied, "C3: the loop replies"); return r;
    };
    const auto said = [](const Run &r) { return r.out["outcome"].toString() + ' ' + r.out["cause"].toString() + ' ' + r.out["reason"].toString(); };
    const auto ended = [](const Run &r, const char *outcome, const char *cause) { return r.out["outcome"] == QJsonValue(outcome) && r.out["cause"] == QJsonValue(cause); };
    const auto currentRows = [](const Run &r) { int n = 0; for (const auto &v : r.out["cycles"].toArray()) n += v.toObject()["current"].toBool(); return n; };
    Mcp::MeshLoopRequest plain; plain.target.maxEdge = 1.5; plain.target.facetCap = 1000;
    auto cleaned = plain; cleaned.target.maxEdge = 3; cleaned.rule = shortRule(); cleaned.limits.cleanups = 4;
    { ScriptedEngine w; w.now = a; w.relaxations = {{a}, {mesh(sheet())}}; const auto r = play(w, plain); const auto last = r.out["final"].toObject();
      u.check(ended(r, "complete", "") && w.refinements == 1 && r.out["cycles"].toArray().size() == 2 && currentRows(r) == 1, "C3: refine, relax and pass: " + said(r));
      u.check(last["state_revision"] == QString::number(w.rev) && last["model_generation"] == QString::number(w.gen) && last["energy"].toObject()["result"] == "pass" && last["resolution"].toObject()["result"] == "pass", "C3: both tests are on the live revision"); }
    { ScriptedEngine w; w.now = a; w.relaxations = {{a, 1, 5000}}; const auto r = play(w, cleaned); u.check(ended(r, "incomplete", "iteration_budget") && w.commands.size() == 2 && r.out["final"].toObject()["resolution"].toObject()["result"] == "pass", "C3: unconverged energy stops before any change: " + said(r)); }
    { ScriptedEngine w; w.now = a; w.relaxations = {{a}, {mesh(sheet())}}; w.results = {collapsed(a)}; const auto r = play(w, cleaned);
      u.check(ended(r, "complete", "") && r.out["cleanups"].toArray().size() == 1 && r.out["used"].toObject()["cleanups"] == 1, "C3: clean, relax and pass: " + said(r)); }
    { ScriptedEngine w; w.now = a; w.relaxations = {{a}, {a}}; w.results = {collapsed(a)}; const auto r = play(w, cleaned); const auto o = r.out["oscillation"].toObject();
      u.check(ended(r, "incomplete", "oscillation") && o["kind"] == "repeated_state" && o["period"] == 1, "C3: a cleanup that relaxes back is a repeated state: " + said(r)); }
    { ScriptedEngine w; w.now = a; w.relaxations = {{a}, {b}, {a}, {b}}; w.results = {collapsed(a), collapsed(b, {1.5, 2.1, 0}), collapsed(a)}; const auto r = play(w, cleaned); const auto o = r.out["oscillation"].toObject();
      u.check(ended(r, "incomplete", "oscillation") && o["kind"] == "two_cycle" && o["level"] == "mesh" && r.out["used"].toObject()["cycles"] == 3, "C3: A, B, A is a two-cycle: " + said(r)); }
    { ScriptedEngine w; w.now = a; w.relaxations = {{a}, {a}}; w.results = {collapsed(a, {3.5, 2, 0})}; const auto r = play(w, cleaned);
      u.check(ended(r, "complete", "") && w.loads == 1 && r.out["final"].toObject()["mesh_quality"].toObject()["short_edges"] == 1, "C3: a restored cleanup is measured again and is not oscillation: " + said(r)); }
    { ScriptedEngine w; w.now = a; w.relaxations = {{a}, {a}}; bool stop = false; w.onRelax = [&] { stop = true; }; const auto r = play(w, plain, [&] { return stop; });
      u.check(ended(r, "cancelled", "stopped") && !r.error && r.out["final"].isNull() && w.refinements == 0, "C3: Stop is cancelled and leaves no result: " + said(r)); }
    { ScriptedEngine w; w.now = a; w.relaxations = {{a}}; w.results = {collapsed(a, {3.5, 2, 0})}; w.wrongLoad = true; const auto r = play(w, cleaned);
      u.check(r.error && ended(r, "error", "cleanup_halted") && r.out["final"].isNull() && currentRows(r) == 0, "C3: a halted cleanup ends the run: " + said(r)); }
    { ScriptedEngine w; w.now = a; w.appliedStudy = std::make_shared<const Fluid::GeneratedStudy>(); w.appliedGeneration = w.gen; const auto r = play(w, cleaned);
      u.check(r.error && w.commands.isEmpty() && r.out["error"].toString().contains("applied design"), "C3: cleanup refuses an applied design before any command"); }
}
