#include "assist/consentgate.h"
#include "mcp/toolregistry.h"

namespace Assist {

ConsentGate::ConsentGate(std::function<QString()> level, std::function<bool(const QString &)> changes)
    : level(std::move(level)), changes(std::move(changes))
{
}

ConsentGate::Decision ConsentGate::check(const QString &tool, const QJsonObject &args, const QString &planId) const
{
    if (testMode) return {true, "test-mode"};
    if (changes && !changes(tool)) return {true, {}};
    const QString current = level ? level() : QString();
    if (current == "explain")
        return {false, "The user set Agent may to Only explain, so " + tool +
                           " cannot run. Explain the change instead; the user can change the level in the Agent dock."};
    if (current == "edit") return {true, {}};
    // Ask, or an unknown level.
    if (planId.isEmpty())
        return {false, "The user set Agent may to Ask before each change. Propose a plan with ui_plan_propose and "
                       "pass its plan_id once the user approves it."};
    const auto plan = plans.constFind(planId);
    if (plan == plans.constEnd()) return {false, "Plan " + planId + " is not approved."};
    for (const auto &step : *plan) {
        if (step.tool != tool) continue;
        bool matches = true;
        for (auto it = step.args.begin(); it != step.args.end() && matches; ++it)
            matches = args.value(it.key()) == it.value();
        if (matches) return {true, {}};
    }
    return {false, "Plan " + planId + " has no approved step for " + tool + " with these arguments."};
}

void ConsentGate::approvePlan(const QString &planId, const QVector<PlanStep> &steps)
{
    plans.insert(planId, steps);
}

std::function<bool(const QString &)> ConsentGate::changesFrom(const Mcp::ToolRegistry &registry)
{
    return [&registry](const QString &tool) {
        const auto *spec = registry.find(tool);
        return !spec || !spec->readOnly;
    };
}

}  // namespace Assist
