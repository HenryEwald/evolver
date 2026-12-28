#pragma once
// D-297 Task 8: which tutorials are finished and which skills the user has
// shown. Everything is read from the settings on each call, so a second window
// or process sees the same state.
#include "tutorial/session.h"

#include <QObject>
#include <QSettings>

namespace Learn {

class Progress : public QObject
{
    Q_OBJECT
public:
    enum class State { New, Started, Finished };

    // iniPath: an INI file used instead of appSettings() (unit tests).
    explicit Progress(QObject *parent = nullptr, const QString &iniPath = QString());

    // Finished stays Finished when the lesson's content changes and when the
    // user starts it again; the new run can still be resumed.
    State state(const QString &lessonId) const;
    QSet<QString> finishedIds() const;

    // Skills: learn() keeps the lesson and date of the first time.
    bool knows(const QString &skill) const;
    void learn(const QString &skill, const QString &lessonId);
    void forget(const QString &skill);

    void reset(const QString &lessonId);   // the lesson's record; its skills stay
    void resetAll();                       // every record and every skill

    // The session's record of a lesson (tutorials/progress/<id>), for the player.
    QJsonObject record(const QString &lessonId) const;
    void save(const QString &lessonId, QJsonObject record);

signals:
    void changed();   // after the settings hold the new value; not when nothing changed

private:
    QSettings settings() const;
    QJsonObject skills() const;
    void setSkills(const QJsonObject &);
    QString iniPath_;
};

// The one the application uses.
Progress &progress();

// The skills shown by completing `step`, asked just after the session took its
// completion: the step's own unless its solution or answer was shown, and the
// lesson's when that finished it.
QStringList earnedSkills(const Tutorial::Session &, int step);

} // namespace Learn
