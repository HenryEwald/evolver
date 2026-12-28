// D-297 Task 8: finished tutorials and known skills.
#include "unit.h"
#include "learn/progress.h"

#include <QDate>
#include <QJsonDocument>
#include <QTemporaryDir>

using Learn::Progress;
using Tutorial::Session;

namespace {

Tutorial::Lesson lesson()
{
    Tutorial::Lesson l;
    l.formatVersion = 3;
    l.id = "drop";
    l.contentVersion = "one";
    l.skills = {"whole", "third"};
    for (const QString &id : {"first", "second", "third"}) {
        Tutorial::Step s;
        s.instanceId = s.title = id;
        s.complete = "continue";
        s.skill = id;
        s.solution = "g 5";
        l.steps << s;
    }
    return l;
}

QJsonObject stored(const QString &ini, const QString &key)
{
    return QJsonDocument::fromJson(QSettings(ini, QSettings::IniFormat).value(key).toByteArray()).object();
}

} // namespace

UNIT_SUITE(learnProgress)
{
    QTemporaryDir directory;
    const QString ini = directory.filePath("settings.ini");
    Progress p(nullptr, ini);
    int changes = 0;
    QObject::connect(&p, &Progress::changed, [&] { ++changes; });

    // States over a run of the real session.
    u.check(p.state("drop") == Progress::State::New && p.finishedIds().isEmpty(), "no record is New");
    auto l = lesson();
    Session s(l);
    s.start();
    p.save(l.id, s.progress());
    u.check(p.state("drop") == Progress::State::Started && p.finishedIds().isEmpty() && changes == 1,
            "a started lesson is Started, and changed() is sent once");
    p.save(l.id, s.progress());
    u.check(changes == 1, "saving the same record sends no change");
    u.check(stored(ini, "tutorials/progress/drop") == s.progress(), "the record is under the key older versions used");

    // Skills from steps and from finishing.
    u.check(Learn::earnedSkills(s, 0).isEmpty(), "a step that is not done shows no skill");
    s.continueStep();
    u.check(Learn::earnedSkills(s, 0) == QStringList{"first"}, "completing a step shows its skill");
    s.revealSolution();
    s.continueStep();
    u.check(Learn::earnedSkills(s, 1).isEmpty(), "a step done after Show solution shows no skill");
    s.revealSolution();
    s.continueStep();
    u.check(s.state() == Session::State::Finished
                && Learn::earnedSkills(s, 2) == QStringList({"whole", "third"}),
            "finishing the lesson shows the lesson's skills, even after a solution");
    u.check(Learn::earnedSkills(s, -1).isEmpty() && Learn::earnedSkills(s, 9).isEmpty(), "no such step, no skill");
    {
        l.steps[0].hints = QStringList{"h"};
        Session h(l);
        h.start();
        h.nextHint();
        h.continueStep();
        u.check(Learn::earnedSkills(h, 0) == QStringList{"first"}, "a hint does not take the skill away");
    }

    // Finished, then edited, then started again.
    p.save(l.id, s.progress());
    u.check(p.state("drop") == Progress::State::Finished && p.finishedIds() == QSet<QString>{"drop"}, "finished");
    l.contentVersion = "two";
    u.check(Session::resumeIndex(l, p.record(l.id)) == -1 && p.state("drop") == Progress::State::Finished,
            "finished stays finished after the content changes");
    Session again(l);
    again.start();
    again.continueStep();
    p.save(l.id, again.progress());
    again.continueStep();
    p.save(l.id, again.progress());
    u.check(p.state("drop") == Progress::State::Finished && p.finishedIds().contains("drop"),
            "finished stays finished when the edited lesson is started again");
    u.check(Session::resumeIndex(l, p.record(l.id)) == 2, "the new run can still be resumed");

    // Skills store.
    changes = 0;
    p.learn("refine", "drop");
    const auto refine = stored(ini, "learn/skills").value("refine").toObject();
    u.check(p.knows("refine") && !p.knows("solve") && changes == 1, "a learned skill is known");
    u.check(refine.value("lesson") == "drop"
                && QDate::fromString(refine.value("date").toString(), Qt::ISODate).isValid(),
            "a skill keeps its lesson and date");
    p.learn("refine", "other");
    p.learn(QString(), "other");
    u.check(stored(ini, "learn/skills").value("refine").toObject() == refine && changes == 1,
            "learning it again keeps the first lesson; an empty skill is ignored");
    p.learn("solve", "other");
    u.check(Progress(nullptr, ini).knows("solve"), "another reader sees the skill");
    p.forget("refine");
    p.forget("refine");
    u.check(!p.knows("refine") && p.knows("solve") && changes == 3, "forget removes one skill, once");

    // Resets.
    p.save("other", QJsonObject{{"finished", true}});
    QSettings(ini, QSettings::IniFormat).setValue("tutorials/presentation", "panel");
    changes = 0;
    p.reset(QString());
    p.reset("missing");
    u.check(changes == 0 && p.finishedIds().size() == 2, "resetting nothing changes nothing");
    p.reset("drop");
    u.check(p.state("drop") == Progress::State::New && p.state("other") == Progress::State::Finished
                && p.knows("solve") && changes == 1,
            "reset clears one lesson and keeps the skills");
    p.resetAll();
    u.check(p.finishedIds().isEmpty() && p.state("other") == Progress::State::New && !p.knows("solve") && changes == 2,
            "reset all clears the records and the skills");
    u.check(QSettings(ini, QSettings::IniFormat).value("tutorials/presentation") == "panel",
            "reset all keeps the other tutorial settings");
    QSettings(ini, QSettings::IniFormat).setValue("tutorials/progress/bad", "not json");
    u.check(p.state("bad") == Progress::State::New && p.finishedIds().isEmpty(), "an unreadable record is New");
}
