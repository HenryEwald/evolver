#include "tools_classify.h"
#include "pointclassify.h"
#include "schema.h"
#include "sessions.h"
#include "../fluid/evaluator.h"
namespace Mcp {
namespace {
ToolResult failure(const QString &why) { return {{{"error", why}}, why, {}, true}; }
bool positive(double x) { return std::isfinite(x) && x > 0; }
}
void registerClassifyTools(ToolRegistry &tools, SessionManager &sessions)
{
    const QJsonObject nullable{{"type", QJsonArray{"object", "null"}}};
    ToolSpec s; s.name = "point_classify"; s.title = "Classify converged state"; s.toolset = "jobs"; s.destructive = false;
    s.description = "Classify a converged state as minimum, saddle or marginal with the Stability page's Classify check, on a saved copy. Never changes the session, escapes a saddle or judges a geometric crossing.";
    s.inputSchema = objectSchema({{"session", prop("string", "Session ID")},
        {"tolerance", prop("number", "Eligible when one more step changes the energy by at most this; default the design's, else 1e-7")},
        {"modes", prop("integer", "Lowest modes to list, 1 to 20, default 5")},
        {"newton_steps", prop("integer", "1 to 10, default 3")},
        {"timeout_s", prop("number", "Default 600")}}, {"session"});
    s.outputSchema = objectSchema({{"outcome", enumProp({"classified", "not_eligible", "unavailable", "cancelled", "error"}, {})}, {"cause", prop("string", {})}, {"reason", prop("string", {})},
        {"classification", nullable}, {"newton", nullable}, {"energy", prop("object", {})}, {"crossing", prop("string", {})}, {"escape", prop("string", {})}, {"source", prop("object", {})}},
        {"outcome", "cause", "reason", "classification", "energy", "crossing", "escape", "source"});
    const auto schema = s.inputSchema;
    s.handler = [&sessions, schema](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        QString why; if (!validateArgs(schema, a, &why)) { reply(failure(why)); return; }
        const auto *w = sessions.find(a.value("session").toString()); if (!w) { reply(failure("Unknown session")); return; }
        ClassifyRequest q;
        if (const auto d = w->design()) q.tolerance = Fluid::Evaluator(*d).value(d->study.tolerance, &why).value_or(NAN);
        if (a.contains("tolerance")) q.tolerance = a.value("tolerance").toDouble(NAN);
        q.options.ritzCount = a.value("modes").toInt(5); q.options.newtonSteps = a.value("newton_steps").toInt(3); q.timeout = a.value("timeout_s").toDouble(600);
        if (!positive(q.tolerance) || !positive(q.timeout) || q.options.ritzCount < 1 || q.options.ritzCount > 20 || q.options.newtonSteps < 1 || q.options.newtonSteps > 10) { reply(failure("Positive tolerance and timeout_s, modes from 1 to 20 and newton_steps from 1 to 10 required")); return; }
        runPointClassify(sessions, a.value("session").toString(), q, ctx, reply);
    };
    tools.add(s);

    ToolSpec e; e.name = "saddle_escape_start"; e.title = "Start saddle escape branch"; e.toolset = "jobs"; e.destructive = false;
    e.description = "On explicit request, push a recorded saddle along one negative mode and relax it in a new session. The saddle's state, record and session stay as they are.";
    e.inputSchema = objectSchema({{"classification", prop("string", "Path of a classification.json whose type is saddle")},
        {"direction", enumProp({"plus", "minus"}, "Side of the mode")},
        {"mode", prop("integer", "Which negative mode, from 1; default 1")},
        {"amplitude", prop("number", "Largest first move in mean edges, at most 1; default 0.05")},
        {"tolerance", prop("number", "Relative energy change per step, default 1e-7")},
        {"max_steps", prop("integer", "Default 500")},
        {"timeout_s", prop("number", "Default 600")}}, {"classification", "direction"});
    e.outputSchema = objectSchema({{"outcome", enumProp({"branched", "returned", "cancelled", "error"}, {})}, {"cause", prop("string", {})}, {"reason", prop("string", {})},
        {"session", QJsonObject{{"type", QJsonArray{"string", "null"}}}}, {"parent", prop("object", {})}, {"relaxation", nullable}}, {"outcome", "cause", "reason", "session", "parent", "relaxation"});
    const auto escapeSchema = e.inputSchema;
    e.handler = [&sessions, escapeSchema](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
        QString why; if (!validateArgs(escapeSchema, a, &why)) { reply(failure(why)); return; }
        EscapeRequest q; q.classification = a.value("classification").toString(); q.sign = a.value("direction") == QJsonValue("minus") ? -1 : 1; q.mode = a.value("mode").toInt(1);
        q.amplitude = a.value("amplitude").toDouble(q.amplitude); q.tolerance = a.value("tolerance").toDouble(q.tolerance); q.steps = a.value("max_steps").toInt(q.steps); q.timeout = a.value("timeout_s").toDouble(600);
        if (!positive(q.amplitude) || q.amplitude > 1 || !positive(q.tolerance) || !positive(q.timeout) || q.steps < 1 || q.steps > 100000) { reply(failure("amplitude up to 1, positive tolerance and timeout_s, and max_steps from 1 to 100000 required")); return; }
        runSaddleEscape(sessions, q, ctx, reply);
    };
    tools.add(e);
}
}
