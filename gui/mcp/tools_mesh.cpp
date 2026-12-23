#include "tools_mesh.h"
#include "meshcleanup.h"
#include "meshloop.h"
#include "schema.h"
#include "sessions.h"
#include "tools_core.h"
#include "../actions.h"
#include "../fluid/evaluator.h"
#include "../fluid/meshdistribution.h"
#include "../fluid/meshtarget.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QPointer>
#include <QUuid>
#include <cmath>
namespace Mcp {
namespace {
ToolResult failure(const QString &why) { return {{{"error", why}}, why, {}, true}; }
}
void registerMeshTools(ToolRegistry &tools, SessionManager &sessions)
{
    ToolSpec s; s.name = "mesh_target_check"; s.title = "Check mesh target"; s.toolset = "jobs"; s.destructive = true;
    s.description = "Relax the session's current mesh, then test the free surface against one resolution rule and a facet budget. Never refines; actual, requested and cap are separate.";
    s.inputSchema = objectSchema({{"session", prop("string", "Session ID")},
        {"max_free_edge", prop("number", "Rule: longest free edge at most this model length")},
        {"min_free_vertices", prop("integer", "Rule: at least this many free vertices")},
        {"facet_cap", prop("integer", "Budget over all facets; never a resolution goal")},
        {"tolerance", prop("number", "Energy change of the last step; default the design's, else 1e-7")},
        {"max_steps", prop("integer", "Relaxation step limit, default 2000")},
        {"timeout_s", prop("number", "Default 600")}}, {"session", "facet_cap"});
    s.outputSchema = objectSchema({{"outcome", enumProp({"complete", "incomplete", "unknown"}, {})}, {"cause", prop("string", {})}, {"reason", prop("string", {})},
        {"resolution", prop("object", {})}, {"facet_cap", prop("object", {})}, {"energy", prop("object", {})}, {"selection", prop("object", {})},
        {"model_generation", prop("string", {})}, {"state_revision", prop("string", {})}}, {"outcome", "cause", "reason", "resolution", "facet_cap", "energy", "selection"});
    const auto schema = s.inputSchema;
    s.handler = [&sessions, schema](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        QString why; if (!validateArgs(schema, a, &why)) { reply(failure(why)); return; }
        if (a.contains("max_free_edge") == a.contains("min_free_vertices")) { reply(failure("Give exactly one of max_free_edge or min_free_vertices")); return; }
        Fluid::MeshTarget target; target.facetCap = a.value("facet_cap").toInt();
        if (a.contains("max_free_edge")) target.maxEdge = a.value("max_free_edge").toDouble(NAN);
        else { target.rule = Fluid::MeshRule::MinFreeVertices; target.minVertices = a.value("min_free_vertices").toInt(); }
        if (const auto bad = target.problem(); !bad.isEmpty()) { reply(failure(bad)); return; }
        const QString session = a.value("session").toString();
        QPointer<Workspace> w = sessions.find(session); QPointer<SessionManager> owner(&sessions);
        if (!w) { reply(failure("Unknown session")); return; }
        if (w->busy()) { reply(failure("busy")); return; }
        double tolerance = 1e-7;
        if (const auto d = w->design()) tolerance = Fluid::Evaluator(*d).value(d->study.tolerance, &why).value_or(NAN);
        if (a.contains("tolerance")) tolerance = a.value("tolerance").toDouble(NAN);
        const int steps = a.value("max_steps").toInt(2000);
        if (!std::isfinite(tolerance) || tolerance <= 0 || steps < 1 || steps > 1000000) { reply(failure("Positive tolerance and max_steps from 1 to 1000000 required")); return; }
        const double timeout = a.value("timeout_s").toDouble(600);
        w->queryNumericalState([w, owner, target, session, tolerance, steps, timeout, ctx, reply](QJsonObject state, QString why) {
            if (!why.isEmpty()) { reply(failure(why)); return; }
            if (!w || !owner) { reply(failure("Session closed")); return; }
            const auto wall = Fluid::meshWallCondition(state, &why);
            if (!wall) { reply(failure(why)); return; }
            const QString folder = w->transcriptPath().isEmpty() ? QDir::tempPath() : QFileInfo(w->transcriptPath()).absolutePath();
            const QString path = QDir(folder).filePath("mesh-target-" + QUuid::createUuid().toString(QUuid::Id128).left(12) + ".txt");
            const auto generation = w->generation();
            runWorkspaceCommand(*owner, session, Fluid::meshTargetCommand(*wall, tolerance, steps) + " >>> " + Actions::quoteString(path), ctx,
                                [w, path, target, generation, reply](ToolResult r) {
                QFile file(path); QByteArray text;
                if (file.open(QIODevice::ReadOnly)) { text = file.readAll(); file.close(); }
                QFile::remove(path);
                if (r.isError) { reply(r); return; }
                if (!w || w->generation() != generation) { reply(failure("The model changed during the check")); return; }
                QString why; const auto measured = Fluid::parseMeshMeasure(QString::fromUtf8(text), &why);
                if (!measured) { reply(failure(why)); return; }
                const auto verdict = Fluid::judgeMesh(target, *measured);
                auto out = Fluid::meshTargetJson(target, *measured, verdict);
                out["model_generation"] = QString::number(generation); out["state_revision"] = QString::number(w->revision());
                reply({out, verdict.outcome + ": " + verdict.reason, {}, false});
            }, timeout, "mesh_target_check");
        });
    };
    tools.add(s);

    ToolSpec c; c.name = "mesh_cleanup"; c.title = "Trial mesh cleanup"; c.toolset = "jobs"; c.destructive = true;
    c.description = "Trial edge collapse and swap on short edges and poor triangles of the free surface. Each trial starts from a saved checkpoint and is restored unless the counts improve within volume and constraint tolerances. Relax first and afterwards.";
    c.inputSchema = objectSchema({{"session", prop("string", "Session ID")},
        {"short_edge", prop("number", "Free edges below this model length are short")},
        {"poor_angle_deg", prop("number", "Free triangles with a smaller angle are poor; below 60")},
        {"operations", prop("array", "collapse (needs short_edge), swap (needs poor_angle_deg); default all that apply")},
        {"volume_tolerance", prop("number", "Relative, default 1e-3")},
        {"constraint_tolerance", prop("number", "Constraint function value, default 1e-8")},
        {"max_trials", prop("integer", "1 to 200, default 40")},
        {"timeout_s", prop("number", "Default 600")}}, {"session"});
    c.outputSchema = objectSchema({{"outcome", enumProp({"improved", "unchanged", "cancelled", "error", "halted"}, {})}, {"cause", prop("string", {})}, {"reason", prop("string", {})},
        {"trials_run", prop("integer", {})}, {"accepted", prop("integer", {})}, {"restores_verified", prop("integer", {})}, {"rule", prop("object", {})}, {"trials", prop("array", {})},
        {"relaxation_required", prop("boolean", {})}}, {"outcome", "cause", "reason", "trials_run", "accepted", "restores_verified", "rule", "trials", "relaxation_required"});
    const auto cleanupSchema = c.inputSchema;
    c.handler = [&sessions, cleanupSchema](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        QString why; if (!validateArgs(cleanupSchema, a, &why)) { reply(failure(why)); return; }
        Fluid::CleanupRule rule;
        if (a.contains("short_edge")) { rule.shortEdge = a.value("short_edge").toDouble(-1); if (std::isnan(rule.shortEdge)) rule.shortEdge = -1; }
        if (a.contains("poor_angle_deg")) { rule.poorAngle = a.value("poor_angle_deg").toDouble(-1); if (std::isnan(rule.poorAngle)) rule.poorAngle = -1; }
        if (a.contains("operations")) {
            rule.collapse = rule.swap = false;
            for (const auto &v : a.value("operations").toArray()) {
                if (v.toString() == "collapse") rule.collapse = true; else if (v.toString() == "swap") rule.swap = true;
                else { reply(failure("operations may hold only collapse and swap")); return; }
            }
        }
        rule.volumeTolerance = a.value("volume_tolerance").toDouble(rule.volumeTolerance); rule.constraintTolerance = a.value("constraint_tolerance").toDouble(rule.constraintTolerance);
        const int trials = a.value("max_trials").toInt(40); const double timeout = a.value("timeout_s").toDouble(600);
        if (trials < 1 || trials > 200 || !std::isfinite(timeout) || timeout <= 0) { reply(failure("max_trials from 1 to 200 and a positive timeout_s required")); return; }
        runMeshCleanup(sessions, a.value("session").toString(), rule, trials, timeout, ctx, reply);
    };
    tools.add(c);

    ToolSpec l; l.name = "mesh_loop"; l.title = "Relax and refine mesh"; l.toolset = "jobs"; l.destructive = true;
    l.description = "Relax, measure, clean or refine once and relax again, until the energy and one mesh rule both pass on the same final state or a limit ends the run. Names oscillation, facet cap, step, cycle and time budgets apart. Never exceeds the facet cap by refining.";
    l.inputSchema = objectSchema({{"session", prop("string", "Session ID")},
        {"max_free_edge", prop("number", "Rule: longest free edge at most this model length")},
        {"min_free_vertices", prop("integer", "Rule: at least this many free vertices")},
        {"facet_cap", prop("integer", "Budget over all facets")},
        {"tolerance", prop("number", "Energy change of the last step; default the design's, else 1e-7")},
        {"max_cycles", prop("integer", "Relaxations, 1 to 50, default 6")},
        {"max_steps", prop("integer", "g steps over the whole run, default 5000")},
        {"max_cleanups", prop("integer", "Cleanup passes, 0 to 50, default 0 (off)")},
        {"cleanup_trials", prop("integer", "Trials in one pass, 1 to 200, default 20")},
        {"short_edge", prop("number", "Cleanup: free edges below this model length are short")},
        {"poor_angle_deg", prop("number", "Cleanup: free triangles with a smaller angle are poor; below 60")},
        {"timeout_s", prop("number", "Whole run, default 600")}}, {"session", "facet_cap"});
    l.outputSchema = objectSchema({{"outcome", enumProp({"complete", "incomplete", "cancelled", "unknown", "error"}, {})}, {"cause", prop("string", {})}, {"reason", prop("string", {})},
        {"final", QJsonObject{{"type", QJsonArray{"object", "null"}}}}, {"used", prop("object", {})}, {"limits", prop("object", {})}, {"cycles", prop("array", {})}, {"cleanups", prop("array", {})}},
        {"outcome", "cause", "reason", "final", "used", "limits", "cycles", "cleanups"});
    const auto loopSchema = l.inputSchema;
    l.handler = [&sessions, loopSchema](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        QString why; if (!validateArgs(loopSchema, a, &why)) { reply(failure(why)); return; }
        if (a.contains("max_free_edge") == a.contains("min_free_vertices")) { reply(failure("Give exactly one of max_free_edge or min_free_vertices")); return; }
        MeshLoopRequest q; q.target.facetCap = a.value("facet_cap").toInt();
        if (a.contains("max_free_edge")) q.target.maxEdge = a.value("max_free_edge").toDouble(NAN);
        else { q.target.rule = Fluid::MeshRule::MinFreeVertices; q.target.minVertices = a.value("min_free_vertices").toInt(); }
        q.limits.cycles = a.value("max_cycles").toInt(q.limits.cycles); q.limits.steps = a.value("max_steps").toInt(q.limits.steps);
        q.limits.cleanups = a.value("max_cleanups").toInt(0); q.limits.trials = a.value("cleanup_trials").toInt(q.limits.trials);
        if (a.contains("short_edge")) q.rule.shortEdge = a.value("short_edge").toDouble(-1);
        if (a.contains("poor_angle_deg")) q.rule.poorAngle = a.value("poor_angle_deg").toDouble(-1);
        q.rule.collapse = a.contains("short_edge"); q.rule.swap = a.contains("poor_angle_deg");
        if (q.limits.cleanups == 0 && (q.rule.collapse || q.rule.swap || a.contains("cleanup_trials"))) { reply(failure("Set max_cleanups to use the cleanup rule")); return; }
        const auto *w = sessions.find(a.value("session").toString());
        if (!w) { reply(failure("Unknown session")); return; }
        if (const auto d = w->design()) q.tolerance = Fluid::Evaluator(*d).value(d->study.tolerance, &why).value_or(NAN);
        if (a.contains("tolerance")) q.tolerance = a.value("tolerance").toDouble(NAN);
        q.timeout = a.value("timeout_s").toDouble(600);
        if (!std::isfinite(q.tolerance) || q.tolerance <= 0 || !std::isfinite(q.timeout) || q.timeout <= 0) { reply(failure("Positive tolerance and timeout_s required")); return; }
        runMeshLoop(sessions, a.value("session").toString(), q, ctx, reply);
    };
    tools.add(l);

    ToolSpec h; h.name = "mesh_distribution"; h.title = "Mesh distribution"; h.toolset = "jobs"; h.destructive = false;
    h.description = "Count the free surface's edge lengths or facet areas in fixed bins, with outliers and statistics, from the session's current state. Changes nothing. Pass bin_edges from an earlier result to compare; the bins never move to fit the values.";
    h.inputSchema = objectSchema({{"session", prop("string", "Session ID")},
        {"quantity", enumProp({"free_edge_length", "free_facet_area"}, "What to count")},
        {"bin_edges", prop("array", "2 to 201 increasing numbers in model units; default 10 bins from 0 to a round number")},
        {"stage", prop("string", "Your label for this state, such as before_refine; at most 80 characters")},
        {"timeout_s", prop("number", "Default 120")}}, {"session", "quantity"});
    h.outputSchema = objectSchema({{"quantity", prop("string", {})}, {"units", prop("string", {})}, {"scope", prop("object", {})}, {"selected", prop("integer", {})}, {"bins", prop("object", {})},
        {"outliers", prop("object", {})}, {"total", prop("integer", {})}, {"statistics", prop("object", {})}, {"empty", prop("boolean", {})}, {"stage", QJsonObject{{"type", QJsonArray{"string", "null"}}}},
        {"model_generation", prop("string", {})}, {"state_revision", prop("string", {})}},
        {"quantity", "units", "scope", "selected", "bins", "outliers", "total", "statistics", "empty", "stage", "model_generation", "state_revision"});
    const auto distributionSchema = h.inputSchema;
    h.handler = [&sessions, distributionSchema](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        QString why; if (!validateArgs(distributionSchema, a, &why)) { reply(failure(why)); return; }
        const auto kind = Fluid::meshSampleKind(a.value("quantity").toString());
        if (!kind) { reply(failure("quantity must be free_edge_length or free_facet_area")); return; }
        QVector<double> edges;
        for (const auto &v : a.value("bin_edges").toArray()) edges << (v.isDouble() ? v.toDouble() : NAN);
        if (a.contains("bin_edges")) if (const auto bad = Fluid::binProblem(edges); !bad.isEmpty()) { reply(failure(bad)); return; }
        const QString stage = a.value("stage").toString(); const double timeout = a.value("timeout_s").toDouble(120);
        if (stage.size() > 80 || !std::isfinite(timeout) || timeout <= 0) { reply(failure("stage of at most 80 characters and a positive timeout_s required")); return; }
        const QString session = a.value("session").toString();
        QPointer<Workspace> w = sessions.find(session); QPointer<SessionManager> owner(&sessions);
        if (!w) { reply(failure("Unknown session")); return; }
        if (w->busy()) { reply(failure("busy")); return; }
        w->queryNumericalState([w, owner, kind, edges, stage, session, timeout, ctx, reply](QJsonObject state, QString why) {
            if (!why.isEmpty()) { reply(failure(why)); return; }
            if (!w || !owner) { reply(failure("Session closed")); return; }
            const auto wall = Fluid::meshWallCondition(state, &why);
            if (!wall) { reply(failure(why)); return; }
            const QString folder = w->transcriptPath().isEmpty() ? QDir::tempPath() : QFileInfo(w->transcriptPath()).absolutePath();
            const QString path = QDir(folder).filePath("mesh-distribution-" + QUuid::createUuid().toString(QUuid::Id128).left(12) + ".txt");
            const auto generation = w->generation();
            runWorkspaceCommand(*owner, session, "{ " + Fluid::meshSamplesCommand(*wall) + " } >>> " + Actions::quoteString(path), ctx,
                                [w, path, kind, edges, stage, generation, reply](ToolResult r) {
                QFile file(path); QByteArray text;
                if (file.open(QIODevice::ReadOnly)) { text = file.readAll(); file.close(); }
                QFile::remove(path);
                if (r.isError) { reply(r); return; }
                if (!w || w->generation() != generation) { reply(failure("The model changed during the measurement")); return; }
                QString why; const auto samples = Fluid::parseMeshSamples(QString::fromUtf8(text), &why);
                if (!samples) { reply(failure(why)); return; }
                const auto &values = samples->values(*kind);
                const auto h = Fluid::binValues(values, edges.isEmpty() ? Fluid::defaultBins(values) : edges);
                // An unbinned record would count nothing; only an empty or all-zero selection has no default.
                if (!values.isEmpty() && h.edges.isEmpty()) { reply(failure("No default bins: the selection has no positive finite value. Give bin_edges")); return; }
                auto out = Fluid::distributionJson(*kind, *samples, h);
                out["empty"] = values.isEmpty(); out["stage"] = stage.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(stage);
                out["model_generation"] = QString::number(generation); out["state_revision"] = QString::number(w->revision());
                reply({out, values.isEmpty() ? QString("The model has no free facets.") : QString("%1 selected, %2 outside the bins.").arg(values.size()).arg(h.outliers()), {}, false});
            }, timeout, "mesh_distribution");
        });
    };
    tools.add(h);
}
}
