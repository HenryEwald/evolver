// D-297 Task 8: tutorial progress and known skills (see progress.h).
#include "learn/progress.h"
#include "appsettings.h"

#include <QDate>
#include <QJsonDocument>

namespace Learn {

namespace {
const QString recordGroup = QStringLiteral("tutorials/progress");
const QString skillsKey = QStringLiteral("learn/skills");

const QString savedAt = QStringLiteral("saved_at");   // UTC, ISO 8601 with ms, so text order is time order

QString recordKey(const QString &id) { return recordGroup + '/' + id; }

QJsonObject object(const QVariant &v) { return QJsonDocument::fromJson(v.toByteArray()).object(); }
QByteArray bytes(const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

// `finished` is the last run; `finished_before` an earlier one.
bool everFinished(const QJsonObject &r)
{
    return r.value("finished").toBool() || r.value("finished_before").toBool();
}
} // namespace

Progress::Progress(QObject *parent, const QString &iniPath) : QObject(parent), iniPath_(iniPath) {}

QSettings Progress::settings() const
{
    return iniPath_.isEmpty() ? appSettings() : QSettings(iniPath_, QSettings::IniFormat);
}

QJsonObject Progress::record(const QString &lessonId) const
{
    return lessonId.isEmpty() ? QJsonObject() : object(settings().value(recordKey(lessonId)));
}

void Progress::save(const QString &lessonId, QJsonObject record)
{
    if (lessonId.isEmpty()) return;
    const auto old = this->record(lessonId);
    if (everFinished(old)) record.insert("finished_before", true);
    if (record == old) return;
    settings().setValue(recordKey(lessonId), bytes(record));
    auto before = old, now = record;
    before.remove(savedAt);
    now.remove(savedAt);
    if (before == now) return;
    emit changed();
}

Progress::State Progress::state(const QString &lessonId) const
{
    const auto r = record(lessonId);
    return r.isEmpty() ? State::New : everFinished(r) ? State::Finished : State::Started;
}

QSet<QString> Progress::finishedIds() const
{
    auto s = settings();
    s.beginGroup(recordGroup);
    QSet<QString> ids;
    for (const auto &id : s.allKeys())
        if (everFinished(object(s.value(id)))) ids << id;
    return ids;
}

QJsonObject Progress::skills() const { return object(settings().value(skillsKey)); }

void Progress::setSkills(const QJsonObject &o)
{
    settings().setValue(skillsKey, bytes(o));
    emit changed();
}

bool Progress::knows(const QString &skill) const { return skills().contains(skill); }

void Progress::learn(const QString &skill, const QString &lessonId)
{
    auto all = skills();
    if (skill.isEmpty() || all.contains(skill)) return;
    all.insert(skill, QJsonObject{{"lesson", lessonId}, {"date", QDate::currentDate().toString(Qt::ISODate)}});
    setSkills(all);
}

void Progress::forget(const QString &skill)
{
    auto all = skills();
    if (!all.contains(skill)) return;
    all.remove(skill);
    setSkills(all);
}

void Progress::reset(const QString &lessonId)
{
    auto s = settings();
    // Never remove(""), which would empty the group.
    if (lessonId.isEmpty() || !s.contains(recordKey(lessonId))) return;
    s.remove(recordKey(lessonId));
    emit changed();
}

void Progress::resetAll()
{
    auto s = settings();
    s.remove(recordGroup);
    s.remove(skillsKey);
    emit changed();
}

Progress &progress()
{
    static Progress shared;
    return shared;
}

int resumeStep(const Entry &e, const Progress &p)
{
    return Tutorial::Session::resumeIndex(e.id, e.contentVersion, e.stepIds, p.record(e.id));
}

namespace {
// The entry with the latest record among those `wanted`; the first one on a
// tie, as records from before Task 13 have no time.
template<class Wanted> const Entry *latest(const Index &index, const Progress &p, Wanted wanted)
{
    const Entry *best = nullptr;
    QString time;
    for (const auto &e : index.entries()) {
        const auto r = p.record(e.id);
        if (r.isEmpty() || !wanted(e, r)) continue;
        const QString at = r.value(savedAt).toString();
        if (!best || at > time) { best = &e; time = at; }
    }
    return best;
}
} // namespace

const Entry *latestUnfinished(const Index &index, const Progress &p)
{
    return latest(index, p, [&](const Entry &e, const QJsonObject &) { return resumeStep(e, p) >= 0; });
}

const Entry *latestFinished(const Index &index, const Progress &p)
{
    return latest(index, p, [](const Entry &, const QJsonObject &r) { return r.value("finished").toBool(); });
}

QStringList earnedSkills(const Tutorial::Session &session, int step)
{
    QStringList skills;
    const auto &lesson = session.lesson();
    if (step < 0 || step >= lesson.steps.size() || !(session.completed(step) || session.skipped(step))) return skills;
    const QString own = lesson.steps[step].skill;
    if (session.completed(step) && !own.isEmpty() && !session.help(step).solution) skills << own;
    if (session.state() == Tutorial::Session::State::Finished && session.completedCount() > 0) skills << lesson.skills;
    skills.removeDuplicates();
    return skills;
}

QStringList shownSkills(const Tutorial::Session &session)
{
    QStringList skills;
    if (session.state() != Tutorial::Session::State::Finished) return skills;
    for (int i = 0; i < session.lesson().steps.size(); ++i) skills << earnedSkills(session, i);
    skills.removeDuplicates();
    return skills;
}

} // namespace Learn
