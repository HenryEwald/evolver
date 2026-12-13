#include "assist/planbook.h"

namespace Assist {
namespace {
constexpr int PlanLimit = 50;
}

QJsonObject Plan::toJson() const
{
    return {{"plan_id", id}, {"choice", choice}, {"text", text}};
}

PlanBook::PlanBook()
    : gate([this] { return level ? level() : QString(); }, [this](const QString &tool) { return !changes || changes(tool); })
{
}

bool PlanBook::parse(const QJsonArray &steps, QVector<PlanItem> *items, QString *why)
{
    items->clear();
    if (steps.isEmpty() || steps.size() > StepLimit) {
        *why = QString("steps must hold 1 to %1 steps").arg(StepLimit);
        return false;
    }
    for (int i = 0; i < steps.size(); ++i) {
        const QJsonObject s = steps[i].toObject();
        const QString where = QString("step %1").arg(i + 1);
        PlanItem item;
        item.text = s.value("text").toString().trimmed();
        item.command = s.value("command").toString().trimmed();
        item.call.tool = s.value("tool").toString().trimmed();
        if (!steps[i].isObject() || item.text.isEmpty() || item.text.size() > StepTextLimit) {
            *why = QString("%1 needs text of at most %2 characters").arg(where).arg(StepTextLimit);
            return false;
        }
        if (item.call.tool.isEmpty()) {
            *why = where + " needs the tool the agent will call for it";
            return false;
        }
        if (item.command.size() > CommandLimit) {
            *why = QString("%1 command must be at most %2 characters").arg(where).arg(CommandLimit);
            return false;
        }
        if (s.contains("args") && !s.value("args").isObject()) {
            *why = where + " args must be an object";
            return false;
        }
        item.call.args = s.value("args").toObject();
        items->append(item);
    }
    return true;
}

QString PlanBook::propose(const QString &title, const QVector<PlanItem> &items, QString *why)
{
    const QString t = title.trimmed();
    if (t.isEmpty() || t.size() > TitleLimit) {
        *why = QString("title must be 1 to %1 characters").arg(TitleLimit);
        return {};
    }
    if (items.isEmpty() || items.size() > StepLimit) {
        *why = QString("steps must hold 1 to %1 steps").arg(StepLimit);
        return {};
    }
    Plan plan;
    plan.id = QString("plan-%1").arg(++next_);
    plan.title = t;
    plan.items = items;
    for (auto &item : plan.items) {
        if (gate.prepare && !gate.prepare(item.call,why)) return {};
        if (gate.identity) item.call.binding=gate.identity(item.call.tool,item.call.args);
    }
    gate.clearPlans();
    for (auto &p : plans_)
        if (p.choice == "pending") {
            p.choice = "cancelled";
            p.text = "replaced by " + plan.id;
        }
    plans_.append(plan);
    while (plans_.size() > PlanLimit) plans_.removeFirst();
    if (changed) changed();
    return plan.id;
}

const Plan *PlanBook::find(const QString &id) const
{
    for (const auto &p : plans_)
        if (p.id == id) return &p;
    return nullptr;
}

bool PlanBook::decide(const QString &id, const QString &choice, const QString &text)
{
    Plan *plan = nullptr;
    for (auto &p : plans_)
        if (p.id == id) plan = &p;
    if (!plan || plan->choice != "pending") return false;
    if (choice == "edited") {
        if (text.trimmed().isEmpty() || text.size() > EditLimit) return false;
        plan->text = text;
    } else if (choice == "approved") {
        QVector<PlanStep> steps;
        for (const auto &item : plan->items) steps.append(item.call);
        gate.approvePlan(id, steps);
    } else if (choice != "cancelled") {
        return false;
    }
    plan->choice = choice;
    if (changed) changed();
    return true;
}

void PlanBook::endChat()
{
    for (auto &p : plans_)
        if (p.choice == "pending") {
            p.choice = "cancelled";
            p.text = "the user ended the chat";
        }
    gate.clearPlans();
    if (changed) changed();
}

QString PlanBook::planText(const Plan &plan)
{
    QString out = plan.title + "\n";
    for (int i = 0; i < plan.items.size(); ++i) {
        out += QString("%1. %2\n").arg(i + 1).arg(plan.items[i].text);
        if (!plan.items[i].command.isEmpty()) out += "   " + plan.items[i].command + "\n";
    }
    return out;
}

}  // namespace Assist
