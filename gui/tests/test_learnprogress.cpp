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
        Session k(l);
        k.start();
        k.skip(1);
        u.check(Learn::earnedSkills(k, 0).isEmpty(), "a skipped step shows no skill");
        k.continueStep();
        k.skip(1);
        u.check(Learn::earnedSkills(k, 2) == l.skills, "skipping the last step still finishes the lesson");
        u.check(Learn::shownSkills(k) == QStringList({"whole", "third", "second"}),
                "the last card names only the skills that were shown");
        Session all(l);
        all.start();
        all.skip(3);
        u.check(all.state() == Session::State::Finished && Learn::shownSkills(all).isEmpty(), "a lesson that was only skipped shows none");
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

    // D-297 Task 13: the time of a record, and what Home offers.
    {
        QTemporaryDir other;
        const QString file = other.filePath("home.ini");
        Progress h(nullptr, file);
        int told = 0;
        QObject::connect(&h, &Progress::changed, [&] { ++told; });
        const auto &index = Learn::bundled();
        const auto *a = index.find("evolve-first-run"), *b = index.find("evolve-predict"), *c = index.find("design-tour");
        u.check(a && b && c && a->stepIds.size() == a->steps && a->steps > 2 && b->steps > 1, "the index keeps the step ids");
        if (!a || !b || !c) return;
        auto run = [](const Learn::Entry &e, int step, bool finished, const QString &at) {
            QJsonObject r{{"lesson", e.id}, {"content_version", e.contentVersion}, {"step", e.stepIds[step]}, {"finished", finished}};
            if (!at.isEmpty()) r.insert("saved_at", at);
            return r;
        };
        u.check(!Learn::latestUnfinished(index, h) && !Learn::latestFinished(index, h) && Learn::resumeStep(*a, h) == -1,
                "a new user has nothing to continue");
        h.save(b->id, run(*b, 1, false, {}));
        u.check(Learn::latestUnfinished(index, h) == b && Learn::resumeStep(*b, h) == 1, "a record without a time counts");
        h.save(a->id, run(*a, 2, false, "2026-12-28T10:00:00.000Z"));
        u.check(Learn::latestUnfinished(index, h) == a, "a record with a time is later than one without");
        h.save(b->id, run(*b, 1, false, "2026-12-28T11:00:00.000Z"));
        u.check(Learn::latestUnfinished(index, h) == b && told == 2, "the latest record wins, and a new time alone sends no change");
        h.save(b->id, run(*b, 1, true, "2026-12-28T12:00:00.000Z"));
        h.save(c->id, run(*c, 0, true, "2026-12-28T11:30:00.000Z"));
        u.check(Learn::latestUnfinished(index, h) == a && Learn::latestFinished(index, h) == b, "a finished run is not offered again");
        // The combined tour was removed (D-297 Task 27); its record stays in a user's settings.
        QJsonObject gone{{"lesson", "se-fit"}, {"content_version", "1"}, {"step", "tank"}, {"finished", false}, {"saved_at", "2026-12-28T12:30:00.000Z"}};
        h.save("se-fit", gone);
        u.check(!index.find("se-fit") && Learn::latestUnfinished(index, h) == a, "the record of a removed tutorial is not offered");
        gone.insert("finished", true);
        h.save("se-fit", gone);
        u.check(Learn::latestFinished(index, h) == b, "a removed tutorial is not the latest finished one");
        auto edited = run(*a, 2, false, "2026-12-28T13:00:00.000Z");
        edited.insert("content_version", "older");
        h.save(a->id, edited);
        u.check(Learn::resumeStep(*a, h) == -1 && !Learn::latestUnfinished(index, h), "a run of an edited tutorial cannot be continued");
    }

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
