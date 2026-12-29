#include "unit.h"
#include "learnquestions.h"
#include "help/controlhelp.h"
#include "ide/manualindex.h"
#include "learn/advice.h"
#include "learn/draft.h"
#include "learn/index.h"
#include "mcp/assisthost.h"
#include "mcp/resources_learn.h"
#include "mcp/schema.h"
#include "mcp/tools_learn.h"
#include "mcp/toolregistry.h"

#include <QDir>
#include <QElapsedTimer>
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

// D-297 Task 51: learn_search, with and without a desktop window.
UNIT_SUITE(mcpLearnSearch)
{
    using namespace Mcp;
    struct Host : AssistHost {
        QString library;
        Ide::ManualIndex pages = Ide::ManualIndex::load(QStringLiteral(EVOLVER_SOURCE_ROOT "/doc"));
        int asked = 0;
        QString tutorialLibrary() const override { return library; }
        const Ide::ManualIndex *manualIndex() override { ++asked; return &pages; }
        QJsonObject snapshot(int) override { return {}; }
        QJsonObject describe(const QStringList &) override { return {}; }
        QJsonObject highlight(const QStringList &, bool, int) override { return {}; }
        QJsonObject callout(const QString &, const QString &, const QString &, const QString &, int) override { return {}; }
        void clear(int) override {}
        QJsonObject manual(const QString &, int) override { return {}; }
    } host;
    ToolRegistry headless, attached, noManual;   // with the toolsets a server has by default
    ResourceRegistry resources;
    registerLearnTools(headless, nullptr, QStringLiteral(EVOLVER_SOURCE_ROOT "/doc"));
    registerLearnTools(attached, &host, "no such folder");
    registerLearnTools(noManual, nullptr, {});
    registerLearnResources(resources, nullptr);
    const auto *spec = headless.find("learn_search");
    u.check(spec && spec->readOnly && spec->toolset == "core", "a read-only tool that a server without a window lists");
    if (!spec) return;
    u.check(effect("learn_search", {}) == Effect::Inspect && spec->description.count(". ") == 1, "effect Inspect, two sentences");
    auto run = [](const ToolRegistry &r, const QJsonObject &args) {
        ToolResult out;
        r.find("learn_search")->handler(args, ToolContext{}, [&](const ToolResult &x) { out = x; });
        return out;
    };
    auto matches = [&](const ToolRegistry &r, const QJsonObject &args) {
        QList<QJsonObject> list;
        for (const auto v : run(r, args).structured.value("matches").toArray()) list << v.toObject();
        return list;
    };
    auto bytes = [](const ToolResult &r) {
        return QJsonDocument(r.structured).toJson(QJsonDocument::Compact).size() + r.summary.toUtf8().size();
    };

    // The questions of Task 7. Some of the tutorials are not written yet.
    int written = 0;
    qsizetype largest = 0;
    qint64 slowest = 0;
    run(headless, {{"query", "mesh"}});   // reads the manual
    for (const auto &[question, id] : learnQuestions()) {
        QElapsedTimer timer;
        timer.start();
        const auto r = run(headless, {{"query", question}});
        slowest = qMax(slowest, timer.elapsed());
        const auto list = matches(headless, {{"query", question}});
        largest = qMax(largest, bytes(r));
        bool complete = !r.isError && !list.isEmpty() && list.size() <= LearnSearchMatches;
        for (const auto &m : list) {
            const auto kind = m.value("kind").toString(), uri = m.value("uri").toString();
            complete &= !m.value("id").toString().isEmpty() && !m.value("title").toString().isEmpty();
            QString why;
            if (kind == "manual") complete &= QFile::exists(QStringLiteral(EVOLVER_SOURCE_ROOT "/doc/") + uri.section('/', -1));
            else complete &= resources.read(uri, &why).has_value() && !m.value("summary").toString().isEmpty();
            if (kind == "tutorial") complete &= !m.value("level").toString().isEmpty() && m.value("minutes").toInt() > 0;
        }
        u.check(complete, QString("\"%1\" has complete matches: %2").arg(question, r.summary));
        if (!Learn::bundled().find(id)) continue;
        ++written;
        u.check(!list.isEmpty() && list[0].value("id") == id, QString("\"%1\" finds %2: %3").arg(question, id, r.summary));
    }
    u.check(written >= 10, QString("%1 of %2 questions have their tutorial").arg(written).arg(learnQuestions().size()));
    u.check(largest <= LearnSearchBytes, QString("MEASURED largest reply %1 bytes, slowest %2 ms").arg(largest).arg(slowest));

    // Kind, level and limit.
    for (const QString kind : {"tutorial", "control", "manual"}) {
        const auto list = matches(headless, {{"query", "hessian"}, {"kind", kind}});
        bool only = !list.isEmpty();
        for (const auto &m : list) only &= m.value("kind") == kind;
        u.check(only, "only the kind asked for: " + kind);
    }
    const QList<QPair<QString, QString>> levels{{"basic", "mesh"}, {"intermediate", "hessian"}, {"advanced", "eigenvalues"}};
    for (const auto &[level, query] : levels) {
        const auto list = matches(headless, {{"query", query}, {"level", level}});
        bool only = !list.isEmpty();
        for (const auto &m : list) only &= m.value("kind") == "tutorial" && m.value("level") == level;
        u.check(only, "only tutorials of the level asked for: " + level);
    }
    const auto two = run(headless, {{"query", "mesh"}, {"limit", 2}});
    u.check(two.structured.value("matches").toArray().size() == 2 && two.structured.value("truncated").toBool(), "the limit holds and says so");
    const auto none = run(headless, {{"query", "zzzqqq"}});
    u.check(!none.isError && none.structured.value("matches").toArray().isEmpty() && !none.structured.value("truncated").toBool(true),
            "an unknown word is an empty reply, not an error");
    u.check(run(headless, {{"query", " "}}).isError && run(headless, {{"query", QString(201, 'a')}}).isError
                && run(headless, {{"query", "mesh"}, {"limit", 0}}).isError && run(headless, {{"query", "mesh"}, {"limit", 9}}).isError
                && run(headless, {{"query", "mesh"}, {"kind", "control"}, {"level", "basic"}}).isError,
            "an empty or long query, a limit outside 1 to 8 and a level for controls are refused");
    QString why;
    u.check(!validateArgs(spec->inputSchema, {{"query", "mesh"}, {"kind", "page"}}, &why)
                && !validateArgs(spec->inputSchema, {{"query", "mesh"}, {"level", "expert"}}, &why)
                && !validateArgs(spec->inputSchema, {{"query", 5}}, &why), "an unknown kind or level is refused");
    u.check(matches(noManual, {{"query", "mesh"}, {"kind", "manual"}}).isEmpty() && !matches(noManual, {{"query", "mesh"}}).isEmpty(),
            "without the manual the rest is found");
    u.check(!matches(attached, {{"query", "hessian"}, {"kind", "manual"}}).isEmpty() && host.asked == 1, "with a window its manual is used");
    matches(attached, {{"query", "hessian"}, {"kind", "tutorial"}});
    u.check(host.asked == 1, "a search for tutorials does not read the manual");

    // The user's own, with long texts in two bytes a letter.
    QTemporaryDir dir;
    Learn::Draft draft;
    u.check(draft.fromLesson(Learn::bundled().find("evolve-predict")->path), "a lesson to copy");
    draft.setLessonField("title", "Quokka " + QString(110, QChar(0x00e9)));
    draft.setLessonField("summary", "Quokka " + QString(190, QChar(0x00e9)));
    bool saved = true;
    for (int i = 0; i < 10; ++i) {
        const QString id = QString("quokka-%1-").arg(i) + QString(40, 'x');
        draft.setId(id);
        auto write = [&](const QString &path, const QByteArray &data) {
            const QString full = dir.filePath(id + '/' + path);
            QDir().mkpath(QFileInfo(full).path());
            QFile f(full);
            saved = f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && saved;
        };
        write("lesson.json", draft.toJson());
        for (auto it = draft.files().begin(); it != draft.files().end(); ++it) write(it.key(), it.value());
    }
    host.library = dir.path();
    const auto own = run(attached, {{"query", "quokka"}});
    const auto list = own.structured.value("matches").toArray();
    u.check(saved && list.size() >= 5 && list[0].toObject().value("uri").toString().startsWith("evolver://learn/quokka-")
                && own.structured.value("truncated").toBool() && bytes(own) <= LearnSearchBytes,
            QString("the user's tutorials are found: %1 in %2 bytes").arg(list.size()).arg(bytes(own)));
    u.check(matches(headless, {{"query", "quokka"}}).isEmpty(), "but not without a window");
}

