#include "fluid/meshcleanup.h"
#include "mcp/meshcleanup.h"
#include "mcp/sessions.h"
#include "unit.h"
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTimer>
#include <map>

// SE-FIT C2: metric, eligibility, acceptance rules and the checkpoint case on
// a scripted engine. The real engine is in se-fit-2/check-mesh-cleanup.py.
namespace {
using namespace Fluid;
using Point = std::array<double, 3>;
// A 4 by 4 square sheet with a fixed rim, one body in front.
struct Sheet { std::vector<Point> p; std::vector<std::array<int, 3>> t; };
Sheet sheet()
{
    Sheet s;
    for (int j = 0; j < 5; ++j) for (int i = 0; i < 5; ++i) s.p.push_back({double(i), double(j), 0});
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) { const int a = 5 * j + i; s.t.push_back({a, a + 1, a + 6}); s.t.push_back({a, a + 6, a + 5}); }
    return s;
}
constexpr int A = 11, B = 12;   // interior neighbours at (1,2) and (2,2)
CleanModel model() { CleanModel m; m.freeFacet = "fixed == 0"; m.constraints = {{1, true, false, false}}; return m; }
double dist(const Point &a, const Point &b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }
CleanMesh mesh(const Sheet &s, double volume = 1)
{
    CleanMesh m; std::map<std::pair<int, int>, int> ids;
    for (int i = 0; i < int(s.p.size()); ++i) {
        bool used = false; for (const auto &t : s.t) for (int v : t) used = used || v == i;
        if (!used) continue;
        CleanMesh::Vertex v; v.id = i + 1; for (int k = 0; k < 3; ++k) v.p[k] = s.p[i][k];
        v.fixed = v.isProtected = i < 5 || i >= 20 || i % 5 == 0 || i % 5 == 4; v.on = {1}; m.vertices << v;
    }
    int number = 0;
    for (const auto &t : s.t) {
        CleanMesh::Facet f; f.id = ++number; f.front = 1; f.free = true;
        for (int k = 0; k < 3; ++k) {
            const auto key = std::minmax(t[k], t[(k + 1) % 3]); const int id = 1000 + 100 * key.first + key.second;
            if (!ids.count(key)) { ids[key] = id; m.edges << CleanMesh::Edge{id, {key.first + 1, key.second + 1}, dist(s.p[key.first], s.p[key.second]), false}; }
            f.v[k] = t[k] + 1; f.e[k] = id;
        }
        const auto &a = s.p[t[0]], &b = s.p[t[1]], &c = s.p[t[2]];
        f.area = std::abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) / 2; m.energy += f.area; m.facets << f;
    }
    m.bodies << CleanMesh::Body{1, volume, 1, true}; return m;
}
QString listing(const CleanMesh &m)
{
    QString o = "header\nmc_begin " + QString::number(m.energy, 'g', 17) + '\n'; const auto n = [](double x) { return ' ' + QString::number(x, 'g', 17); }; const auto d = [](qint64 x) { return ' ' + QString::number(x); };
    for (const auto &v : m.vertices) o += "mc_v" + d(v.id) + n(v.p[0]) + n(v.p[1]) + n(v.p[2]) + d(v.fixed) + '\n';
    for (const auto &v : m.vertices) if (v.on.contains(1)) o += "mc_c" + d(v.id) + " 1 5" + d(v.touches) + '\n';
    for (const auto &e : m.edges) o += "mc_e" + d(e.id) + d(e.v[0]) + d(e.v[1]) + n(e.length) + d(e.isProtected) + '\n';
    for (const auto &f : m.facets) o += "mc_f" + d(f.id) + d(f.v[0]) + d(f.v[1]) + d(f.v[2]) + d(f.e[0]) + d(f.e[1]) + d(f.e[2]) + d(f.front) + d(f.back) + n(f.area) + '\n';
    for (const auto &f : m.facets) if (f.free) o += "mc_w" + d(f.id) + '\n';
    for (const auto &b : m.bodies) o += "mc_o" + d(b.id) + n(b.volume) + d(b.fixed) + n(b.target) + '\n';
    return o + "mc_end\n";
}
// The irregular sheet: B sits next to A.
Sheet irregular() { auto s = sheet(); s.p[A] = {1.45, 2, 0}; s.p[B] = {1.55, 2, 0}; return s; }
CleanMesh collapsed(const CleanMesh &before, Point middle = {1.5, 2, 0}, double volume = 1)
{
    // As the engine does it: B becomes A at the middle; facets and edges keep their numbers.
    auto m = before; const auto at = [&](qint64 id) -> CleanMesh::Vertex & { for (auto &v : m.vertices) if (v.id == id) return v; return m.vertices[0]; };
    for (int k = 0; k < 3; ++k) at(A + 1).p[k] = middle[k];
    QHash<qint64, qint64> merged; QVector<CleanMesh::Facet> left; qint64 gone = 0;
    for (const auto &e : m.edges) if (e.v[0] == A + 1 && e.v[1] == B + 1) gone = e.id;
    for (const auto &f : m.facets) {
        if (f.e[0] != gone && f.e[1] != gone && f.e[2] != gone) { left << f; continue; }
        QVector<qint64> pair; for (const auto e : f.e) if (e != gone) pair << e;
        merged[pair[1]] = pair[0];
    }
    for (auto &f : left) for (int k = 0; k < 3; ++k) { if (f.v[k] == B + 1) f.v[k] = A + 1; f.e[k] = merged.value(f.e[k], f.e[k]); }
    m.facets = left;
    m.vertices.removeIf([](const auto &v) { return v.id == B + 1; }); m.edges.removeIf([&](const auto &e) { return e.id == gone || merged.contains(e.id); });
    for (auto &e : m.edges) {
        for (auto &v : e.v) if (v == B + 1) v = A + 1;
        const auto &a = at(e.v[0]), &b = at(e.v[1]); e.length = std::hypot(a.p[0] - b.p[0], a.p[1] - b.p[1], a.p[2] - b.p[2]);
    }
    for (auto &f : m.facets) { const auto &a = at(f.v[0]), &b = at(f.v[1]), &c = at(f.v[2]); f.area = std::abs((b.p[0] - a.p[0]) * (c.p[1] - a.p[1]) - (b.p[1] - a.p[1]) * (c.p[0] - a.p[0])) / 2; }
    m.bodies[0].volume = volume; return m;
}
CleanupRule shortRule(double length = 0.5) { CleanupRule r; r.shortEdge = length; return r; }

