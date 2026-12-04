#pragma once
// Guided tutorials, overlay coach: a try step in the card (overlay-coach-plan.md
// section 2, "Try it yourself"; D-251). The goal, then one row per criterion:
// pending, pass, fail or could not check, each with its measured value and,
// on a failure, its wrong text. The view only presents; the player measures
// on the learner's Check my result from published values (criteria in
// activity.h) and never sends a command.
#include "tutorial/activity.h"
#include <QList>
#include <QWidget>

class QLabel;

namespace Tutorial {

class TryView : public QWidget
{
public:
    explicit TryView(const TryDef &, QWidget *parent = nullptr);
    // Empty results: every row pending.
    void setResults(const QList<CriterionResult> &);
    QString rowText(int index) const;

private:
    TryDef def_;
    QList<QLabel *> rows_;
};

} // namespace Tutorial
