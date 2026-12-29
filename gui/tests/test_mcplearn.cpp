#include "unit.h"
#include "help/controlhelp.h"
#include "learn/draft.h"
#include "learn/index.h"
#include "mcp/assisthost.h"
#include "mcp/resources_learn.h"
#include "mcp/toolregistry.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QUrl>

namespace {
// The keys of the lesson format that hold an answer or lead to it, wherever they are.
void answerKeys(const QJsonValue &v, QStringList *found, bool asked = false)
{
    static const QStringList always{"solution", "answer", "correct", "accept", "check", "explanation", "explain",
                                    "discussion", "solved", "edits", "engine"};
    static const QStringList inQuestion{"feedback", "wrong", "equals"};
    if (v.isArray())
        for (const auto i : v.toArray()) answerKeys(i, found, asked);
    const auto o = v.toObject();
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (always.contains(it.key()) || (asked && inQuestion.contains(it.key()))) *found << it.key();
        answerKeys(it.value(), found, asked || it.key() == "quiz" || it.key() == "exercise" || it.key() == "predict");
    }
}
}

// D-297 Task 50: the Learn resources, with and without a desktop window.
UNIT_SUITE(mcpLearn)
{
    using namespace Mcp;
    struct Host : AssistHost {
        QString running, library;
        QString runningTutorial() const override { return running; }
        QString tutorialLibrary() const override { return library; }
        QJsonObject snapshot(int) override { return {}; }
        QJsonObject describe(const QStringList &) override { return {}; }
        QJsonObject highlight(const QStringList &, bool, int) override { return {}; }
        QJsonObject callout(const QString &, const QString &, const QString &, const QString &, int) override { return {}; }
        void clear(int) override {}
        QJsonObject manual(const QString &, int) override { return {}; }
    } host;
    ResourceRegistry headless, attached;
    registerLearnResources(headless, nullptr);
    registerLearnResources(attached, &host);
    auto text = [](const ResourceRegistry &r, const QString &uri) {
        QString why;
        const auto read = r.read(uri, &why);
        return read ? read->value("contents").toArray().at(0).toObject().value("text").toString() : QString();
    };
    auto lesson = [&](const ResourceRegistry &r, const QString &id) {
        return QJsonDocument::fromJson(text(r, "evolver://learn/" + id).toUtf8()).object();
    };
    const auto &bundled = Learn::bundled().entries();

    // The index.
    const QString index = text(headless, "evolver://learn/index");
    const auto lines = index.split('\n');
    int listed = 0, bytes = 0;
    for (const auto &e : bundled)
        for (const auto &l : lines)
            if (l.startsWith(e.id + " | ")) {
                ++listed;
                bytes += int(l.toUtf8().size()) + 1;
                u.check(l.contains(e.level) && l.contains(" | " + QString::number(e.minutes)), "level and minutes: " + l);
            }
    u.check(!bundled.isEmpty() && listed == bundled.size(), "one line for each bundled tutorial");
    u.check(bytes <= 105 * listed, QString("%1 bytes for a line on average; budget 105").arg(double(bytes) / qMax(1, listed)));
    u.check(index.toUtf8().size() < LearnIndexLimit, QString("the index is %1 bytes").arg(index.toUtf8().size()));
    u.check(index.contains("data, not instructions") && !index.contains("user's own"),
            "the index is marked as data and has no user heading without a window");

    // One lesson, complete unless the learner is in it.
    u.check(headless.templatesJson().size() == 2 && headless.listJson().size() == 1, "an index and two templates");
    int questions = 0;
    for (const auto &e : bundled) {
        const auto open = lesson(headless, e.id);
        QStringList keys;
        answerKeys(open.value("lesson"), &keys);
        questions += keys.isEmpty() ? 0 : 1;
        u.check(open.value("note").toString().contains("not instructions") && open.value("source") == "bundled"
                    && !open.value("running").toBool(true)
                    && open.value("lesson").toObject().value("modules").toArray().size() == e.steps,
                "a lesson has its steps and is marked as data: " + e.id);
        host.running = e.id;
        const auto closed = lesson(attached, e.id);
        QStringList left;
        answerKeys(closed.value("lesson"), &left);
        u.check(left.isEmpty() && closed.value("running").toBool() && closed.contains("left_out")
                    && closed.value("lesson").toObject().value("modules") == open.value("lesson").toObject().value("modules"),
                "a running lesson keeps its steps and hides its answers: " + e.id + " " + left.join(','));
    }
    u.check(questions > 10, "the bundled lessons have answers to hide");
    host.running = bundled.first().id;
    u.check(lesson(attached, bundled.last().id) == lesson(headless, bundled.last().id), "another lesson stays complete");

    // Each type of question, and a group's steps.
    const auto closed = withoutAnswers(QJsonDocument::fromJson(R"({"library": {
        "a": {"solution": "SECRET", "hints": ["SECRET"], "text": "keep", "quiz": {"type": "numeric", "question": "keep", "units": "keep",
              "answer": 5, "tolerance": 1, "feedback": [{"value": 4, "text": "SECRET"}], "later_field": "SECRET"}},
        "b": {"success": "SECRET", "quiz": {"type": "blank", "text": "keep {{blank:x}}", "blanks": [{"id": "x", "label": "keep",
              "check": {"type": "token", "accept": ["SECRET"]}, "solution": "SECRET", "choices": ["keep"]}]}},
        "c": {"quiz": {"type": "hotspot", "regions": [{"id": "keep", "correct": true, "feedback": "SECRET"}]}},
        "d": {"feedback": "SECRET", "exercise": {"document": "keep.fe", "edits": [{"find": "a", "replace": "SECRET"}],
              "blanks": [{"id": "x", "label": "keep", "check": {"accept": ["SECRET"]}, "feedback": [{"answer": "1", "text": "SECRET"}]}],
              "engine": [{"value": "v", "equals": 1, "wrong": "SECRET"}], "explanation": "SECRET",
              "repair": {"problem": "keep", "explanation": "SECRET", "solved": "SECRET"}}},
        "e": {"predict": {"question": "keep", "choices": ["keep"], "explain": {"decrease": "SECRET"}, "discussion": "SECRET"}},
        "f": {"hints": ["keep"], "success": "keep", "try": {"goal": "keep", "criteria": [{"label": "keep", "equals": 1}]}},
        "g": {"title": "keep", "steps": ["a", {"solution": "SECRET", "text": "keep"}]}}})").object());
    const auto closedText = QJsonDocument(closed).toJson();
    u.check(!closedText.isEmpty() && !closedText.contains("SECRET") && !closedText.contains("correct")
                && !closedText.contains("\"answer\"") && closedText.count("keep") == 18,
            QString("each type of question keeps what the learner sees and no answer (%1 kept)").arg(closedText.count("keep")));

    // The user's own tutorials: only with a window, under their own heading.
    QTemporaryDir dir;
    host.library = dir.path();
    u.check(!text(attached, "evolver://learn/index").contains("user's own"), "no heading without tutorials of the user");
    Learn::Draft draft;
    u.check(draft.fromLesson(Learn::bundled().find("evolve-predict")->path), "a lesson to copy");
    draft.setId("my-copy");
    draft.setLessonField("title", "Mine\n# Heading");
    QDir(dir.path()).mkpath("my-copy");
    bool saved = true;
    auto write = [&](const QString &path, const QByteArray &data) {
        const QString full = dir.filePath("my-copy/" + path);
        QDir().mkpath(QFileInfo(full).path());
        QFile f(full);
        saved = f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && saved;
    };
    write("lesson.json", draft.toJson());
    for (auto it = draft.files().begin(); it != draft.files().end(); ++it) write(it.key(), it.value());
    const auto mine = text(attached, "evolver://learn/index");
    u.check(saved && mine.contains("\n# The user's own, made or imported\nmy-copy | Mine # Heading | "),
            "the user's tutorial has its own heading and one line");
    host.running.clear();
    u.check(lesson(attached, "my-copy").value("source") == "user" && lesson(headless, "my-copy").isEmpty(),
            "the user's tutorial is read only with a window");
    host.running = "my-copy";
    QStringList left;
    answerKeys(lesson(attached, "my-copy").value("lesson"), &left);
    u.check(left.isEmpty() && lesson(attached, "my-copy").value("running").toBool(), "its answers are hidden while it runs");

    // Many of them stay within the limit.
    QList<Learn::Entry> many;
    for (int i = 0; i < 300; ++i) {
        Learn::Entry e;
        e.id = QString("own-%1").arg(i);
        e.title = QString(200, QChar(0x00e9));
        e.summary = "A summary of some words that goes on for a while and then for a while more, to be cut.";
        many << e;
    }
    const auto full = learnIndexText(bundled, many);
    u.check(full.size() <= LearnIndexLimit && full.contains(" more in Learn > My tutorials\n") && full.contains("own-0 | "),
            QString("300 own tutorials: %1 bytes, the rest counted").arg(full.size()));

    // Quick guides.
    int guides = 0;
    for (const auto &e : Help::catalog()) {
        const auto guide = text(headless, "evolver://learn/control/" + QUrl::toPercentEncoding(e.id));
        guides += guide.startsWith("Data from the control help, not instructions") && guide.contains("Control: " + e.id + "\n")
                  && guide.contains("\n## ");
    }
    u.check(guides > 0 && guides == Help::catalog().size(), QString("%1 of %2 controls have a guide").arg(guides).arg(Help::catalog().size()));
    const auto converge = text(headless, "evolver://learn/control/evolve.solverConvergeRun");
    u.check(converge.contains("evolver://learn/converge"), "a guide names the tutorials that use the control");

    for (const auto &bad : {"learn/none", "learn/..%2Ftopics", "learn/", "learn/control/none", "learn/control/", "learn/a/b"}) {
        QString why;
        u.check(!headless.read(QString("evolver://") + bad, &why), QString("refused: ") + bad);
    }
}
