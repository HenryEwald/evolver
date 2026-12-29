#pragma once
// D-297 Task 9: a short guide to one control, made from its help catalog
// entry, so every catalogued control has one. Pure logic: no widget, no engine.
#include "help/controlhelp.h"
#include "learn/index.h"
#include "tutorial/lesson.h"

namespace Learn {

struct GuideInput {
    QString name, limits, meaning;   // limits: "design length, greater than 0"; empty when none is stated
};
struct GuideLink {
    QString id, title;
};
// A titled part of the page. Text keeps the catalog's backticks around commands.
struct GuideSection {
    QString heading;
    QStringList lines;
    bool numbered = false;
};

struct QuickGuide {
    QString id, title;
    QString place;            // "Evolve > Analysis panel"; Help::whereOf is exact once the control is built
    QString what;
    QStringList steps;        // how to use it, in order
    QString when;             // may be empty
    QList<GuideInput> inputs;
    QString undo;             // a sentence
    QString command;          // empty when the control sends no engine command
    QString shortcut;
    QString manual;           // "single.htm#r"; may be empty
    QList<GuideLink> related;     // help catalog ids
    QList<GuideLink> tutorials;   // lesson ids

    // The text parts in page order, only those with something to say. The
    // manual, related controls and tutorials are links the page draws itself.
    QList<GuideSection> sections() const;
};

QuickGuide quickGuide(const Help::Entry &, const Index &);

// The catalog's undo field in words. Another text becomes a sentence.
QString undoText(const QString &undo, const QStringList &effects = {});
// Splits text after each sentence, never inside `backticks`.
QStringList sentences(const QString &text);
// How to use the control, in order; the first is always an instruction.
QStringList guideSteps(const Help::Entry &);

} // namespace Learn

namespace Tutorial {

// "Show me where": a lesson of one reading step that rings the control. It has
// no file, and its id "guide.ID" is not in the index.
Lesson quickLesson(const Help::Entry &);

} // namespace Tutorial
