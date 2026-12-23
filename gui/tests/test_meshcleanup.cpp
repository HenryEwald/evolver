#include "meshsheet.h"
#include "unit.h"
#include <QEventLoop>
#include <QTimer>

// SE-FIT C2: metric, eligibility, acceptance rules and the checkpoint case on
// a scripted engine. The real engine is in se-fit-2/check-mesh-cleanup.py.
UNIT_SUITE(meshCleanup)
{
    QString why; const auto start = mesh(irregular()); const auto rule = shortRule();
    const auto read = parseCleanMesh(listing(start), model(), &why);
    u.check(read && identicalMesh(*read, start) && read->bodies.size() == 1, "C2: the listing round-trips " + why);
    if (!read) return;
    u.check(!parseCleanMesh(listing(start).chopped(8), model(), &why) && !parseCleanMesh(listing(start).replace("mc_begin 16", "mc_begin nan"), model(), &why), "C2: a truncated or non-finite listing is refused");
    const auto q = cleanupMetric(start, rule);
    u.check(q.shortEdges == 1 && q.poorTriangles == 0 && std::abs(q.shortestEdge - 0.1) < 1e-12, "C2: one short edge of 0.1");
    auto angles = CleanupRule(); angles.poorAngle = 44; u.check(cleanupMetric(mesh(sheet()), angles).poorTriangles == 0, "C2: right isosceles triangles pass 44 degrees");
    angles.poorAngle = 46; u.check(cleanupMetric(mesh(sheet()), angles).poorTriangles == 32, "C2: and all fail 46 degrees");

    // Eligibility.
    const auto pick = [&](const CleanMesh &m, const CleanupRule &r, CleanupOp op = CleanupOp::Collapse) { return cleanupCandidates(m, r, op, {}, 100); };
    const auto one = pick(start, rule);
    u.check(one.size() == 1 && cleanupCommand(start, CleanupOp::Collapse, one) == "{ delete edge[2112] }", "C2: the short interior edge is eligible");
    u.check(cleanupCandidates(start, rule, CleanupOp::Collapse, {one[0]}, 100).isEmpty(), "C2: a rejected edge is not tried again");
    bool pinnedClear = true; const auto all = pick(start, shortRule(10));
    for (const int i : all) for (const auto &v : start.vertices) if (v.isProtected && (v.id == start.edges[i].v[0] || v.id == start.edges[i].v[1])) pinnedClear = false;
    u.check(!all.isEmpty() && pinnedClear, "C2: no edge with a fixed end point is eligible");
    auto held = start; held.vertices[A].isProtected = true; u.check(pick(held, rule).isEmpty(), "C2: a constrained end point excludes the edge");
    held = start; held.edges[one[0]].isProtected = true; u.check(pick(held, rule).isEmpty(), "C2: a constrained edge is excluded");
    held = start; for (auto &f : held.facets) f.free = false; u.check(pick(held, rule).isEmpty(), "C2: constrained facets are excluded");
    auto touching = listing(start); touching.replace("mc_c 12 1 5 0", "mc_c 12 1 5 1");
    const auto touched = parseCleanMesh(touching, model(), &why); u.check(touched && pick(*touched, rule).isEmpty(), "C2: a vertex touching a one-sided constraint is excluded");
    auto over = listing(start); over.replace("mc_c 12 1 5 0", "mc_c 12 1 -0.5 0");
    const auto violated = parseCleanMesh(over, model(), &why); u.check(violated && violated->violation == 0.5 && !cleanToleranceProblem(*violated, *violated, rule).isEmpty(), "C2: a one-sided violation is measured with its sign");

    // Acceptance.
    const auto good = collapsed(start);
    auto v = judgeCleanup(start, good, start, rule); u.check(v.accepted, "C2: the collapse is accepted: " + v.reason);
    v = judgeCleanup(start, collapsed(start, {1.5, 2, 0}, 1.01), start, rule); u.check(!v.accepted && v.cause == "tolerance", "C2: a volume error over the limit is rejected");
    auto bad = good; bad.violation = 1e-3; v = judgeCleanup(start, bad, start, rule); u.check(v.cause == "tolerance", "C2: a constraint error over the limit is rejected");
    v = judgeCleanup(start, collapsed(start, {3.5, 2, 0}), start, rule); u.check(!v.accepted && v.cause == "orientation", "C2: an inverted facet is rejected: " + v.reason);
    bad = good; std::swap(bad.facets[0].front, bad.facets[0].back); v = judgeCleanup(start, bad, start, rule); u.check(v.cause == "bodies", "C2: a facet that changes sides is rejected");
    bad = good; std::swap(bad.facets[0].v[1], bad.facets[0].v[2]); v = judgeCleanup(start, bad, start, rule); u.check(!v.accepted, "C2: a reversed facet is rejected");
    bad = good; bad.vertices[0].p[0] += 1e-15; v = judgeCleanup(start, bad, start, rule); u.check(v.cause == "protected", "C2: a moved fixed vertex is rejected");
    bad = good; bad.vertices[8].on.clear(); v = judgeCleanup(start, bad, start, rule); u.check(v.cause == "constraints", "C2: a lost constraint is rejected");
    bad = good; bad.facets.removeLast(); v = judgeCleanup(start, bad, start, rule); u.check(v.cause == "topology", "C2: a missing facet is rejected");
    v = judgeCleanup(start, start, start, rule); u.check(v.cause == "metric", "C2: no improvement is rejected");
    auto both = rule; both.poorAngle = 30; v = judgeCleanup(mesh(sheet()), mesh(irregular()), start, both); u.check(!v.accepted && v.cause == "metric", "C2: a worse mesh is rejected");
    u.check(restoreProblem(start, start).isEmpty() && !restoreProblem(start, good).isEmpty(), "C2: the restore check accepts the same mesh only");
    bad = start; bad.vertices[7].p[1] += 1e-9; u.check(!restoreProblem(start, bad).isEmpty(), "C2: a shifted vertex fails the restore check");
    bad = start; std::swap(bad.facets[3].front, bad.facets[3].back); u.check(!restoreProblem(start, bad).isEmpty(), "C2: a flipped body side fails the restore check");
    for (auto r : {CleanupRule(), shortRule(0), shortRule(NAN)}) u.check(!r.problem().isEmpty(), "C2: an empty or zero rule is refused");
    auto swapOnly = rule; swapOnly.collapse = false; u.check(!swapOnly.problem().isEmpty(), "C2: swap without an angle is refused");

    // The case on a scripted engine.
    struct Run { QJsonObject out; bool error = false; };
    const auto play = [&](ScriptedEngine &w, std::function<bool()> cancelled = [] { return false; }) {
        QTemporaryDir dir; Mcp::Policy policy; policy.addRoot(dir.path(), true); Mcp::EnginePool pool(policy, [] { return nullptr; }); Mcp::SessionManager sessions(pool, policy, dir.path());
        const auto id = sessions.addWorkspace(&w, "fake"); Run r; QEventLoop loop; bool replied = false; Mcp::ToolContext ctx; ctx.cancelled = cancelled;
        Mcp::runMeshCleanup(sessions, id, rule, 5, 60, ctx, [&](const Mcp::ToolResult &t) { r.out = t.structured; r.error = t.isError; replied = true; loop.quit(); });
        QTimer::singleShot(10000, &loop, &QEventLoop::quit); if (!replied) loop.exec();
        u.check(replied && QDir(dir.path() + "/runs").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() == 1, "C2: the case replies and owns one folder");
        r.out["dumps"] = QDir(dir.path() + "/runs/" + QDir(dir.path() + "/runs").entryList(QDir::Dirs | QDir::NoDotAndDotDot).value(0)).entryList({"*.dmp"}).size();
        return r;
    };
    const auto said = [](const Run &r) { return r.out.value("outcome").toString() + ' ' + r.out.value("cause").toString() + ' ' + r.out.value("reason").toString(); };
    { ScriptedEngine w; w.now = start; w.results = {good}; const auto r = play(w);
      u.check(!r.error && r.out["outcome"] == "improved" && r.out["accepted"] == 1 && r.out["dumps"] == 2 && w.loads == 0 && r.out["relaxation_required"].toBool(), "C2: an improving trial is kept with its own checkpoint: " + said(r)); }
    { ScriptedEngine w; w.now = start; w.results = {collapsed(start, {3.5, 2, 0})}; const auto r = play(w);
      u.check(!r.error && r.out["outcome"] == "unchanged" && r.out["restores_verified"] == 1 && identicalMesh(w.now, start) && r.out["trials"].toArray()[0].toObject()["cause"] == "orientation", "C2: an inverted trial is restored: " + said(r)); }
    { ScriptedEngine w; w.now = start; w.results = {good}; w.failOperation = true; const auto r = play(w);
      u.check(r.error && r.out["outcome"] == "error" && r.out["restores_verified"] == 1 && identicalMesh(w.now, start) && r.out["reason"].toString().contains("1234"), "C2: an engine error restores the checkpoint: " + said(r)); }
    { ScriptedEngine w; w.now = start; w.results = {good}; bool stop = false; w.onOperation = [&] { stop = true; }; const auto r = play(w, [&] { return stop; });
      u.check(!r.error && r.out["outcome"] == "cancelled" && r.out["restores_verified"] == 1 && identicalMesh(w.now, start), "C2: Stop during a trial restores the checkpoint: " + said(r)); }
    // Each failed restore halts, and nothing is sent to the engine afterwards.
    const auto halts = [&](const char *what, std::function<void(ScriptedEngine &)> arrange, int listings) {
        ScriptedEngine w; w.now = start; w.results = {collapsed(start, {3.5, 2, 0}), good}; arrange(w); const auto r = play(w); int seen = 0, operations = 0;
        for (const auto &c : w.commands) { if (c.contains("mc_begin")) ++seen; if (c.contains("delete edge")) ++operations; }
        u.check(r.error && r.out["outcome"] == "halted" && r.out["cause"] == "restore_failed" && r.out["restores_verified"] == 0 && seen == listings && operations == 1 && r.out["after"].isNull(), QString("C2: %1 halts the case: ").arg(what) + said(r));
    };
    halts("a refused load", [](auto &w) { w.refuseLoad = true; }, 2);
    halts("a load error", [](auto &w) { w.tornLoad = true; }, 2);
    halts("a restored mesh that differs", [](auto &w) { w.wrongLoad = true; }, 3);
    halts("a changed checkpoint file", [](auto &w) { w.tamper = true; }, 2);
    { ScriptedEngine w; w.now = mesh(irregular(), 1.5); const auto r = play(w);
      u.check(r.error && r.out["cause"] == "tolerance" && w.commands.size() == 1, "C2: a model outside its tolerance is refused before any change: " + said(r)); }
}
