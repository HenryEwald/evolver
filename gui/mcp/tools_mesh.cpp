#include "tools_mesh.h"
#include "schema.h"
#include "sessions.h"
#include "tools_core.h"
#include "../actions.h"
#include "../fluid/evaluator.h"
#include "../fluid/meshtarget.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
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
}
}
