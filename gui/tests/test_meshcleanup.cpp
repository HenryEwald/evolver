#include "meshsheet.h"
#include "mcp/meshloop.h"
#include "unit.h"
#include <QCryptographicHash>
#include <QEventLoop>
#include <QJsonDocument>
#include <QUrl>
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

    // Swap (FIX-253): the diagonal of one flattened cell, and each of its four corners protected in turn.
    auto flat = sheet(); flat.p[7] = {1.65, 1.35, 0}; flat.p[11] = {1.35, 1.65, 0};
    CleanupRule thin; thin.poorAngle = 20; const auto patch = mesh(flat);
    const auto swaps = [&](const CleanMesh &m) { const auto found = pick(m, thin, CleanupOp::Swap); return found.isEmpty() ? QString() : cleanupCommand(m, CleanupOp::Swap, found); };
    u.check(swaps(patch) == "{ equiangulate edge[1612] }", "C2: a free poor diagonal is eligible for a swap");
    for (const int id : {7, 13, 8, 12}) {
        auto pinned = patch; for (auto &v : pinned.vertices) if (v.id == id) v.fixed = v.isProtected = true;
        u.check(swaps(pinned).isEmpty(), QString("C2: a fixed corner %1 excludes the swap").arg(id));
        auto wall = listing(patch); wall.replace(QString("mc_c %1 1 5 0").arg(id), QString("mc_c %1 1 5 1").arg(id));
        const auto resting = parseCleanMesh(wall, model(), &why); u.check(resting && swaps(*resting).isEmpty(), QString("C2: a corner %1 on a one-sided wall excludes the swap").arg(id));
    }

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

