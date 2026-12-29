#pragma once
// D-297 Task 37: a tutorial being made. The lesson is kept as JSON, so a field
// this build does not know survives a load and save, and its files are kept in
// memory. No widget, no engine.
//
// A draft is one flat list of steps: `modules` names them in order and each is
// one entry of `library`, under its instance id. It is always the newest
// format version. Every change goes through the undo stack; loading clears it.
#include "tutorial/lesson.h"

#include <QJsonValue>
#include <QMap>
#include <QUndoStack>

namespace Learn {

class Draft {
public:
    Draft();   // an empty lesson
    Draft(const Draft &) = delete;
    Draft &operator=(const Draft &) = delete;

    // Replaces the draft with a lesson file and the files it uses. Modules, also
    // those of other files, become single steps; a file outside the lesson's
    // folder is taken in under its own name. An unfinished lesson loads too, and
    // a file that cannot be read stays named for check() to report. False, with
    // the reason and the draft unchanged, when the steps cannot be read.
    bool fromLesson(const QString &path, QString *why = nullptr,
                    const Tutorial::FileReader &reader = Tutorial::fileSystemReader());

    const QJsonObject &lesson() const { return state_.lesson; }
    const QMap<QString, QByteArray> &files() const { return state_.files; }   // by path relative to the lesson
    QByteArray toJson() const;

    int stepCount() const;
    QString stepId(int step) const;       // the instance id diagnostics name; empty out of range
    int stepIndex(const QString &id) const;   // -1 when there is none
    QJsonObject step(int step) const;

    // Each returns the step's new index, or -1 when it did nothing. `at` is
    // where the step ends up; addStep appends when it is out of range. A new
    // step holds only what its kind fixes; check() names what is still needed.
    int addStep(const QString &kind, int at = -1);
    int duplicateStep(int step);   // the copy follows the step
    int moveStep(int step, int to);
    bool removeStep(int step);

    // `path` is written as in a diagnostic: "title", "quiz.choices[1].text".
    // Missing objects and lists on the way are made, an index one past the end
    // appends, and an undefined value removes the field or item. False when
    // nothing changed or the path does not fit what is there. Changes of text
    // or a number in one field in a row are undone together.
    bool setField(int step, const QString &path, const QJsonValue &value);
    // Likewise for the lesson's own fields; not the steps, format or kind.
    bool setLessonField(const QString &path, const QJsonValue &value);
    // The id it is saved under. Not a change of the author's, so not undone: an
    // undo can bring an earlier id back, and the maker sets it again to save.
    void setId(const QString &id) { state_.lesson.insert("id", id); }
    // Adds or replaces a file. False when it is unchanged or when the path is
    // absolute, leaves the lesson's folder or names the lesson file itself.
    bool addFile(const QString &path, const QByteArray &bytes);

    // The problems the real loader finds, reading only the draft's own files.
    // `step` is a stepId and `field` a path for setField.
    QList<Tutorial::Diagnostic> check() const;

    QUndoStack *undoStack() { return &undo_; }

    struct State {
        QJsonObject lesson;
        QMap<QString, QByteArray> files;
        bool operator==(const State &o) const { return lesson == o.lesson && files == o.files; }
    };

private:
    class Change;
    // Pushes the change. A non-empty `mergeKey` joins it to the last change with that key.
    bool apply(const State &after, const QString &text, const QString &mergeKey = QString());
    int insertStep(const QString &baseId, const QJsonObject &step, int at, const QString &text);

    State state_;
    QUndoStack undo_;
};

} // namespace Learn