// D-297 Task 52: lesson_draft, with and without a desktop window.
UNIT_SUITE(mcpLessonDraft)
{
    using namespace Mcp;
    struct Host : AssistHost {
        Learn::AdviceApp lessonApp() override
        {
            Learn::AdviceApp app;
            app.found = [](const QString &target) { return target != "evolve.refine"; };
            app.published = [](const QString &path) { return path == "total_energy" ? std::optional<QString>("6") : std::nullopt; };
            return app;
        }
        QJsonObject snapshot(int) override { return {}; }
        QJsonObject describe(const QStringList &) override { return {}; }
        QJsonObject highlight(const QStringList &, bool, int) override { return {}; }
        QJsonObject callout(const QString &, const QString &, const QString &, const QString &, int) override { return {}; }
        void clear(int) override {}
        QJsonObject manual(const QString &, int) override { return {}; }
    } host;
    ToolRegistry headless, attached;   // with the toolsets a server has by default
    registerLearnTools(headless, nullptr, {});
    registerLearnTools(attached, &host, {});
    const auto *spec = headless.find("lesson_draft");
    u.check(spec && spec->readOnly && effect("lesson_draft", {}) == Effect::Inspect, "a read-only tool of effect Inspect, also without a window");
    if (!spec) return;
    auto run = [](const ToolRegistry &r, const QJsonObject &lesson, const QJsonObject &files = {}) {
        ToolResult out;
        r.find("lesson_draft")->handler({{"lesson", lesson}, {"files", files}}, ToolContext{}, [&](const ToolResult &x) { out = x; });
        return out;
    };
    auto problem = [](const ToolResult &r, const QString &step, const QString &field) {
        for (const auto v : r.structured.value("problems").toArray())
            if (v.toObject().value("step") == step && v.toObject().value("field") == field) return v.toObject();
        return QJsonObject();
    };
    auto show = [](const ToolResult &r) { return r.summary + " " + QString::fromUtf8(QJsonDocument(r.structured).toJson(QJsonDocument::Compact)).left(700); };

    const QJsonObject predict{{"kind", "predict"}, {"title", "Predict"}, {"text", "Choose, then run."}, {"workspace", "Evolve"},
                              {"target", "evolve.run"}, {"complete", "prediction.explained"},
                              {"predict", QJsonObject{{"value", "total_energy"}, {"question", "The energy will"}, {"run", "engine.runSucceeded"},
                                                      {"choices", QJsonArray{"decrease", "increase"}}, {"discussion", "What held it up?"},
                                                      {"explain", QJsonObject{{"decrease", "It goes down."}, {"increase", "It does not."}}}}}};
    const QJsonObject recap{{"kind", "recap"}, {"title", "Done"}, {"text", "You ran it. Refine next."}, {"complete", "continue"}};
    auto lessonOf = [&](const QJsonObject &first, const QJsonValue &practice) {
        QJsonObject o{{"format_version", 3}, {"kind", "evolver-tutorial"}, {"id", "made"}, {"title", "Made for you"},
                      {"modules", QJsonArray{"one", "end"}}, {"library", QJsonObject{{"one", first}, {"end", recap}}}};
        if (!practice.isUndefined()) o.insert("practice", practice);
        return o;
    };
    auto with = [](QJsonObject o, const QString &key, const QJsonValue &v) { o.insert(key, v); return o; };
    const QString cube = "vertices\n1 0 0 0\n";
    const QJsonObject model{{"model", "drop.fe"}};
    const auto good = lessonOf(predict, model);

    // Good ones, with each kind of practice.
    const auto fine = run(headless, good, {{"drop.fe", cube}});
    u.check(!fine.isError && fine.structured.value("passes").toBool() && fine.structured.value("count") == 0
                && fine.structured.value("not_checked").toArray().size() == 2, "a good lesson passes, and what was not checked is named: " + show(fine));
    const auto live = run(attached, good, {{"drop.fe", cube}});
    u.check(live.structured.value("passes").toBool() && live.structured.value("not_checked").toArray().isEmpty(), "with a window all is checked: " + show(live));
    u.check(run(headless, lessonOf(predict, "evolve-predict")).structured.value("count") == 0, "practice by the id of a bundled tutorial");
    u.check(run(headless, lessonOf(predict, "own")).structured.value("count") == 0, "practice on the user's own work");
    // Task 54: the example in the agent guide is one that passes, as the guide says.
    QFile guide(":/agent-guides/tutorials.md");
    u.check(guide.open(QIODevice::ReadOnly | QIODevice::Text), "the guide for tutorials opens");
    const auto example = QJsonDocument::fromJson(QString::fromUtf8(guide.readAll()).section("```json", 1, 1).section("```", 0, 0).toUtf8()).object();
    const auto shown = run(headless, example);
    u.check(!example.isEmpty() && shown.structured.value("count") == 0, "the guide's example has no problem and no advice: " + show(shown));
    Learn::Draft draft;
    bool refused = true;
    u.check(agentDraft(lessonOf(predict, "evolve-predict"), {}, &draft, &refused).isEmpty() && !refused && draft.files().size() == 1
                && draft.files().first().contains("vertices"), "the bundled practice file is in the draft");
    u.check(agentDraft(lessonOf(predict, "own"), {}, &draft, &refused).isEmpty() && draft.lesson().value("runs_on").toArray() == QJsonArray{"own"}
                && !draft.lesson().contains("practice"), "own sets runs_on");

    // Each kind of problem has its step, field and fix.
    struct Case { QString what; QJsonObject lesson; QString step, field, fix; bool blocks; };
    const QJsonObject own = lessonOf(predict, "own");
    const QList<Case> cases{
        {"no title", with(own, "title", ""), "", "title", "a value", true},
        {"unknown lesson field", with(own, "colour", "red"), "", "colour", "Allowed here: ", true},
        {"unknown step field", lessonOf(with(predict, "colour", "red"), "own"), "one", "colour", "Allowed here: ", true},
        {"unknown control", lessonOf(with(predict, "target", "control:no.such"), "own"), "one", "target", "learn_search", true},
        {"unknown event", lessonOf(with(recap, "complete", "no.event"), "own"), "one", "complete", "engine.runSucceeded", true},
        {"missing file", good, "", "practice.model", "in files", true},
        {"unknown practice", lessonOf(predict, "no-such-lesson"), "", "practice", "bundled tutorial", true},
        {"a level that does not exist", with(own, "level", "expert"), "", "level", "Correct", true},
        {"long text", lessonOf(with(predict, "text", QString(501, 'a')), "own"), "one", "text", "Shorten", false},
        {"no text", lessonOf(with(predict, "text", ""), "own"), "one", "text", "", true},
        {"no recap", with(own, "modules", QJsonArray{"one"}), "", "modules", "End with a recap", false},
        {"nothing decided", with(own, "modules", QJsonArray{"end"}), "", "modules", "Add a Try", false},
        {"another file's step", with(own, "modules", QJsonArray{"common.json#search.find"}), "", "modules", "library", true},
        {"old format", with(own, "format_version", 9), "", "format_version", "format_version to 3", true},
    };
    for (const auto &c : cases) {
        const auto r = run(headless, c.lesson);
        const auto p = problem(r, c.step, c.field);
        const bool complete = !p.isEmpty() && !p.value("problem").toString().isEmpty() && !p.value("fix").toString().isEmpty();
        u.check(!r.isError && complete && p.value("fix").toString().contains(c.fix) && (!c.blocks || !r.structured.value("passes").toBool(true))
                    && (c.what == "no text" || p.value("blocks").toBool() == c.blocks), c.what + ": " + show(r));
    }
    const QJsonObject tryStep{{"kind", "try"}, {"title", "Try"}, {"text", "Refine."}, {"workspace", "Evolve"}, {"target", "evolve.refine"},
                              {"try", QJsonObject{{"criteria", QJsonArray{QJsonObject{{"label", "Area"}, {"value", "total_area"}, {"equals", 1}, {"tolerance", 1}}}}}}};
    const auto now = run(attached, lessonOf(tryStep, "own"));
    u.check(problem(now, "one", "target").value("fix").toString().startsWith("Open its panel")
                && problem(now, "one", "try.criteria[0].value").value("problem").toString().contains("total_area is not published")
                && !problem(now, "one", "target").value("blocks").toBool(true), "a control not found and a value not published are advice: " + show(now));
    const auto blind = run(headless, lessonOf(tryStep, "own"));
    u.check(problem(blind, "one", "target").isEmpty() && blind.structured.value("not_checked").toArray().size() == 2, "neither without a window");

    // Exercises: a solution that fails, and what an edit or a blank brings in.
    auto blank = [&](const QString &solution, const QJsonArray &edits = {}) {
        QJsonObject exercise{{"document", "blanks.fe"},
                             {"blanks", QJsonArray{QJsonObject{{"id", "gap"}, {"label", "Gap"}, {"solution", solution},
                                                               {"check", QJsonObject{{"type", "token"}, {"accept", QJsonArray{"3"}}}}}}}};
        if (!edits.isEmpty()) exercise.insert("edits", edits);
        return lessonOf({{"kind", "blank"}, {"title", "Fill in"}, {"text", "Type it."}, {"workspace", "Editor"},
                         {"complete", "exercise.passed"}, {"exercise", exercise}}, "own");
    };
    const QJsonObject gaps{{"blanks.fe", "vertices\n1 0 0 {{blank:gap}}\n// end\n"}};
    const auto wrong = run(headless, blank("4"), gaps);
    u.check(problem(wrong, "one", "exercise.blanks[0].solution").value("fix").toString().contains("accepted"), "a solution that does not pass: " + show(wrong));
    const auto right = run(headless, blank("3"), gaps);
    u.check(right.structured.value("passes").toBool() && QJsonDocument(right.structured).toJson().contains("not run in the engine"),
            "an exercise passes, and the engine check is named as left out: " + show(right));
    u.check(run(headless, blank("system \"x\""), gaps).isError, "a solution that runs a program is refused");
    u.check(run(headless, blank("3", {QJsonObject{{"find", "// end"}, {"replace", "exec \"x\""}}}), gaps).isError, "so is an edit");

    // Files.
    const auto evil = run(headless, good, {{"drop.fe", cube + "read\nsystem \"calc\"\n"}});
    u.check(evil.isError && evil.summary.contains("system (line 4)"), "a datafile with system is refused: " + evil.summary);
    u.check(run(headless, good, {{"drop.fe", cube + "read\nlist vertices | \"more\"\n"}}).isError && run(headless, good, {{"drop.evfd", "exec \"x\""}}).isError
                && !run(headless, good, {{"drop.fe", cube + "// system\n"}}).isError, "a pipe and exec too, a comment not");
    for (const QString name : {"../drop.fe", "C:/drop.fe", "/drop.fe", "drop.cmd", "nul.fe", ""})
        u.check(run(headless, good, {{name, cube}}).isError, "refused name: " + name);
    u.check(run(headless, good, {{"a.fe", cube}, {"A.FE", cube}}).isError && run(headless, good, {{"a.fe", 5}}).isError
                && run(headless, lessonOf(predict, "evolve-predict"), {{"cube.fe", cube}, {"fixtures/cube.fe", cube}}).isError,
            "two of one name and a file that is not text are refused");
    QJsonObject five;
    for (int i = 0; i < 5; ++i) five.insert(QString("%1.fe").arg(i), cube);
    u.check(run(headless, good, five).isError && run(headless, good, {{"drop.fe", QString(AgentFileBytes + 1, 'a')}}).isError
                && run(headless, with(good, "summary", QString(AgentLessonBytes, 'a'))).isError, "a fifth file, a large file and a large lesson are refused");
    u.check(!run(headless, lessonOf(predict, QJsonObject{{"model", ":/tutorials/fixtures/cube.fe"}})).structured.value("passes").toBool(true)
                && !run(headless, lessonOf(predict, QJsonObject{{"model", QStringLiteral(EVOLVER_SOURCE_ROOT "/fe/cube.fe")}})).structured.value("passes").toBool(true),
            "a lesson reads no other file");

    // Many problems: the list is cut, blocking ones first.
    QJsonObject bad = predict;
    for (int i = 0; i < 40; ++i) bad.insert(QString("wrong%1").arg(i), 1);
    const auto many = run(headless, with(lessonOf(bad, "own"), "modules", QJsonArray{"one"}));
    u.check(many.structured.value("problems").toArray().size() == AgentProblems && many.structured.value("count").toInt() == 41
                && many.structured.value("problems").toArray().last().toObject().value("blocks").toBool(), "30 of 41 problems are listed: " + many.summary);
}

