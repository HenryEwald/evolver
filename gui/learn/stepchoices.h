#pragma once
// D-297 Task 40: what the maker offers for a step: the controls it can point at
// and the ways it can be done. Pure logic: no widget, no engine.
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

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

// The kinds of question, in the maker's words.
struct QuizKind {
    QString type, text;
};
const QList<QuizKind> &quizKinds();
// `quiz` turned into another type: what both can hold stays, the rest goes, and
// what the type fixes is added.
QJsonObject quizAs(const QJsonObject &quiz, const QString &type);
// The places a click in the Evolve view can mean.
const QList<QuizKind> &quizPlaces();

// The text of a fill-in question as the maker shows it, with {gap1} for the
// file's {{blank:gap1}}. Only the gaps in `ids` count as such.
QString gapsShown(const QString &text, const QStringList &ids);
QString gapsStored(const QString &shown, const QStringList &ids);

// The numbers the engine publishes in `state`, for a prediction. Energy and
// area are always there; `value` is empty when there is none now.
struct ValueChoice {
    QString path, label, value;
};
QList<ValueChoice> publishedChoices(const QJsonObject &state);
// What the engine reads from a datafile, without a run: dimension, counts,
// target volumes, parameters, quantities, energy and area.
QList<ValueChoice> loadedChoices(const QJsonObject &state);
// What a goal can measure now: the engine's numbers, and the design: values in
// `design` as `read` gives them. A value may be a text.
QList<ValueChoice> goalChoices(const QJsonObject &state, const QStringList &design, const std::function<std::optional<QString>(const QString &)> &read);
// A tolerance to start from: 0 for a count, else 1% of the value in one digit.
double suggestedTolerance(const QString &path, double value);
bool isCount(const QString &path);

// Outcomes a goal can wait for, from those seen ("event\tcommand").
struct OutcomeChoice {
    QString event, command, label;   // command is a regular expression; empty for any
};
QList<OutcomeChoice> outcomeChoices(const QStringList &seen);
QString outcomePattern(const QString &command);   // finds that command only
QString outcomeLabel(const QString &event, const QString &pattern);
QString commandOf(const QString &pattern);          // the command an outcomePattern was made from; else empty

// FIX-500: a pattern the author writes, tried on the command it came from.
struct PatternTry {
    bool usable = false;   // valid, and some commands do not match it
    bool matches = false;  // it finds `recorded`
    QString text;          // what the form says
};
PatternTry tryPattern(const QString &pattern, const QString &recorded);

QString valueLabel(const QString &path);   // "Volume of body 1"; the path itself when it has no name

} // namespace Learn
