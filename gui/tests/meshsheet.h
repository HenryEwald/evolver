#pragma once
// A small sheet, its engine listings and a scripted engine, shared by the
// meshCleanup and meshLoop suites.
#include "fluid/meshcleanup.h"
#include "mcp/meshcleanup.h"
#include "mcp/sessions.h"
#include <QHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTimer>
#include <map>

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
    for (const auto &v : m.vertices) if (v.on.contains(1)) o += "mc_c" + d(v.id) + " 1 5" + d(v.hits.contains(1)) + '\n';
    for (const auto &v : m.vertices) for (const int b : v.boundaries) o += "mc_b" + d(v.id) + d(b) + '\n';
    for (const auto &e : m.edges) o += "mc_e" + d(e.id) + d(e.v[0]) + d(e.v[1]) + n(e.length) + d(e.isProtected) + '\n';
    for (const auto &f : m.facets) o += "mc_f" + d(f.id) + d(f.v[0]) + d(f.v[1]) + d(f.v[2]) + d(f.e[0]) + d(f.e[1]) + d(f.e[2]) + d(f.front) + d(f.back) + n(f.area) + '\n';
    for (const auto &f : m.facets) if (f.free) o += "mc_w" + d(f.id) + '\n';
    for (const auto &b : m.bodies) o += "mc_o" + d(b.id) + n(b.volume) + d(b.fixed) + n(b.target) + n(b.offset) + '\n';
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

// One relaxation of the coupled loop: the mesh it ends on and its last step.
struct Relaxed { CleanMesh mesh; double change = 1e-9; int steps = 5, alternations = 0; };
QString loopListing(const Relaxed &r, double tolerance = 1e-7)
{
    const auto n = [](double x) { return ' ' + QString::number(x, 'g', 17); }; int freeFacets = 0; for (const auto &f : r.mesh.facets) freeFacets += f.free;
    QString o = "ml_state" + n(r.mesh.energy) + QString(" %1\n").arg(r.alternations) + "mt_energy" + n(r.change) + n(tolerance) + QString(" %1 0\nmt_facets %2 %3\n").arg(r.steps).arg(r.mesh.facets.size()).arg(freeFacets);
    if (freeFacets) for (const auto &e : r.mesh.edges) o += QString("mt_edge %1").arg(e.id) + n(e.length) + QString(" %1 %2\n").arg(e.v[0]).arg(e.v[1]);
    return o + "mt_end\n" + listing(r.mesh);
}

// Plays the engine: the listing of the current mesh, dumps, reloads and one scripted result per operation.
class ScriptedEngine : public Mcp::Workspace {
public:
    CleanMesh now, dumped; QVector<CleanMesh> results; QStringList commands; qint64 rev = 1, gen = 1; int loads = 0;
    bool failOperation = false, refuseLoad = false, wrongLoad = false, tamper = false, tornLoad = false, occupied = false; QString loadError; std::function<void()> onOperation, onRelax; std::function<void(CleanMesh &)> onLoad;
    QVector<Relaxed> relaxations; int refinements = 0;
    QString id() const override { return "fake"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return occupied; }
    QString error() const override { return loadError; }
    qint64 revision() const override { return rev; }
    qint64 generation() const override { return gen; }
    void submit(const QString &text, const QString &, std::function<void(Mcp::CommandOutcome)> done) override
    {
        commands << text; ++rev; Mcp::CommandOutcome r; r.ok = true; r.outcome = "ok"; r.revision = rev;
        const auto quoted = text.mid(text.lastIndexOf('"', -2) + 1).chopped(1);
        if (text.contains("ml_older")) {
            if (relaxations.isEmpty()) { r.ok = false; r.outcome = "error"; r.error = "no scripted relaxation"; done(r); return; }
            const auto next = relaxations.takeFirst(); now = next.mesh; QFile f(quoted);
            if (f.open(QIODevice::WriteOnly)) f.write(loopListing(next).toUtf8());
            if (onRelax) onRelax();
        } else if (text == "{ 'r' }") ++refinements;
        else if (text.contains("mc_begin")) { QFile f(quoted); if (f.open(QIODevice::WriteOnly)) f.write(listing(now).toUtf8()); }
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
              {"counts", QJsonObject{{"constraints", "1"}, {"boundaries", "0"}, {"quantities", "0"}}}}, {});
    }
    void queryElements(const QJsonObject &, std::function<void(QJsonObject, QString)> done) override { done({}, "unused"); }
    void cancel() override {}
    QJsonObject capabilities() const override { return {}; }
    bool loadModel(const QString &, QString *why) override
    {
        ++loads; if (refuseLoad) { *why = "scripted refusal"; return false; }
        now = dumped; if (wrongLoad) now.vertices[6].p[0] += 1e-6;
        if (onLoad) onLoad(now);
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