// D-297 Task 53: what lesson_offer passes on and refuses; the card itself is in
// route learn-agent.
UNIT_SUITE(mcpLessonOffer)
{
    using namespace Mcp;
    struct Host : AssistHost {
        int offers = 0;
        QStringList basedOn;
        QString note, title, busy;
        QString offerLesson(Learn::Draft &draft, const QStringList &from, const QString &text, QString *why) override
        {
            if (!busy.isEmpty()) { *why = busy; return {}; }
            basedOn = from;
            note = text;
            title = draft.lesson().value("title").toString();
            draft.setId("made-2");
            return QString("offer-%1").arg(++offers);
        }
        QJsonObject snapshot(int) override { return {}; }
        QJsonObject describe(const QStringList &) override { return {}; }
        QJsonObject highlight(const QStringList &, bool, int) override { return {}; }
        QJsonObject callout(const QString &, const QString &, const QString &, const QString &, int) override { return {}; }
        void clear(int) override {}
        QJsonObject manual(const QString &, int) override { return {}; }
    } host;
    ToolRegistry headless, attached;
    registerLearnTools(headless, nullptr, {});
    registerLearnTools(attached, &host, {});
    u.check(!headless.find("lesson_offer"), "a server without a window does not list it");
    headless.setEnabledToolsets({"assist"});
    attached.setEnabledToolsets({"assist"});
    const auto *spec = attached.find("lesson_offer");
    u.check(spec && !spec->readOnly && effect("lesson_offer", {}) == Effect::Propose && !protectedCall("lesson_offer", {}),
            "effect Propose, which Only explain allows");
    if (!spec || !headless.find("lesson_offer")) return;
    auto run = [](const ToolRegistry &r, const QJsonObject &args) {
        ToolResult out;
        r.find("lesson_offer")->handler(args, ToolContext{}, [&](const ToolResult &x) { out = x; });
        return out;
    };
    auto lesson = [](const QJsonValue &practice, const QString &target = "control:evolve.refine") {
        QJsonObject o{{"format_version", 3}, {"kind", "evolver-tutorial"}, {"id", "made"}, {"title", "Refine once"},
                      {"modules", QJsonArray{"one", "end"}},
                      {"library", QJsonObject{{"one", QJsonObject{{"kind", "action"}, {"title", "Refine"}, {"text", "Choose Refine."}, {"workspace", "Evolve"},
                                                                  {"target", target}, {"complete", "engine.refineSucceeded"}}},
                                              {"end", QJsonObject{{"kind", "recap"}, {"title", "Done"}, {"text", "It is finer."}, {"complete", "continue"}}}}}};
        if (!practice.isUndefined()) o.insert("practice", practice);
        return o;
    };
    u.check(run(headless, {{"lesson", lesson("own")}}).summary == "requires an attached GUI session", "without a window it is refused");
    const auto good = run(attached, {{"lesson", lesson("evolve-predict")}, {"based_on", QJsonArray{"mesh-target", "evolve-predict"}}, {"note", " For\nyour drop. "}});
    u.check(!good.isError && good.structured == QJsonObject{{"offer_id", "offer-1"}, {"lesson", "made-2"}, {"state", "offered"}}
                && host.basedOn == QStringList{"evolve-predict", "mesh-target"} && host.note == "For your drop." && host.title == "Refine once",
            "a good one is offered, with the practice tutorial among those it is based on: " + good.summary);
    const auto wrong = run(attached, {{"lesson", lesson("own", "control:no.such")}});
    u.check(wrong.isError && wrong.summary.contains("1 to correct") && wrong.summary.contains("one: "), "one with a problem is not: " + wrong.summary);
    const QStringList refused{
        run(attached, {{"lesson", lesson(QJsonValue::Undefined)}}).summary,
        run(attached, {{"lesson", lesson("own")}, {"based_on", QJsonArray{"no-such"}}}).summary,
        run(attached, {{"lesson", lesson("own")}, {"note", QString(AgentNote + 1, 'a')}}).summary,
        run(attached, {{"lesson", lesson(QJsonObject{{"model", "a.fe"}})}, {"files", QJsonObject{{"a.fe", "read\nsystem \"x\"\n"}}}}).summary};
    u.check(refused[0].startsWith("Say what it works on") && refused[1].startsWith("based_on") && refused[2].startsWith("note")
                && refused[3].contains("system"), "no practice, an unknown source, a long note, a file that runs a program: " + refused.join(" | "));
    host.busy = "busy";
    u.check(run(attached, {{"lesson", lesson("own")}}).summary == "busy" && host.offers == 1, "the window's reason is passed on");
}
