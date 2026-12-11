#pragma once
// D-258 Task 20: the agent's plans (plan section 4.4). ui_plan_propose adds a
// plan; the Chat tab shows the newest one as a card with Approve and watch,
// Edit plan and Cancel. Approve stores the plan's steps in the gate, which
// ui_act checks before each operation (Task 21). QtCore only, so the MCP
// tools and their unit tests link it without the GUI.
#include "assist/consentgate.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <functional>

namespace Assist {

// One numbered step: what it does in words, the resolved command shown as
// code (may be empty) and the call the agent will make for it.
struct PlanItem
{
    QString text, command;
    PlanStep call;
};

struct Plan
{
    QString id, title;
    QVector<PlanItem> items;
    // pending, approved, edited or cancelled. text is the user's edited plan
    // (edited) or why Evolver cancelled it (a newer plan, End chat).
    QString choice = "pending", text;
    QJsonObject toJson() const;  // {plan_id, choice, text}
};

class PlanBook
{
public:
    static constexpr int StepLimit = 20, TitleLimit = 80, StepTextLimit = 300, CommandLimit = 2000, EditLimit = 8000;
    PlanBook();
    PlanBook(const PlanBook &) = delete;
    PlanBook &operator=(const PlanBook &) = delete;

    // The steps of ui_plan_propose: [{text, tool, command?, args?}], 1 to
    // StepLimit of them. False with *why set when one is malformed.
    static bool parse(const QJsonArray &steps, QVector<PlanItem> *items, QString *why);
    // The new plan's id (plan-<n>), or empty with *why set. A plan still
    // pending is cancelled: the card shows only the newest plan.
    QString propose(const QString &title, const QVector<PlanItem> &items, QString *why);
    const Plan *find(const QString &id) const;
    const Plan *current() const { return plans_.isEmpty() ? nullptr : &plans_.last(); }
    // approved, edited (with the user's non-empty text) or cancelled; false
    // when the plan is unknown or no longer pending.
    bool decide(const QString &id, const QString &choice, const QString &text = {});
    // End chat: a pending plan is cancelled and the gate forgets every
    // approval; old plans can still be polled.
    void endChat();
    // The plan as numbered text, which Edit plan starts from.
    static QString planText(const Plan &);

    // The user's "Agent may" level (explain|ask|edit) and which tools change
    // state; the attached GUI sets them. Without changes every tool counts as
    // changing.
    std::function<QString()> level;
    std::function<bool(const QString &tool)> changes;
    ConsentGate gate;
    // The Chat tab redraws the card.
    std::function<void()> changed;

private:
    QVector<Plan> plans_;
    int next_ = 0;
};

}  // namespace Assist
