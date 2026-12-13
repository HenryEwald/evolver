#include "assist/consentgate.h"
#include "mcp/toolregistry.h"

namespace Assist {

ConsentGate::ConsentGate(std::function<QString()> level, std::function<bool(const QString &)> changes)
    : level(std::move(level)), changes(std::move(changes))
{
}

ConsentGate::Decision ConsentGate::check(const QString &tool, const QJsonObject &args, const QString &planId, bool consume)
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
    auto plan = plans.find(planId);
    if (plan == plans.end()) return {false, "Plan " + planId + " is not approved."};
    PlanStep call{tool,args,{}};
    call.args.remove("plan_id");
    QString why;
    if(prepare && !prepare(call,&why)) return {false,why};
    const auto &actual=call.args;
    for (int i=0;i<plan->size();++i) {
        const auto &step=plan->at(i);
        if (step.tool!=tool || step.args!=actual) continue;
        if (identity && step.binding!=identity(tool,actual))
            return {false,"Approved target changed. Propose a new plan."};
        if (consume) plan->removeAt(i);
        return {true, {}};
    }
    return {false, "Plan " + planId + " has no approved step for " + tool + " with these arguments."};
}

void ConsentGate::approvePlan(const QString &planId, const QVector<PlanStep> &steps)
{
    clearPlans();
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
