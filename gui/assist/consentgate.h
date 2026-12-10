#pragma once
// D-258 Task 15: decides each state-changing agent call from the user's
// "Agent may" level (plan section 4.4). Explain refuses with a reason; Ask
// needs an approved plan whose steps cover the call; Edit allows the call
// without a plan (the Agent dock still shows it). Read-only tools always
// pass. QtCore only, so MCP tools and unit tests link it without the GUI.
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <functional>

namespace Mcp { class ToolRegistry; }

namespace Assist {

// One approved step: the tool and the arguments the call must match. Keys
// left out of args match any value.
struct PlanStep
{
    QString tool;
    QJsonObject args;
};

class ConsentGate
{
public:
    struct Decision
    {
        bool allowed = false;
        QString reason;  // why it was refused; empty when allowed
    };
    // level returns explain|ask|edit (anything else counts as ask); changes
    // says whether a tool changes state.
    ConsentGate(std::function<QString()> level, std::function<bool(const QString &tool)> changes);

    Decision check(const QString &tool, const QJsonObject &args, const QString &planId) const;

    // Task 20 stores plans here when the user presses Approve and watch.
    void approvePlan(const QString &planId, const QVector<PlanStep> &steps);
    bool hasPlan(const QString &planId) const { return plans.contains(planId); }
    void clearPlans() { plans.clear(); }

    // A tool changes state unless the registry marks it read-only; unknown
    // tools count as changing.
    static std::function<bool(const QString &)> changesFrom(const Mcp::ToolRegistry &registry);

private:
    std::function<QString()> level;
    std::function<bool(const QString &)> changes;
    QHash<QString, QVector<PlanStep>> plans;
};

}  // namespace Assist