// Plays the engine: the listing of the current mesh, dumps, reloads and one scripted result per operation.
class ScriptedEngine : public Mcp::Workspace {
public:
    CleanMesh now, dumped; QVector<CleanMesh> results; QStringList commands; qint64 rev = 1, gen = 1; int loads = 0;
    bool failOperation = false, refuseLoad = false, wrongLoad = false, tamper = false, tornLoad = false; QString loadError; std::function<void()> onOperation;
    QString id() const override { return "fake"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    QString error() const override { return loadError; }
    qint64 revision() const override { return rev; }
    qint64 generation() const override { return gen; }
    void submit(const QString &text, const QString &, std::function<void(Mcp::CommandOutcome)> done) override
    {
        commands << text; ++rev; Mcp::CommandOutcome r; r.ok = true; r.outcome = "ok"; r.revision = rev;
        const auto quoted = text.mid(text.lastIndexOf('"', -2) + 1).chopped(1);
        if (text.contains("mc_begin")) { QFile f(quoted); if (f.open(QIODevice::WriteOnly)) f.write(listing(now).toUtf8()); }
        else if (text.startsWith("dump")) { dumped = now; QFile f(quoted); if (f.open(QIODevice::WriteOnly)) f.write(listing(now).toUtf8()); last = quoted; }
        else {
            if (!results.isEmpty()) now = results.takeFirst();
            if (failOperation) { r.ok = false; r.outcome = "error"; r.error = "ERROR 1234: scripted"; }
            if (tamper) { QFile f(last); if (f.open(QIODevice::Append)) f.write("x"); }
            if (onOperation) onOperation();
        }
        done(r);
    }
    void queryState(std::function<void(QJsonObject, QString)> done) override
    {
        done({{"model_present", true}, {"representation", "soapfilm"}, {"model_type", "linear"}, {"space_dimension", "3"}, {"capabilities", QJsonObject{{"torus", false}, {"symmetry_group", false}}},
              {"constraints", QJsonArray{QJsonObject{{"number", "1"}, {"nonnegative", true}, {"nonpositive", false}, {"global", false}}}}, {"boundaries", QJsonArray()}, {"quantities", QJsonArray()},
              {"counts", QJsonObject{{"constraints", "1"}, {"boundaries", "0"}}}}, {});
    }
    void queryElements(const QJsonObject &, std::function<void(QJsonObject, QString)> done) override { done({}, "unused"); }
    void cancel() override {}
    QJsonObject capabilities() const override { return {}; }
    bool loadModel(const QString &, QString *why) override
    {
        ++loads; if (refuseLoad) { *why = "scripted refusal"; return false; }
        now = dumped; if (wrongLoad) now.vertices[6].p[0] += 1e-6;
        if (tornLoad) loadError = "scripted load error";
        ++gen; ++rev; return true;
    }
    std::optional<FluidDesign> design() const override { return {}; }
    bool replaceDesign(const FluidDesign &, const QString &, QString *) override { return false; }
    QString transcriptPath() const override { return {}; }
private:
    QString last;
};
}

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
