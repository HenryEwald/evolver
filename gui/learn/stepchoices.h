#pragma once
// D-297 Task 40: what the maker offers for a step: the controls it can point at
// and the ways it can be done. Pure logic: no widget, no engine.
#include <QList>
#include <QString>

namespace Learn {

struct ControlChoice {
    QString target, label, workspace;   // workspace is empty for a control of every workspace
};
// Every control a step can name, by label. A label names one target only.
const QList<ControlChoice> &controlChoices();
// The label of a target; the target itself for one not in the list ("feature:Plate").
QString controlLabel(const QString &target);
// The workspace a target is in; empty for every workspace or an unknown one.
QString controlWorkspace(const QString &target);
// The target a typed text means: a label in any case, or a target written out.
// Empty when it means none.
QString controlTyped(const QString &text);

struct DoneContext {
    QString target, workspace;
    bool practiceDesign = false;   // the tutorial has a practice design
    bool afterExercise = false;    // an earlier step is a datafile exercise
};
struct DoneChoice {
    QString event, text;
};
// The events that can complete an action step there, as plain sentences.
QList<DoneChoice> doneChoices(const DoneContext &);
QString doneText(const QString &event);   // the sentence of any event

} // namespace Learn