// FIX-254 to 257, 326 and 327: what a trial or a restore must not lose, and
// limits that do not depend on where the mesh is.
UNIT_SUITE(cleanupAcceptance)
{
    QString why; const auto start = mesh(irregular()); const auto rule = shortRule();
    auto walls = model(); walls.boundaries = {1, 2};
    const auto text = listing(start).replace("mc_c 12 1 5 0", "mc_c 12 1 5 1").replace("mc_e 1001 ", "mc_b 1 1\nmc_e 1001 ");
    const auto parsed = [&](const char *from, const char *to) { auto t = text; t.replace(from, to); auto m = parseCleanMesh(t, walls, &why); u.check(m && (t != text || !*from), QString("Listing with '%1' for '%2': ").arg(to, from).simplified() + why); return m.value_or(CleanMesh()); };
    const auto kept = parsed("", "");
    u.check(restoreProblem(kept, kept).isEmpty() && identicalMesh(kept, kept), "FIX-254: the same hits and boundary are accepted");
    const auto noHit = parsed("mc_c 12 1 5 1", "mc_c 12 1 5 0"), noBoundary = parsed("mc_b 1 1\n", ""), otherBoundary = parsed("mc_b 1 1\n", "mc_b 1 2\n");
    u.check(!restoreProblem(kept, noHit).isEmpty(), "FIX-254: a lost wall hit fails the restore check");
    u.check(!restoreProblem(kept, noBoundary).isEmpty(), "FIX-254: a lost boundary fails the restore check");
    u.check(!restoreProblem(kept, otherBoundary).isEmpty(), "FIX-254: another boundary fails the restore check");
    u.check(judgeCleanup(kept, noHit, kept, rule).cause == "protected" && judgeCleanup(kept, otherBoundary, kept, rule).cause == "protected", "FIX-254: a trial that loses a hit or a boundary is rejected for it");

    const auto play = [&](ScriptedEngine &w) {
        QTemporaryDir dir; Mcp::Policy policy; policy.addRoot(dir.path(), true); Mcp::EnginePool pool(policy, [] { return nullptr; }); Mcp::SessionManager sessions(pool, policy, dir.path());
        const auto id = sessions.addWorkspace(&w, "fake"); QJsonObject out; QEventLoop loop; bool replied = false; Mcp::ToolContext ctx; ctx.cancelled = [] { return false; };
        Mcp::runMeshCleanup(sessions, id, rule, 5, 60, ctx, [&](const Mcp::ToolResult &t) { out = t.structured; replied = true; loop.quit(); });
        QTimer::singleShot(10000, &loop, &QEventLoop::quit); if (!replied) loop.exec();
        u.check(replied, "The case replies"); return out;
    };
    const auto trial = [&](const char *what, bool changed, std::function<void(CleanMesh &)> alter) {
        ScriptedEngine w; w.now = start; auto m = start; alter(m); w.results = {m}; const auto r = play(w); const auto row = r["trials"].toArray()[0].toObject();
        u.check(row["result"] == (changed ? "restored" : "no_change") && r["restores_verified"] == int(changed) && w.loads == int(changed), QString("FIX-255: %1: ").arg(what) + row["result"].toString() + ' ' + row["reason"].toString());
    };
    trial("a truly unchanged trial is not restored", false, [](auto &) {});
    trial("a changed fixed flag is restored", true, [](auto &m) { m.vertices[A].fixed = true; });
    trial("a lost constraint is restored", true, [](auto &m) { m.vertices[A].on.clear(); });
    trial("a changed target volume is restored", true, [](auto &m) { m.bodies[0].target = 1.0001; });
    trial("a changed edge condition is restored", true, [](auto &m) { m.edges[20].isProtected = true; });
    trial("a changed facet condition is restored", true, [](auto &m) { m.facets[3].free = false; });
    trial("a volume drift over the limit is restored", true, [](auto &m) { m.bodies[0].volume = 1.01; });
    trial("a volume drift under the limit is restored", true, [](auto &m) { m.bodies[0].volume = 1.0001; });

    // Bodies 2 and 4 with other volumes come back from the reload as 1 and 2.
    auto two = start; two.bodies = {CleanMesh::Body{2, 1, 0, false}, CleanMesh::Body{4, 5, 0, false}};
    for (int i = 0; i < two.facets.size(); ++i) { two.facets[i].front = 2; two.facets[i].back = 4; }
    const auto renumber = [](CleanMesh &m) { m.bodies[0].id = 1; m.bodies[1].id = 2; for (auto &f : m.facets) { f.front = 1; f.back = 2; } };
    { ScriptedEngine w; w.now = two; w.results = {collapsed(two, {3.5, 2, 0})}; w.onLoad = renumber; const auto r = play(w);
      u.check(r["restores_verified"] == 1 && r["after"].toObject()["volume_error"] == "0", "FIX-256: renumbered bodies keep their own volume baseline: " + r["after"].toObject()["volume_error"].toString()); }
    { auto first = two, back = two; renumber(back); followBodies(first, two, back);
      auto drift = back; drift.bodies[0].volume = 1.002;
      u.check(cleanVolumeError(back, first) == 0 && std::abs(cleanVolumeError(drift, first) - 0.002) < 1e-12, "FIX-256: a small change in only the first body is measured");
      u.check(!cleanToleranceProblem(drift, first, rule).isEmpty() && !(cleanVolumeError(back, start) <= 1), "FIX-256: and refused, as is a body without a baseline"); }

    // A translation keeps every decision.
    const auto moved = [](CleanMesh m, double by) { for (auto &v : m.vertices) v.p[0] += by; return m; };
    for (const double by : {0.0, 1e3, 1e12}) {
        const auto at = moved(start, by); const QString where = QString(" at %1").arg(by); u.check(restoreProblem(at, at).isEmpty(), "FIX-257: the same mesh is accepted" + where);
        for (const double d : {0.1, 1e-9, 1e-11}) { auto bad = at; bad.vertices[7].p[1] += d; u.check(!restoreProblem(at, bad).isEmpty(), QString("FIX-257: a vertex displaced by %1 is refused").arg(d) + where); }
        auto last = at; for (auto &v : last.vertices) v.p[0] = std::nextafter(v.p[0], INFINITY); u.check(restoreProblem(at, last).isEmpty(), "FIX-257: coordinates that differ in the last digit are accepted" + where);
        auto bad = at; bad.bodies[0].volume = 2; u.check(!restoreProblem(at, bad).isEmpty(), "FIX-327: a volume of 2 for 1 is refused" + where);
        bad = at; bad.bodies[0].offset = 1; u.check(!restoreProblem(at, bad).isEmpty(), "FIX-327: another volume offset is refused" + where);
        bad = at; bad.bodies[0].volume += 1e-9; u.check(restoreProblem(at, bad).isEmpty(), "FIX-327: volume roundoff is accepted" + where);
    }

    // Quantities left out of the snapshot. The control has one deleted slot.
    QJsonObject state; { ScriptedEngine w; w.queryState([&](QJsonObject s, QString) { state = s; }); }
    const auto counted = [&](int listed, const char *slotCount, bool cut) {
        auto s = state; QJsonArray q; for (int i = 0; i < listed; ++i) q << QJsonObject{{"name", QString("q%1").arg(i)}, {"kind", "fixed"}};
        auto counts = s["counts"].toObject(); counts["quantities"] = slotCount;
        s["counts"] = counts; s["quantities"] = q; s["detail_truncated"] = cut; const auto m = cleanModel(s, &why); return m && m->fixedQuantities.size() == listed;
    };
    u.check(counted(3, "3", false) && counted(3, "3", true), "FIX-326: a complete quantity list is accepted, also when another list was cut");
    u.check(!counted(2, "3", true) && why.contains("quantity"), "FIX-326: an omitted quantity is refused: " + why);
    u.check(counted(2, "3", false), "FIX-326: a deleted slot is not an omitted quantity");
}

