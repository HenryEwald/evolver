#include "meshsheet.h"
#include "mcp/pointclassify.h"
#include "fluid/generator.h"
#include "unit.h"
#include <QDirIterator>
#include <QEventLoop>
#include <QJsonDocument>
#include <QTimer>

// SE-FIT C4: eligibility, the record, Stop and the separate saddle escape on
// scripted engines. The real engine is in se-fit-2/check-classify.py.
namespace {
class PointEngine : public Mcp::Workspace {
public:
    QStringList commands; QString trial = "pc_state 2 8 12 6\npc_trial 1e-9\npc_back 2\n", classify, perturb, refusal; std::function<void()> onSubmit;
    bool hessian = true, pressures = true, special = false; qint64 rev = 1, gen = 1;
    QString id() const override { return "fake"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    qint64 revision() const override { return rev; }
    qint64 generation() const override { return gen; }
    void submit(const QString &text, const QString &, std::function<void(Mcp::CommandOutcome)> done) override
    {
        commands << text; ++rev; Mcp::CommandOutcome r; r.ok = true; r.outcome = "ok"; r.revision = rev;
        const auto quoted = text.mid(text.lastIndexOf('"', -2) + 1).chopped(1); QFile f(quoted);
        if (text.contains("gui_newton") && !refusal.isEmpty()) { r.ok = false; r.outcome = "error"; r.error = refusal; }
        else if (f.open(QIODevice::WriteOnly)) f.write((text.contains("pc_trial") ? trial : text.contains("gui_newton") ? classify : text.contains("gui_side ") ? perturb : QString("saved state")).toUtf8());
        f.close(); if (onSubmit) onSubmit(); done(r);
    }
    void queryState(std::function<void(QJsonObject, QString)> done) override
    {
        done({{"model_present", true}, {"representation", "soapfilm"}, {"space_dimension", "3"}, {"total_energy", "2"}, {"capabilities", QJsonObject{{"hessian", hessian}}},
              {"second_order", QJsonObject{{"pressures_valid", pressures}, {"special_normal", special}, {"normal", true}}}, {"counts", QJsonObject{{"vertices", "8"}, {"edges", "12"}, {"facets", "6"}}}}, {});
    }
    void queryElements(const QJsonObject &, std::function<void(QJsonObject, QString)> done) override { done({}, "unused"); }
    void cancel() override {}
    QJsonObject capabilities() const override { return {}; }
    bool loadModel(const QString &, QString *) override { return false; }
    std::optional<Fluid::FluidDesign> design() const override { return {}; }
    bool replaceDesign(const Fluid::FluidDesign &, const QString &, QString *) override { return false; }
    QString transcriptPath() const override { return {}; }
};
QString printed(int negative, const QStringList &modes, const char *newton = "1e-9")
{
    QString s = QString("gui_cp_start 2 0.1 8 12 6\ngui_newton 1 %1 0\ngui_cp_probe\nEigencounts: %2 <, 0 ==, %3 >\n").arg(newton).arg(negative).arg(10 - negative);
    for (int i = 0; i < modes.size(); ++i) s += QString("gui_ritz %1 %2\n").arg(i + 1).arg(modes[i]);
    return s + "gui_cp_settings 1 1 0\ngui_cp_classify_restored 2\n";
}
QByteArray bytes(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
}
UNIT_SUITE(pointClassify)
{
    QTemporaryDir dir; Mcp::Policy policy; policy.addRoot(dir.path(), true);
    Mcp::EnginePool pool(policy, [] { return nullptr; }); Mcp::SessionManager sessions(pool, policy, dir.path());
    struct Run { QJsonObject out; bool error = false; QStringList source, copy; bool copyOpen = false; };
    int opened = 0;
    const auto play = [&](PointEngine &w, PointEngine *copy, std::function<void(Mcp::ToolContext, Mcp::ToolReply, Mcp::OpenState)> run, std::function<bool()> cancelled = [] { return false; }) {
        Run r; QEventLoop loop; bool replied = false; QPointer<PointEngine> live = copy; Mcp::ToolContext ctx; ctx.cancelled = cancelled;
        const auto done = [&](const Mcp::ToolResult &t) { r.out = t.structured; r.error = t.isError; replied = true; r.copyOpen = live && sessions.find(r.out["session"].toString()) == live; if (live) r.copy = live->commands; loop.quit(); };
        run(ctx, done, [&](const QString &, Mcp::ToolContext, std::function<void(const QString &, const QString &)> next) { ++opened; if (!live) next({}, "Engine limit reached"); else next(sessions.addWorkspace(live), {}); });
        QTimer::singleShot(10000, &loop, &QEventLoop::quit); if (!replied) loop.exec();
        r.source = w.commands; if (live) live->deleteLater(); u.check(replied, "C4: the case replies"); return r;
    };
    const auto classify = [&](PointEngine &w, PointEngine *copy, std::function<bool()> cancelled = [] { return false; }) {
        const auto id = sessions.addWorkspace(&w);
        return play(w, copy, [&, id](auto ctx, auto reply, auto open) { Mcp::runPointClassify(sessions, id, {}, ctx, reply, open); }, cancelled);
    };
    const auto ended = [](const Run &r, const char *outcome, const char *cause) { return r.out["outcome"] == QJsonValue(outcome) && r.out["cause"] == QJsonValue(cause); };
    const auto untouched = [](const Run &r) { return r.source.size() == 1 && r.source[0].startsWith("dump ") && r.out["source"].toObject()["unchanged"] == true && r.out["crossing"] == "not_evaluated" && r.out["escape"] == "not_run"; };
    const auto said = [](const Run &r) { return QString::fromUtf8(QJsonDocument(r.out).toJson(QJsonDocument::Compact)).left(700); };
    const auto engine = [](const QString &text = {}) { auto *e = new PointEngine; e->classify = text; return e; };
    QString saddle;
    { PointEngine w; const auto r = classify(w, engine(printed(0, {"3", "5"}))); const auto c = r.out["classification"].toObject();
      u.check(ended(r, "classified", "") && c["type"] == "minimum" && c["index"] == 0 && c["mode_count"] == 10 && untouched(r), "C4: a minimum: " + said(r));
      u.check(!c.contains("energy") && r.out["energy"].toObject()["result"] == "pass" && !r.out["energy"].toObject().contains("inertia"), "C4: inertia and energy are separate"); }
    { PointEngine w; const auto r = classify(w, engine(printed(1, {"-2", "3"}))); const auto c = r.out["classification"].toObject(); saddle = QUrl(r.out["record"].toString()).toLocalFile();
      u.check(ended(r, "classified", "") && c["type"] == "saddle" && c["index"] == 1 && c["inertia"].toObject()["negative"] == 1 && c["lowest_modes"].toArray()[0] == "-2" && untouched(r), "C4: a saddle: " + said(r));
      u.check(r.copy.size() == 2 && !r.copy.join(' ').contains("gui_side") && !saddle.isEmpty(), "C4: a saddle starts no escape"); }
    { PointEngine w; const auto r = classify(w, engine(printed(0, {"1e-7", "3"}))); u.check(ended(r, "classified", "") && r.out["classification"].toObject()["type"] == "marginal", "C4: marginal: " + said(r)); }
    { PointEngine w; auto *c = engine(); c->trial.replace("1e-9", "1e-3"); const auto r = classify(w, c); u.check(ended(r, "not_eligible", "not_converged") && r.copy.size() == 1 && r.out["classification"].isNull() && untouched(r), "C4: an unconverged state never reaches Classify: " + said(r)); }
    { PointEngine w; auto *c = engine(); c->trial.replace("1e-9", "nan"); u.check(ended(classify(w, c), "not_eligible", "not_converged"), "C4: a non-finite change is not converged"); }
    { PointEngine w; const auto r = classify(w, engine(printed(1, {"-2"}, "0.3"))); u.check(ended(r, "not_eligible", "not_critical") && r.out["classification"].isNull() && !r.out["newton"].isNull(), "C4: a failed Newton check gives no label: " + said(r)); }
    { PointEngine w; auto *c = engine(); c->trial.replace("8 12 6", "8 12 7"); u.check(ended(classify(w, c), "unavailable", "copy_differs"), "C4: a copy that differs is not classified"); }
    { PointEngine w; auto *c = engine(); c->special = true; u.check(ended(classify(w, c), "unavailable", "unsupported"), "C4: a Hessian setting lost by the copy is unavailable"); }
    for (int i = 0; i < 2; ++i) { PointEngine w; (i ? w.pressures : w.hessian) = false; const int before = opened; const auto r = classify(w, nullptr); u.check(!r.error && ended(r, "unavailable", "unsupported") && r.source.isEmpty() && opened == before, "C4: an unsupported session is unavailable and runs nothing: " + said(r)); }
    { PointEngine w; auto *c = engine(); c->refusal = "ERROR 1571: Method area_square has no Hessian available."; const auto r = classify(w, c); u.check(!r.error && ended(r, "unavailable", "engine_refused") && r.out["reason"].toString().contains("area_square"), "C4: an engine refusal is unavailable: " + said(r)); }
    { PointEngine w; const auto r = classify(w, nullptr); u.check(r.error && ended(r, "error", "copy") && untouched(r), "C4: no free engine is an error: " + said(r)); }
    { PointEngine w; bool stop = false; auto *c = engine(printed(1, {"-2"})); c->onSubmit = [&stop, c] { stop = c->commands.size() == 2; }; const auto r = classify(w, c, [&stop] { return stop; });
      u.check(ended(r, "cancelled", "stopped") && r.out["classification"].isNull() && untouched(r) && !r.error, "C4: Stop leaves the session and gives no label: " + said(r)); }

    // The escape runs only when asked, in its own session and folder.
    const auto escape = [&](const QString &record, const char *energies, int mode = 1) {
        PointEngine w; auto *c = engine(); c->perturb = QString("gui_side 1 1.99 0.01 0.05\ngui_relax 1 1 1.9\ngui_side_end 1 1 %1 1e-9\ngui_side_kept 1\ngui_cp_restored 2 2\n").arg(energies);
        QPointer<PointEngine> guard(c); auto r = play(w, c, [&](auto ctx, auto reply, auto open) { Mcp::EscapeRequest q; q.classification = record; q.mode = mode; Mcp::runSaddleEscape(sessions, q, ctx, reply, open); }); return r;
    };
    u.check(!saddle.isEmpty(), "C4: the saddle left a record"); if (saddle.isEmpty()) return;
    const auto state = QFileInfo(saddle).dir().filePath("state.dmp"); const auto record = bytes(saddle), dump = bytes(state);
    { const auto r = escape(saddle, "1.5 -0.5 3"); u.check(!r.error && ended(r, "branched", "") && r.copyOpen && r.out["relaxation"].toObject()["settled"] == true, "C4: the escape is a new open session: " + said(r)); }
    { const auto r = escape(saddle, "2 0 0.01"); u.check(ended(r, "returned", "no_descent") && r.out["session"].isNull(), "C4: a surface that comes back keeps no branch: " + said(r)); }
    u.check(!record.isEmpty() && bytes(saddle) == record && bytes(state) == dump, "C4: the saddle's record and state are unchanged");
    u.check(escape(saddle, "1.5 -0.5 3", 2).error, "C4: only a negative mode can be followed");
    { PointEngine w; const auto r = classify(w, engine(printed(0, {"3"}))); u.check(escape(QUrl(r.out["record"].toString()).toLocalFile(), "1.5 -0.5 3").error, "C4: a minimum cannot be escaped"); }
    { QFile f(state); if (f.open(QIODevice::Append)) f.write("x"); f.close(); const auto r = escape(saddle, "1.5 -0.5 3"); u.check(r.error && r.out["error"].toString().contains("changed"), "C4: a changed saddle state is refused: " + said(r)); }
}
