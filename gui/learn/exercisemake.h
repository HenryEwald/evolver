#pragma once
// D-297 Task 43: what the maker does with the files of a blank or repair step.
// Pure logic: no widget, no engine.
#include "tutorial/exercise.h"

#include <QHash>

namespace Learn {

class Draft;

// The template with each marker of `blanks` replaced by its solution, or by
// nothing without `solved`. `ranges` follows `blanks`; one without a marker is lost.
QByteArray filledIn(const QByteArray &templ, const QJsonArray &blanks, bool solved, QList<Tutorial::BlankRange> *ranges = nullptr);
// The template of a text whose blanks are at `ranges`. Lost ones get no marker.
QByteArray markedUp(const QByteArray &text, const QJsonArray &blanks, const QList<Tutorial::BlankRange> &ranges);
// The worked answer: `solution`, or the first right one.
QString solutionOf(const QJsonObject &blank);

// A name for `bytes` in the draft: `name`, numbered when another file has it.
QString freeName(const Draft &draft, const QString &name, const QByteArray &bytes);
// Whether a step other than `step`, or the tutorial's practice, uses the file.
bool usedElsewhere(const Draft &draft, int step, const QString &file);

// A regular expression that finds this message of the Problems list.
QString problemPattern(const QString &message);

// What a separate engine made of the two texts. `ok` when the answers pass and
// the text the learner starts from does not.
struct MadeCheck {
    bool ok = false;
    QString text;
};
MadeCheck compareRuns(const Tutorial::Exercise &exercise, const QStringList &answers, const QList<Tutorial::BlankRange> &ranges,
                      const Tutorial::EngineRun &solved, const Tutorial::EngineRun &start);

} // namespace Learn