// FIX-258 to 260 and 328: whose model a restore may replace, the time it may
// take, and what the caller still holds after a failure.
UNIT_SUITE(cleanupRecovery)
{
    struct Run { QJsonObject out, record; QString summary, folder; bool error = false, digestHolds = false; QStringList files; };
    struct Setup { CleanupRule rule = shortRule(); int trials = 5; double timeout = 60, jobSeconds = 6 * 3600; bool loop = false; };
    const auto play = [&](ScriptedEngine &w, const Setup &q, std::function<void(ScriptedEngine &, const QString &folder)> onOperation = {}) {
        QTemporaryDir dir; Mcp::Policy policy; policy.addRoot(dir.path(), true); policy.budget.jobHours = q.jobSeconds / 3600;
        Mcp::EnginePool pool(policy, [] { return nullptr; }); Mcp::SessionManager sessions(pool, policy, dir.path());
        const auto id = sessions.addWorkspace(&w, "fake"); Run r; QEventLoop loop; bool replied = false; Mcp::ToolContext ctx; ctx.cancelled = [] { return false; };
        const auto folder = [&] { const QDir runs(dir.path() + "/runs"); return runs.filePath(runs.entryList({"mesh-cleanup-*"}, QDir::Dirs).value(0)); };
        if (onOperation) w.onOperation = [&] { onOperation(w, folder()); };
        const auto done = [&](const Mcp::ToolResult &t) {
            r.out = t.structured; r.error = t.isError; r.summary = t.summary; r.files = QDir(folder()).entryList(QDir::Files);
            const auto c = r.out.value("current_checkpoint").toObject(); QFile dump(QUrl(c["file"].toString()).toLocalFile());
            r.digestHolds = dump.open(QIODevice::ReadOnly) && c["sha256"].toString().toLatin1() == QCryptographicHash::hash(dump.readAll(), QCryptographicHash::Sha256).toHex();
            QFile record(folder() + "/cleanup.json"); if (record.open(QIODevice::ReadOnly)) r.record = QJsonDocument::fromJson(record.readAll()).object();
            replied = true; loop.quit();
        };
        if (q.loop) {
            Mcp::MeshLoopRequest l; l.target.maxEdge = 3; l.target.facetCap = 1000; l.rule = q.rule; l.limits.cleanups = 4; l.limits.trials = q.trials; l.timeout = q.timeout;
            Mcp::runMeshLoop(sessions, id, l, ctx, done);
        } else Mcp::runMeshCleanup(sessions, id, q.rule, q.trials, q.timeout, ctx, done);
        QTimer::singleShot(10000, &loop, &QEventLoop::quit); if (!replied) loop.exec();
        u.check(replied, "The case replies"); return r;
    };
    const auto said = [](const Run &r) { return r.out["outcome"].toString() + ' ' + r.out["cause"].toString() + ' ' + r.out["reason"].toString(); };
    const auto start = mesh(irregular()), inverted = collapsed(start, {3.5, 2, 0});

    // FIX-258. The scripted trial is judged at once; the reload waits for the first timer tick.
    for (const bool waits : {false, true}) for (const bool reloaded : {false, true}) {
        ScriptedEngine w; w.now = start; w.results = {inverted};
        const auto r = play(w, {}, [&](ScriptedEngine &e, const QString &) {
            const auto later = [&e, reloaded] { e.occupied = false; e.now.bodies[0].target = 7; ++e.rev; if (reloaded) ++e.gen; };
            if (waits) QTimer::singleShot(0, &e, [&e, later] { e.occupied = true; QTimer::singleShot(70, &e, later); }); else QTimer::singleShot(0, &e, later);
        });
        u.check(r.error && r.out["outcome"] == "halted" && r.out["cause"] == "model_changed" && r.out["after"].isNull() && w.loads == 0 && w.now.bodies[0].target == 7 && r.digestHolds,
                QString("FIX-258: a later %1%2 is kept: ").arg(reloaded ? "load" : "command", waits ? " that keeps the session busy" : "") + said(r));
    }
    { ScriptedEngine w; w.now = start; w.results = {inverted}; const auto r = play(w, {}, [&](ScriptedEngine &e, const QString &) { QTimer::singleShot(0, &e, [&e] { e.occupied = true; QTimer::singleShot(70, &e, [&e] { e.occupied = false; }); }); });
      u.check(!r.error && r.out["restores_verified"] == 1 && w.loads == 1 && identicalMesh(w.now, start), "FIX-258: a restore that only waits still completes: " + said(r)); }

    // FIX-260. 120 s for one listing is more than the whole allowance.
    for (const double allowance : {60.0, 119.0, 120.0, 21600.0}) {
        ScriptedEngine w; w.now = start; w.results = {inverted}; Setup q; q.timeout = 20; q.jobSeconds = allowance; const auto r = play(w, q);
        u.check(!r.error && r.out["outcome"] == "unchanged" && r.out["restores_verified"] == 1 && identicalMesh(w.now, start), QString("FIX-260: a restore is verified within an allowance of %1 s: ").arg(allowance) + said(r));
    }

    // FIX-259. Two short edges: the first trial is accepted, the second cannot be restored.
    auto pair = irregular(); pair.p[6] = {1.45, 1, 0}; pair.p[7] = {1.55, 1, 0}; const auto two = mesh(pair), kept = collapsed(two); auto drifted = kept; drifted.bodies[0].volume = 1.01;
    const auto block = [](ScriptedEngine &, const QString &folder) { QDir(folder).mkdir("cleanup.json"); };
    for (const bool lost : {false, true}) {
        ScriptedEngine w; w.now = two; w.relaxations = {{two}}; w.results = {kept, drifted}; w.wrongLoad = true; Setup q; q.loop = true;
        const auto r = play(w, q, lost ? std::function<void(ScriptedEngine &, const QString &)>(block) : nullptr); const auto pass = r.out["cleanups"].toArray()[0].toObject(); const QString when = lost ? " without a cleanup record: " : ": ";
        u.check(r.error && r.out["cause"] == "cleanup_halted" && pass["accepted"] == 1 && !r.out["start_mesh"].toString().isEmpty(), "FIX-259: the restore fails after an accepted trial" + when + said(r));
        u.check(r.digestHolds && r.out["current_checkpoint"].toObject()["file"].toString().endsWith("/checkpoint-1.dmp"), "FIX-259: the loop returns the last accepted checkpoint and its digest" + when + r.out["current_checkpoint"].toObject()["file"].toString());
        u.check(pass["current_checkpoint"] == r.out["current_checkpoint"] && pass["original_checkpoint"].toObject()["file"].toString().endsWith("/checkpoint-0.dmp"), "FIX-259: the cleanup row names both checkpoints" + when);
        u.check(pass["record"].isNull() == lost && pass["trials"].toArray().size() == (lost ? 2 : 0) && pass.contains("record_error") == lost, "FIX-328: the loop keeps the trials of a cleanup without a record" + when);
    }
    { ScriptedEngine w; w.now = start; w.relaxations = {{start}, {start}}; w.results = {inverted}; Setup q; q.loop = true; const auto r = play(w, q);
      u.check(r.out["outcome"] == "complete" && !r.out.contains("current_checkpoint"), "FIX-259: a verified restore asks for no recovery: " + said(r)); }

    // FIX-328. The engine declines every operation, so each trial leaves one row.
    Setup many; many.rule = shortRule(10); many.rule.poorAngle = 46; many.trials = 100;
    auto wide = start;   // three separate sheets
    for (int k = 1; k < 3; ++k) {
        auto m = start; const int by = 10000 * k;
        for (auto &v : m.vertices) { v.id += by; v.p[0] += 10 * k; }
        for (auto &e : m.edges) { e.id += by; for (auto &v : e.v) v += by; }
        for (auto &f : m.facets) { f.id += by; for (auto &v : f.v) v += by; for (auto &e : f.e) e += by; }
        wide.vertices += m.vertices; wide.edges += m.edges; wide.facets += m.facets; wide.energy += m.energy;
    }
    { ScriptedEngine w; w.now = wide; const auto r = play(w, many);
      u.check(!r.error && r.out["trials_run"].toInt() > 40 && r.out["trials"].toArray().size() == 40 && !r.out["record"].isNull() && !r.out.contains("record_error") && r.record["trials"].toArray().size() == r.out["trials_run"].toInt(), QString("FIX-328: with a record the reply lists the last 40 of %1 trials").arg(r.out["trials_run"].toInt())); }
    { ScriptedEngine w; w.now = wide; const auto r = play(w, many, block); const auto rows = r.out["trials"].toArray(); bool each = rows.size() == r.out["trials_run"].toInt(); for (int i = 0; i < rows.size(); ++i) each = each && rows[i].toObject()["trial"] == i + 1;
      u.check(r.out["record"].isNull() && rows.size() > 40 && each, QString("FIX-328: without a record the reply lists all %1 trials: %2").arg(r.out["trials_run"].toInt()).arg(rows.size()));
      u.check(!r.out["record_error"].toString().isEmpty() && r.summary.contains("record"), "FIX-328: the lost record is reported: " + r.summary);
      u.check(!r.error && r.out["outcome"] == "unchanged" && r.digestHolds && r.files == QStringList{"checkpoint-0.dmp"}, "FIX-328: the outcome and checkpoint are kept and no partial file is left: " + said(r) + ' ' + r.files.join(' ')); }
}
