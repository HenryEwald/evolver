#pragma once
// D-297 Task 46: what the maker's Check tab lists, in plain words. Errors (the
// loader's, and a solution that does not pass) block Share; advice does not,
// and neither blocks Save. No widget: what only the app knows is passed in.
#include "tutorial/practice.h"
#include "tutorial/activity.h"

#include <QList>
#include <QString>

namespace Learn {

class Draft;

struct Problem {
    QString step, field, text;   // step is a stepId, empty for the tutorial; field a path for Draft::setField
    bool blocks = false;
};

// Without a function its check is left out.
struct AdviceApp {
    std::function<bool(const QString &target)> found;    // the app has this control now
    Tutorial::ValueSource published;                     // the values it publishes now
    std::function<QString(const QString &stepId)> failed;   // why the step's last engine check did not pass
};

constexpr int LongText = 500;      // characters in a step's text
constexpr int LongSteps = 12, LongMinutes = 20;

QList<Problem> advise(const Draft &draft, const AdviceApp &app = {});
// "quiz.choices[1].text" as "Quiz, choice 2, text".
QString fieldLabel(const QString &field);
// What an engine check of an exercise step ran on: a result for another is old.
QByteArray exerciseKey(const Draft &draft, int step);

} // namespace Learn
