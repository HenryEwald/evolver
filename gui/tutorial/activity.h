#pragma once
// Guided tutorials, lesson format version 2 (overlay-coach-plan.md section 3,
// D-251): the activities a step can hold besides the milestone 3-5 ones, a
// guided tour and a quiz, and the card and scrim hints. Pure logic: parsing
// and the quiz checker, no widget and no engine.
#include "tutorial/practice.h"
#include "tutorial/exercise.h"
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace Tutorial {

// A short explanation attached to a highlighted target.
struct Annotation {
    QString target;     // catalog target id
    QString label;      // a few words, shown on the tag
    QString text;       // one or two sentences, shown on the tag and in the dock
    QString placement;  // "auto" (default), "right", "left", "above", "below"
};

// The kinds a step is presented as. Version 2 steps name one; version 1
// steps get one inferred from their fields (inferKind in lesson.h).
const QStringList &stepKinds();   // read, tour, quiz, blank, action, predict, repair, challenge, recap

struct TourStop {
    QString target, title, text;
    QList<Annotation> annotations;
};

struct QuizChoice {
    QString text, feedback;
    bool correct = false;
};
struct QuizRegion {   // hotspot
    QString id, feedback;
    bool correct = false;
};
struct QuizValueFeedback {   // numeric: an expected wrong value and why
    double near = 0, tolerance = 0;
    QString text;
};
struct QuizDef {
    QString type;          // single | multi | numeric | hotspot | blank
    QString question, explanation, units, in = "card";
    QList<QuizChoice> choices;
    double answer = 0, tolerance = 0;
    QList<QuizValueFeedback> valueFeedback;
    QString hotspotTarget;   // the target the regions belong to
    QList<QuizRegion> regions;
    // blank: a sentence or formula with {{blank:ID}} slots, shown in the card
    // with an inline field per slot and judged by the blanks' own checks.
    QString text;
    QList<BlankDef> blanks;
    bool present() const { return !type.isEmpty(); }
};
const QStringList &quizTypes();
const QStringList &quizFields();
const QStringList &quizChoiceFields();
const QStringList &quizRegionFields();
const QStringList &quizFeedbackFields();
const QStringList &tourStopFields();
const QStringList &cardFields();
const QStringList &scrimNames();          // dim, block, none
const QStringList &cardPlacementNames();  // auto, right, below, left, above, inside-tr
const QStringList &hotspotRegionNames();  // contact-line, free-surface, wall

struct CardHints {
    QString placement = "auto";
    int width = 0;   // dp; 0 is the card's default (360)
};

// Parsers. Target ids are checked by the loader, which knows the catalog.
QuizDef parseQuiz(const QJsonObject &, const ErrorFn &error);
CardHints parseCard(const QJsonObject &, const ErrorFn &error);

struct QuizResult {
    bool correct = false;
    QString feedback;   // the explanation when correct, else why not
};
// `chosen` are choice indices (single, multi), `numeric` the learner's text
// (numeric) and `region` the region id a hotspot click hit ("none" for a
// miss).
QuizResult checkQuiz(const QuizDef &, const QList<int> &chosen, const QString &numeric, const QString &region);
// A card blank quiz: empty and invalid answers first, then wrong ones, in
// the order of the slots; `focus` gets the slot to select.
QuizResult checkCardBlanks(const QuizDef &, const QStringList &answers, int *focus = nullptr);
// The text split at its markers: text, blank id, text, blank id, ..., text.
// False (with `why`) when a marker is unknown, repeated, missing or unclosed.
bool splitCardText(const QuizDef &, QStringList *parts, QString *why);

} // namespace Tutorial
