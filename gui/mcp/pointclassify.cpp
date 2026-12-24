#include "pointclassify.h"
#include "sessions.h"
#include "tools_core.h"
#include "tools_study.h"
#include "../actions.h"
#include "../fluid/generator.h"
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QPointer>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
namespace Mcp {
namespace {
QString exact(double x) { return QString::number(x, 'g', 17); }
QJsonValue number(double x) { return std::isfinite(x) ? QJsonValue(exact(x)) : QJsonValue(QJsonValue::Null); }
QString sha256(const QString &path)
{
    QFile f(path); QCryptographicHash h(QCryptographicHash::Sha256);
    return f.open(QIODevice::ReadOnly) && h.addData(&f) ? QString::fromLatin1(h.result().toHex()) : QString();
}
bool near(double a, double b) { return std::isfinite(a) && std::isfinite(b) && std::fabs(a - b) <= 1e-9 * std::max(1.0, std::fabs(a)); }
QString typeKey(Critical::PointType t)
{
    return t == Critical::PointType::Minimum ? "minimum" : t == Critical::PointType::Saddle ? "saddle" : t == Critical::PointType::Marginal ? "marginal" : "none";
}
// Shared by both cases: the run folder and one private session on a saved state.
struct PrivateState {
    SessionManager &sessions; QPointer<SessionManager> owner; ToolContext ctx; ToolReply reply; OpenState open; QString tool;
    QString folder, copy; double timeout; QElapsedTimer clock;
    PrivateState(SessionManager &s, ToolContext c, ToolReply r, OpenState o, QString name, double seconds)
        : sessions(s), owner(&s), ctx(std::move(c)), reply(std::move(r)), open(std::move(o)), tool(std::move(name)), timeout(seconds)
    {
        if (!open) open = [&s](const QString &path, ToolContext context, std::function<void(const QString &, const QString &)> done) {
            s.open({{"model", path}}, context, [done](const ToolResult &r) { r.isError ? done({}, r.summary) : done(r.structured.value("session").toString(), {}); });
        };
        clock.start();
    }
    // Not positive once the limit is reached. A new phase asks onTime() first,
    // so that none starts with time the caller did not give (FIX-249).
    double left() const { return timeout - clock.elapsed() / 1000.0; }
    double allowance() const { return std::max(0.001, left()); }
    void refuse(const QString &why) { reply({{{"error", why}}, why, {}, true}); }
    bool makeFolder(const QString &stem, const QString &record, QString *why)
    {
        folder = QDir(sessions.project).filePath("runs/" + stem + QUuid::createUuid().toString(QUuid::Id128).left(12));
        if (sessions.policy.canWrite(folder + "/" + record, why) && !QFileInfo::exists(folder) && QDir().mkpath(folder)) return true;
        if (why->isEmpty()) *why = "Cannot create the run folder";
        return false;
    }
    // Runs a command in the private session with its output redirected to a file.
    // Attribute definitions must stay outside the redirected block.
    void capture(const QString &command, std::function<void(const ToolResult &, const QString &)> next)
    {
        const auto path = QDir(folder).filePath("output.txt"); QFile::remove(path);
        runWorkspaceCommand(sessions, copy, command + " >>> " + Actions::quoteString(path), ctx, [path, next](const ToolResult &r) {
            QFile f(path); QString text; if (f.open(QIODevice::ReadOnly)) { text = QString::fromUtf8(f.readAll()); f.close(); }
            QFile::remove(path); next(r, text);
        }, allowance(), tool);
    }
    void closeCopy() { if (owner && !copy.isEmpty()) sessions.close(copy); copy.clear(); }
    // The whole record or none of it. On failure the reply says why and names
    // the saved state, if there is one, since no record points to it (FIX-250).
    bool write(const QString &name, QJsonObject &o, const QString &state)
    {
        const auto path = QDir(folder).filePath(name); QString why;
        const bool ok = writeStudyFiles(sessions, {{path, QJsonDocument(o).toJson()}}, false, &why);
        o["record"] = ok ? QJsonValue(QUrl::fromLocalFile(path).toString()) : QJsonValue(QJsonValue::Null);
        if (ok) return true;
        o["record_error"] = name + " was not saved: " + (why.isEmpty() ? QString("Cannot write output file") : why);
        if (QFileInfo(state).size() > 0) o["recovery"] = QUrl::fromLocalFile(state).toString();
        return false;
    }
};
QString reasonOf(const ToolResult &r) { auto s = r.structured.value("error").toString(); return (s.isEmpty() ? r.summary : s).simplified(); }

class ClassifyCase : public std::enable_shared_from_this<ClassifyCase>, PrivateState {
public:
    QPointer<Workspace> w; QString session; ClassifyRequest q; qint64 generation = 0, revision = 0;
    QString saved, hash; double energy = NAN, change = NAN; QJsonObject counts, second;
    std::optional<Critical::ClassifyResult> result; Critical::Verdict verdict;
    ClassifyCase(SessionManager &s, QString id, ClassifyRequest r, ToolContext c, ToolReply done, OpenState o)
        : PrivateState(s, std::move(c), std::move(done), std::move(o), "point_classify", r.timeout), w(s.find(id)), session(std::move(id)), q(std::move(r)) {}
    void start()
    {
        if (!w) { refuse("Unknown session"); return; }
        if (w->busy()) { refuse("busy"); return; }
        w->adoptHostApply(); auto self = shared_from_this();
        w->queryNumericalState([self](QJsonObject state, QString why) {
            if (!why.isEmpty()) { self->refuse(why); return; }
            if (!self->w || !self->owner) { self->refuse("Session closed"); return; }
            self->eligible(state);
        });
    }
    void eligible(const QJsonObject &state)
    {
        QString why;
        if (!makeFolder("classify-", "classification.json", &why)) { refuse(why); return; }
        generation = w->generation(); revision = w->revision();
        if (!onTime()) return;
        const auto *spec = Actions::find("analysis.eigenprobe");
        const auto status = spec ? Actions::availability(*spec, state, true) : Actions::Status();
        if (!spec || !status.usable() || status.state == Actions::Availability::Unknown) { finish("unavailable", "unsupported", status.explanation.isEmpty() ? "The engine does not report whether it can classify this model" : status.explanation); return; }
        const int dimension = state.value("space_dimension").toString().toInt();
        if (dimension != 2 && dimension != 3) { finish("unavailable", "unsupported", "Classify needs a model in two or three dimensions"); return; }
        bool ok = false; energy = state.value("total_energy").toString().toDouble(&ok);
        if (!ok || !std::isfinite(energy)) { finish("unavailable", "unsupported", "The engine published no finite energy"); return; }
        counts = state.value("counts").toObject(); second = state.value("second_order").toObject();
        if (w->appliedStudy && w->appliedGeneration == w->generation()) {
            for (const auto &list : w->appliedStudy->pinQuantities) q.options.study.pins += list;
            q.options.study.gapConstant = w->appliedStudy->gapConstant;
        }
        saved = QDir(folder).filePath("state.dmp"); auto self = shared_from_this();
        runWorkspaceCommand(sessions, session, "dump " + Actions::quoteString(saved), ctx, [self](const ToolResult &r) {
            if (self->w) { self->generation = self->w->generation(); self->revision = self->w->revision(); }
            if (!self->proceed(r)) return;
            self->hash = sha256(self->saved);
            if (self->hash.isEmpty() || QFileInfo(self->saved).size() <= 0) { self->finish("error", "engine_error", "The state was not saved"); return; }
            if (!self->onTime()) return;
            self->ctx.progress(1, 3, "State saved; checking convergence on a copy");
            self->open(self->saved, self->ctx, [self](const QString &id, const QString &why) {
                self->copy = id;
                if (self->ctx.cancelled()) { self->finish("cancelled", "stopped", "The check was stopped"); return; }
                if (id.isEmpty()) { self->finish("error", "copy", "The saved state could not be opened in a private session: " + why); return; }
                if (self->onTime()) self->trial();
            });
        }, allowance(), tool);
    }
    bool onTime()
    {
        if (ctx.cancelled()) finish("cancelled", "stopped", "The check was stopped");
        else if (left() <= 0) finish("error", "time_budget", "The time limit was reached");
        else return true;
        return false;
    }
    bool proceed(const ToolResult &r)
    {
        if (ctx.cancelled()) finish("cancelled", "stopped", "The check was stopped");
        else if (r.structured.value("outcome") == QJsonValue("timeout")) finish("error", "time_budget", "The time limit was reached");
        else if (r.isError) finish("error", "engine_error", reasonOf(r));
        else return true;
        return false;
    }
    // One step on the copy tests the energy; the saved shape is then put back.
    void trial()
    {
        auto *c = sessions.find(copy); if (!c) { finish("error", "copy", "The private session closed"); return; }
        auto self = shared_from_this();
        c->queryNumericalState([self](QJsonObject state, QString why) {
            if (!why.isEmpty()) { self->finish("error", "copy", why); return; }
            if (!self->onTime()) return;
            for (const char *key : {"special_normal", "squared_gradient"})
                if (state.value("second_order").toObject().value(key) != self->second.value(key)) { self->finish("unavailable", "unsupported", QString("The saved state does not carry the Hessian setting %1").arg(key)); return; }
            const auto e = Critical::engineState(state); self->q.options.engine = e; self->q.options.engine.autopop = self->q.options.engine.autochop = false;
            self->capture(Critical::definitions() + "{ autopop off; autochop off; pc_energy := total_energy; pc_scale := scale; printf \"pc_state %.17g %d %d %d\\n\", total_energy, vertex_count, edge_count, facet_count; "
                + Critical::saveSurface(e, "gui_cp_c") + "; 'g' 1; printf \"pc_trial %.17g\\n\", abs(total_energy - pc_energy); " + Critical::loadSurface(e, "gui_cp_c") + "; scale := pc_scale; printf \"pc_back %.17g\\n\", total_energy }",
                [self](const ToolResult &r, const QString &text) { if (self->proceed(r)) self->tried(text); });
        });
    }
    void tried(const QString &text)
    {
        static const QRegularExpression first("pc_state (\\S+) (\\d+) (\\d+) (\\d+)"), step("pc_trial (\\S+)"), back("pc_back (\\S+)");
        const auto a = first.match(text), b = step.match(text), c = back.match(text);
        if (!a.hasMatch() || !b.hasMatch() || !c.hasMatch()) { finish("error", "listing", "The convergence check printed no result"); return; }
        const double before = a.captured(1).toDouble();
        if (!near(energy, before) || a.captured(2) != counts.value("vertices").toString() || a.captured(3) != counts.value("edges").toString() || a.captured(4) != counts.value("facets").toString()) {
            finish("unavailable", "copy_differs", "The saved copy does not have the session's energy and element counts, so it cannot stand in for it"); return;
        }
        bool ok = false; change = b.captured(1).toDouble(&ok); if (!ok) change = NAN;
        if (!(change <= q.tolerance)) { finish("not_eligible", "not_converged", QString("One more step changes the energy by %1, above the tolerance %2. Relax first").arg(b.captured(1), exact(q.tolerance))); return; }
        if (!near(before, c.captured(1).toDouble())) { finish("error", "copy", "The copy could not be put back after the convergence check"); return; }
        if (!onTime()) return;
        ctx.progress(2, 3, "Converged; counting Hessian modes on the copy"); auto self = shared_from_this();
        capture(Critical::classifyCommand(q.options), [self](const ToolResult &r, const QString &text) {
            if (r.isError && !self->ctx.cancelled() && r.structured.value("outcome") == QJsonValue("error")) { self->finish("unavailable", "engine_refused", "The engine could not classify this model: " + reasonOf(r)); return; }
            if (!self->proceed(r)) return;
            const Critical::Thresholds limits; const auto read = Critical::parseClassify(text, limits.zero, self->q.options);
            if (!read.valid) { self->finish("error", "listing", "Classify did not finish: " + read.error); return; }
            self->result = read; self->verdict = Critical::verdict(read, limits);
            const auto type = self->verdict.type;
            if (type == Critical::PointType::NotCritical || type == Critical::PointType::Unknown) self->finish("not_eligible", "not_critical", self->verdict.certificate + ". " + self->verdict.explanation);
            else self->finish("classified", "", self->verdict.label + ", " + self->verdict.certificate);
        });
    }
    void finish(const QString &outcome, const QString &cause, QString reason)
    {
        closeCopy(); const QJsonValue none(QJsonValue::Null); if (reason.endsWith('.')) reason.chop(1);
        QJsonValue classification = none, newton = none;
        if (result) {
            const auto &r = *result; QJsonArray steps, modes; for (double v : r.newtonSteps) steps.append(number(v)); for (double v : r.ritz) modes.append(number(v));
            newton = QJsonObject{{"steps_mean_edges", steps}, {"limit", exact(Critical::Thresholds().newton)}};
            if (outcome == "classified") classification = QJsonObject{{"type", typeKey(verdict.type)}, {"index", r.negative}, {"label", verdict.label}, {"note", verdict.explanation},
                {"inertia", QJsonObject{{"negative", r.negative}, {"zero", r.zero}, {"positive", r.positive}}}, {"mode_count", r.negative + r.zero + r.positive}, {"lowest_modes", modes},
                {"settings", QJsonObject{{"linear_metric", r.linearMetric}, {"hessian_normal", r.normalModes}, {"gap_off", r.gapOff}, {"pins", QJsonArray::fromStringList(q.options.study.pins)}, {"gap_constant", exact(q.options.study.gapConstant)},
                    {"zero", exact(Critical::Thresholds().zero)}, {"marginal", exact(Critical::Thresholds().marginal)}}}};
        }
        const bool kept = !hash.isEmpty(), same = w && w->generation() == generation && w->revision() == revision;
        QJsonObject o{{"schema", 1}, {"outcome", outcome}, {"cause", cause}, {"reason", reason + "."}, {"classification", classification}, {"newton", newton},
            {"energy", QJsonObject{{"value", number(energy)}, {"change", number(change)}, {"tolerance", exact(q.tolerance)}, {"result", std::isfinite(change) ? change <= q.tolerance ? "pass" : "fail" : "unknown"}}},
            {"crossing", "not_evaluated"}, {"escape", "not_run"},
            {"source", QJsonObject{{"session", session}, {"model_generation", QString::number(generation)}, {"state_revision", QString::number(revision)}, {"unchanged", same},
                {"state", kept ? QJsonValue("state.dmp") : none}, {"sha256", kept ? QJsonValue(hash) : none}}}};
        QString said = outcome;
        if (!write("classification.json", o, kept ? saved : QString()) && outcome == "classified") {
            said = "error"; reason = "The point was classified, but " + o["record_error"].toString();
            o["outcome"] = said; o["cause"] = "record"; o["reason"] = reason + "."; o["classification"] = none;
        }
        const bool bad = said == "error"; if (bad) o["error"] = reason;
        reply({o, said + ": " + reason + ".", {}, bad});
    }
};

class EscapeCase : public std::enable_shared_from_this<EscapeCase>, PrivateState {
public:
    EscapeRequest q; Critical::PerturbOptions options; QString state, hash; std::optional<Critical::PerturbSide> side;
    EscapeCase(SessionManager &s, EscapeRequest r, ToolContext c, ToolReply done, OpenState o)
        : PrivateState(s, std::move(c), std::move(done), std::move(o), "saddle_escape_start", r.timeout), q(std::move(r)) {}
    void start()
    {
        QString why; const auto path = sessions.policy.resolve(q.classification, sessions.project); QFile f(path);
        if (!sessions.policy.canRead(path, &why) || !f.open(QIODevice::ReadOnly) || f.size() > 1 << 20) { refuse(why.isEmpty() ? "Classification record not found" : why); return; }
        const auto o = QJsonDocument::fromJson(f.readAll()).object(), c = o.value("classification").toObject(), source = o.value("source").toObject(), settings = c.value("settings").toObject(); f.close();
        if (o.value("schema") != QJsonValue(1) || o.value("outcome") != QJsonValue("classified") || c.value("type") != QJsonValue("saddle")) { refuse("Only a recorded saddle can be escaped"); return; }
        const auto modes = c.value("lowest_modes").toArray(); bool ok = false, gap = false; options.lambda = modes.at(q.mode - 1).toString().toDouble(&ok);
        if (q.mode < 1 || !ok || !(options.lambda < -Critical::Thresholds().zero)) { refuse("mode must name one of the record's negative modes"); return; }
        static const QRegularExpression name("^[A-Za-z_][A-Za-z_0-9]*$");
        for (const auto &v : settings.value("pins").toArray()) { if (!name.match(v.toString()).hasMatch()) { refuse("The record names an invalid quantity"); return; } options.study.pins << v.toString(); }
        options.study.gapConstant = settings.value("gap_constant").toString().toDouble(&gap); if (!gap || !std::isfinite(options.study.gapConstant)) { refuse("The record is incomplete"); return; }
        options.linearMetric = settings.value("linear_metric").toBool(); options.normalModes = settings.value("hessian_normal").toBool();
        options.mode = q.mode; options.amplitude = q.amplitude; options.plus = q.sign > 0; options.minus = !options.plus; options.tolerance = q.tolerance; options.maxSteps = q.steps; options.classify = false;
        // The branch starts from its own copy of the exact bytes that were classified.
        const auto original = QFileInfo(path).dir().filePath("state.dmp"); hash = source.value("sha256").toString();
        if (!sessions.policy.canRead(original, &why)) { refuse(why); return; }
        if (hash.isEmpty() || sha256(original) != hash) { refuse("The saved saddle state is missing or changed since it was classified"); return; }
        if (!makeFolder("saddle-escape-", "branch.json", &why)) { refuse(why); return; }
        state = QDir(folder).filePath("start.dmp");
        if (!QFile::copy(original, state) || sha256(state) != hash) { finish("error", "copy", "The saddle state could not be copied"); return; }
        if (!onTime()) return;
        auto self = shared_from_this(); ctx.progress(0, 2, "Opening the new branch");
        open(state, ctx, [self](const QString &id, const QString &why) {
            self->copy = id;
            if (self->ctx.cancelled()) { self->finish("cancelled", "stopped", "The escape was stopped"); return; }
            if (id.isEmpty()) { self->finish("error", "copy", "The new session did not open: " + why); return; }
            if (!self->onTime()) return;
            auto *w = self->sessions.find(id); if (!w) { self->finish("error", "copy", "The new session closed"); return; }
            w->queryNumericalState([self](QJsonObject state, QString why) {
                if (!why.isEmpty()) { self->finish("error", "copy", why); return; }
                self->options.engine = Critical::engineState(state); if (self->onTime()) self->relax();
            });
        });
    }
    bool onTime()
    {
        if (ctx.cancelled()) finish("cancelled", "stopped", "The escape was stopped");
        else if (left() <= 0) finish("error", "time_budget", "The time limit was reached");
        else return true;
        return false;
    }
    bool proceed(const ToolResult &r)
    {
        if (ctx.cancelled()) finish("cancelled", "stopped", "The escape was stopped");
        else if (r.structured.value("outcome") == QJsonValue("timeout")) finish("error", "time_budget", "The time limit was reached");
        else if (r.isError) finish("error", "engine_error", reasonOf(r));
        else return true;
        return false;
    }
    void relax()
    {
        ctx.progress(1, 2, "Relaxing down the chosen mode in the new session"); auto self = shared_from_this();
        capture(Critical::perturbCommand(options), [self](const ToolResult &r, const QString &text) {
            if (!self->proceed(r)) return;
            const auto p = Critical::parsePerturb(text, self->q.tolerance);
            if (!p.valid || p.sides.size() != 1 || !p.sides[0].kept) { self->finish("error", "listing", "The relaxation did not finish: " + (p.error.isEmpty() ? QString("its result was not kept") : p.error)); return; }
            self->side = p.sides[0];
            if (!self->side->fellAway) { self->finish("returned", "no_descent", "The surface did not leave the saddle; no branch was kept"); return; }
            if (!self->onTime()) return;
            const auto end = QDir(self->folder).filePath("branch.dmp");
            runWorkspaceCommand(self->sessions, self->copy, Critical::loadSideCommand(self->options.engine, self->q.sign) + "; dump " + Actions::quoteString(end), self->ctx, [self, end](const ToolResult &r) {
                if (!self->proceed(r)) return;
                if (QFileInfo(end).size() <= 0) { self->finish("error", "engine_error", "The branch was not saved"); return; }
                self->finish("branched", self->side->settled ? "" : "step_limit", self->side->settled ? "The new session holds the relaxed branch; classify it before calling it a minimum"
                                                                                                    : "The new session holds the branch, still relaxing at the step limit");
            }, self->allowance(), self->tool);
        });
    }
    void finish(const QString &outcome, const QString &cause, QString reason)
    {
        const bool open = outcome == "branched"; const QString id = open ? copy : QString(); if (!open) closeCopy();
        const QJsonValue none(QJsonValue::Null); const auto end = QDir(folder).filePath("branch.dmp");
        QJsonObject o{{"schema", 1}, {"outcome", outcome}, {"cause", cause}, {"reason", reason + "."}, {"session", open ? QJsonValue(id) : none},
            {"parent", QJsonObject{{"classification", q.classification}, {"sha256", hash}}}, {"mode", q.mode}, {"direction", q.sign}, {"lambda", number(options.lambda)}, {"amplitude_mean_edges", exact(q.amplitude)},
            {"state", open ? QJsonValue(QUrl::fromLocalFile(end).toString()) : none},
            {"relaxation", side ? QJsonValue(QJsonObject{{"steps", side->steps}, {"settled", side->settled}, {"energy", number(side->energy)}, {"energy_change", number(side->energyChange)}, {"distance_mean_edges", number(side->distance)}}) : none}};
        QString said = outcome;
        if (!write("branch.json", o, open ? end : QString()) && open) {
            closeCopy(); said = "error"; reason = "The branch was relaxed and saved, but " + o["record_error"].toString();
            o["outcome"] = said; o["cause"] = "record"; o["reason"] = reason + "."; o["session"] = none;
        }
        const bool bad = said == "error"; if (bad) o["error"] = reason;
        reply({o, said + ": " + reason + ".", {}, bad});
    }
};
}
void runPointClassify(SessionManager &sessions, const QString &session, const ClassifyRequest &request, ToolContext ctx, ToolReply reply, OpenState open)
{ std::make_shared<ClassifyCase>(sessions, session, request, std::move(ctx), std::move(reply), std::move(open))->start(); }
void runSaddleEscape(SessionManager &sessions, const EscapeRequest &request, ToolContext ctx, ToolReply reply, OpenState open)
{ std::make_shared<EscapeCase>(sessions, request, std::move(ctx), std::move(reply), std::move(open))->start(); }
}
