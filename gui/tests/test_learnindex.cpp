// D-297 Task 6: the tutorial index behind Learn.
#include "unit.h"
#include "learn/index.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

namespace {

struct Files {
    QHash<QString, QByteArray> map;
    QStringList lessons;
    void lesson(const QString &id, const QJsonObject &fields = {}, const QString &path = {})
    {
        QJsonObject o{{"format_version", 3}, {"kind", "evolver-tutorial"}, {"id", id}, {"title", "Title " + id},
                      {"summary", "S"}, {"objective", "O"}, {"category", "tool"}, {"modules", QJsonArray{"a", "b"}}};
        const QJsonObject read{{"kind", "read"}, {"title", "T"}, {"text", "X"}};
        auto second = read;
        second.insert("workspace", "Design");
        o.insert("library", QJsonObject{{"a", read}, {"b", second}});
        for (auto it = fields.begin(); it != fields.end(); ++it) o.insert(it.key(), it.value());
        const QString p = path.isEmpty() ? "/l/" + id + ".json" : path;
        map[p] = QJsonDocument(o).toJson();
        lessons << p;
    }
    void topics(const QJsonArray &list)
    {
        map["/l/topics.json"] = QJsonDocument(QJsonObject{
            {"groups", QJsonObject{{"tool", QJsonArray{"Second", "First", "Unused"}}}},
            {"skills", QJsonObject{{"run", "You can run."}}}, {"topics", list}}).toJson();
    }
    Learn::Index build(QStringList *problems = nullptr) const
    {
        return Learn::Index::build(lessons, "/l/topics.json", [this](const QString &path, QByteArray *bytes) {
            if (!map.contains(path)) return false;
            *bytes = map.value(path);
            return true;
        }, problems);
    }
};

QJsonObject topic(const QString &id, const QJsonArray &lessons, const QJsonArray &planned = {})
{
    return {{"id", id}, {"title", "Topic " + id}, {"summary", "About " + id}, {"lessons", lessons}, {"planned", planned}};
}
QJsonObject needs(const QJsonArray &ids) { return {{"prerequisites", ids}}; }
QString idOf(const Learn::Entry *e) { return e ? e->id : QString("none"); }

} // namespace

UNIT_SUITE(learnIndex)
{
    {   // Every bundled lesson loads with no problem reported.
        QStringList paths;
        for (const auto &e : Learn::bundled().entries()) paths << e.path;
        QStringList problems;
        const auto index = Learn::Index::build(paths, ":/tutorials/topics.json", Tutorial::fileSystemReader(), &problems);
        for (const auto &p : problems) u.check(false, "bundled: " + p);
        const QStringList expected = {"evolve-first-run", "evolve-predict", "evolve-transfer", "design-tour",
                                      "tube-first-step", "editor-first-datafile", "editor-repair",
                                      "p5-elliptic-end-drop", "aae518-project5-course", "mesh-target", "spin", "export-solid",
                                      "limit", "study-family", "sequences", "tank-form", "cavity", "fix-gen", "fix-wall", "converge", "refine",
                                      "stability", "hessian-step", "eigenmodes", "fix-up", "fix-vol", "fix-spike", "fix-hess", "fix-refine", "fix-load", "sessile", "catenoid", "bridge", "pendant", "tank", "undo-check", "select", "view", "export", "settings", "console", "hessian-opts", "topology", "sketch", "solid", "params", "fluid", "loads", "cad", "sweep", "results", "regime", "editor-nav", "constraints", "quantities", "inclined", "layers", "solder", "channel", "corner", "bubble", "vanes", "double", "foam", "spinning", "agent", "research"};
        const QStringList onOwn = {"fix-gen", "fix-wall", "converge", "refine", "fix-up", "fix-vol", "fix-spike", "fix-hess", "fix-refine", "undo-check", "select", "view"};
        for (const auto &id : expected) {
            const auto *e = index.find(id);
            u.check(e && !e->category.isEmpty() && !e->group.isEmpty() && !e->icon.isEmpty() && !e->level.isEmpty()
                        && !e->workspace.isEmpty() && e->minutes > 0 && e->steps > 0 && !e->skills.isEmpty()
                        && !e->tools.isEmpty() && e->runsOn == (onOwn.contains(id) ? QStringList{"practice", "own"} : QStringList{"practice"}),
                    "a bundled lesson has its details: " + id);
            if (!e) continue;
            u.check((e->category != "problem" && QFile::exists(":/icons/lucide/" + e->icon + ".svg"))
                        || (e->icon.startsWith("ev-") && QFile::exists(":/icons/evolver/" + e->icon + ".svg")),
                    id + " has an icon that exists, and a problem has a drawing: " + e->icon);
            for (const auto &p : e->problems)
                u.check(index.find(p), id + " prepares for a tutorial that exists: " + p);
        }
        u.check(problems.isEmpty() && index.topics().size() == 8, "the bundled index has eight topics and no problem");
        u.check(index.find("design-tour") && index.find("design-tour")->workspace == "Design"
                    && index.find("editor-first-datafile")->workspace == "Editor"
                    && index.find("editor-repair")->workspace == "Editor"
                    && index.find("evolve-first-run")->workspace == "Evolve",
                "the workspace is the first one the steps use");
        u.check(index.groups("tool") == QStringList({"Run and solve", "Hessian and stability", "Mesh and elements", "View and export", "Commands and settings", "Build geometry", "Set up physics", "Solve and study", "Datafiles", "Physics by hand", "Agent and research"}),
                "bundled groups are in page order: " + index.groups("tool").join(", "));
        u.check(index.groups("fix") == QStringList({"Evolve", "Editor", "Design"}), "the fix guides are grouped by workspace");
        // The texts Design shows today: a reworded check loses its guide here.
        for (const auto &[text, id] : {std::pair{"Too big for a drop here.", "fix-gen"}, {"Starting shape is outside the wall", "fix-gen"},
                                       {"Choose the wall this fluid sits in", "fix-gen"}, {"Only one starting shape can solve at a time", "fix-gen"},
                                       {"Contact line would cross from face to face.", "fix-gen"}, {"Profile too concave for a level-set wall.", "fix-gen"},
                                       {"A face can be a wall, constraint, pinned edge or boundary curve.", "fix-gen"},
                                       {"liquid Drop has no support under gravity", "fix-gen"}, {"The surface can pass through this wall.", "fix-wall"},
                                       {"Mesh too coarse for this channel.", "fix-wall"},
                                       {"Contact edges can cut across the curved wall; turn on the gap energy.", "fix-wall"},
                                       {"Contact edges can cut across the curved tank wall; turn on CONVEX gap energy in Properties.", "fix-wall"},
                                       {"Liquid can run out of the open end.", ""}}) {
            const auto *found = Learn::fixFor(index, "design-check", text);
            u.check((found ? found->id : QString()) == id, QString("the guide for \"%1\" is \"%2\"").arg(text, id));
        }
        // The engine's own texts (fixvol.c, calcforc.c, method1.c).
        for (const auto &[text, id] : {std::pair{"Degrees of freedom, 0, is less than number of constraints, 1\nPerhaps constraint is not applied to any elements?", "fix-vol"},
                                       {"Constraint adjustment matrix singular. \nMore constraints than degrees of freedom?\nConstraints with no elements?", "fix-vol"},
                                       {"Zero area around vertex 12.", "fix-spike"},
                                       {"Edge 7 has zero length, so its spring force has no direction.", "fix-spike"},
                                       {"Pressures invalid. Do regular iteration before Hessian to set pressures.", "fix-hess"}, {"syntax error", ""}}) {
            const auto *found = Learn::fixFor(index, "engine-error", text);
            u.check((found ? found->id : QString()) == id, QString("the guide for \"%1\" is \"%2\"").arg(text, id));
        }
        // Warnings (iterate.c 1865 and 1055).
        for (const auto &[text, id] : {std::pair{"Motion would have increased energy. Restoring coordinates.", "fix-up"},
                                       {"Volume or quantity constraints don't converge in 10 projections.\nTotal difference 12 times tolerance", "fix-vol"},
                                       {"Max normal change: 2.  Restoring coordinates.", ""}}) {
            const auto *found = Learn::fixFor(index, "engine-warning", text);
            u.check((found ? found->id : QString()) == id, QString("the guide for the warning \"%1\" is \"%2\"").arg(text, id));
            u.check(!Learn::fixFor(index, "engine-error", text), "a warning's text is not an error's");
        }
        // A failed load, and the rows of Problems (lexinit.c, skeleton.c, problemsmodel.cpp, felint.cpp).
        for (const auto &[source, text, id] : {std::tuple{"load-error", "Edge 11: vertex 70 is not defined.", "fix-load"}, {"load-error", "Unexpected token: 1.O", "fix-load"},
                                               {"load-error", "Cannot open file cube.fe", ""},
                                               {"editor-problem", "Preview engine rejected the file at line 12 (engine message shown verbatim in Engine output).", "fix-load"},
                                               {"editor-problem", "Preview engine error: Unexpected token: 1.O", "fix-load"},
                                               {"editor-problem", "Vertex 8 coordinate 2 '1.O' does not parse: Unexpected 'O' after a complete expression", "fix-load"},
                                               {"editor-problem", "Preview engine warning: Unexpected token: volme", ""},
                                               {"editor-problem", "Edge 11 uses vertex 70, which is not defined in this file.", "fix-load"}}) {
            const auto *found = Learn::fixFor(index, source, text);
            u.check((found ? found->id : QString()) == id, QString("the guide for \"%1\" from %2 is \"%3\"").arg(text, source, id));
        }
        u.check(idOf(index.after({}, {})) == "evolve-first-run", "a new learner starts with the first run");
        u.check(idOf(index.after("tube-first-step", {"design-tour", "tube-first-step"})) == "sessile",
                "the tube tutorial leads to the drop on a plate");
    }
    // A bundled lesson that failed to load would be missing above, so count the files too.
    int files = 0;
    for (const char *path : {":/tutorials/evolve-first-run.json", ":/tutorials/evolve-predict.json", ":/tutorials/evolve-transfer.json",
                             ":/tutorials/design-tour.json", ":/tutorials/tube-first-step.json", ":/tutorials/editor-first-datafile.json",
                             ":/tutorials/editor-repair.json", ":/tutorials/p5-elliptic/lesson.json", ":/tutorials/tank-form/lesson.json", ":/tutorials/cavity/lesson.json",
                             ":/tutorials/converge/lesson.json", ":/tutorials/refine/lesson.json", ":/tutorials/stability/lesson.json", ":/tutorials/hessian-step/lesson.json", ":/tutorials/eigenmodes/lesson.json", ":/tutorials/fix-up/lesson.json", ":/tutorials/fix-vol/lesson.json", ":/tutorials/fix-spike/lesson.json", ":/tutorials/fix-hess/lesson.json", ":/tutorials/fix-refine/lesson.json", ":/tutorials/fix-load/lesson.json", ":/tutorials/sessile/lesson.json", ":/tutorials/catenoid/lesson.json", ":/tutorials/bridge/lesson.json", ":/tutorials/pendant/lesson.json", ":/tutorials/tank/lesson.json", ":/tutorials/undo-check.json", ":/tutorials/select.json", ":/tutorials/view.json", ":/tutorials/export.json", ":/tutorials/settings.json", ":/tutorials/console.json", ":/tutorials/hessian-opts.json", ":/tutorials/topology.json",
                             ":/tutorials/sketch.json", ":/tutorials/solid.json", ":/tutorials/params.json",
                             ":/tutorials/fluid.json", ":/tutorials/loads.json", ":/tutorials/cad.json", ":/tutorials/sweep.json", ":/tutorials/results.json", ":/tutorials/regime.json", ":/tutorials/editor-nav.json", ":/tutorials/constraints.json", ":/tutorials/quantities.json", ":/tutorials/inclined/lesson.json", ":/tutorials/layers/lesson.json", ":/tutorials/solder/lesson.json", ":/tutorials/channel/lesson.json", ":/tutorials/corner/lesson.json", ":/tutorials/bubble/lesson.json", ":/tutorials/vanes/lesson.json", ":/tutorials/double/lesson.json", ":/tutorials/foam/lesson.json", ":/tutorials/spinning/lesson.json", ":/tutorials/agent.json", ":/tutorials/research/lesson.json", ":/tutorials/fix-gen/lesson.json", ":/tutorials/fix-wall/lesson.json",
                             ":/tutorials/mesh-target/lesson.json", ":/tutorials/spin/lesson.json", ":/tutorials/export-solid/lesson.json",
                             ":/tutorials/limit/lesson.json", ":/tutorials/study-family/lesson.json", ":/tutorials/sequences/lesson.json",
                             ":/tutorials/aae518-project5/project5-lesson.json"}) {
        QList<Tutorial::Diagnostic> d;
        files += Tutorial::load(path, &d).valid() && d.isEmpty();
        for (const auto &x : d) u.check(false, x.text());
    }
    u.check(files == 67 && Learn::bundled().entries().size() == files, "the index holds every bundled lesson");
    {   // The catalogue of the Learn plan: each tutorial with its level, and no other.
        const QList<QPair<QString, QStringList>> levels = {
            {"basic", {"evolve-first-run", "evolve-predict", "evolve-transfer", "undo-check", "select", "view", "export", "settings", "design-tour", "sketch", "tank-form", "fluid", "tube-first-step", "export-solid", "editor-first-datafile", "editor-nav", "agent", "sessile", "catenoid", "fix-up", "fix-vol", "fix-spike", "fix-hess", "fix-refine", "fix-load", "fix-gen", "fix-wall"}},
            {"intermediate", {"converge", "stability", "hessian-step", "refine", "console", "solid", "cad", "cavity", "params", "loads", "spin", "mesh-target", "sweep", "results", "sequences", "editor-repair", "pendant", "inclined", "bridge", "solder", "p5-elliptic-end-drop", "channel", "tank", "bubble", "double", "layers"}},
            {"advanced", {"eigenmodes", "hessian-opts", "topology", "limit", "study-family", "regime", "constraints", "quantities", "research", "spinning", "aae518-project5-course", "corner", "vanes", "foam"}}};
        int listed = 0;
        for (const auto &[level, ids] : levels)
            for (const auto &id : ids) {
                const auto *e = Learn::bundled().find(id);
                listed += e != nullptr;
                u.check(e && e->level == level, id + " is " + level);
            }
        u.check(listed == Learn::bundled().entries().size(), "the catalogue lists every bundled tutorial");
        QFile file(":/tutorials/topics.json");
        u.check(file.open(QIODevice::ReadOnly) && !file.readAll().contains("\"planned\""), "no topic waits for a tutorial");
        u.check(Learn::bundled().topics().size() == 8, "eight topics");
    }

    {   // The library folder: by title, and only what loads under an id of its own.
        QTemporaryDir folder;
        Files own;
        own.lesson("zebra", {{"title", "Alpha"}});
        own.lesson("alpha", {{"title", "Zulu"}});
        own.lesson("again", {{"id", "alpha"}});
        own.lesson("evolve-first-run");
        own.lesson("broken", {{"modules", QJsonArray{"missing"}}});
        auto put = [&](const QString &id, const QByteArray &bytes) {
            QDir(folder.path()).mkpath(id);
            QFile file(folder.filePath(id + "/lesson.json"));
            u.check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "wrote " + id);
        };
        QStringList faults;
        u.check(Learn::libraryEntries(folder.path(), Learn::bundled(), &faults).isEmpty()
                    && Learn::libraryEntries(folder.filePath("none"), Learn::bundled(), &faults).isEmpty() && faults.isEmpty(),
                "an empty or missing library folder has no tutorial and no fault");
        for (auto it = own.map.cbegin(); it != own.map.cend(); ++it) put(QFileInfo(it.key()).completeBaseName(), it.value());
        QDir(folder.path()).mkpath("no-lesson");
        const auto mine = Learn::libraryEntries(folder.path(), Learn::bundled(), &faults);
        // Folder "again" comes before "alpha", so it keeps the id they share.
        u.check(mine.size() == 2 && mine[0].title == "Alpha" && mine[1].title == "Title again", "two library tutorials load, by title");
        u.check(mine.size() == 2 && mine[0].origin == Learn::Origin::Library && mine[0].path == folder.filePath("zebra/lesson.json")
                    && mine[1].origin == Learn::Origin::Library, "they are of origin Library");
        u.check(faults.filter("duplicate lesson id").size() == 2 && !faults.filter("missing").isEmpty(),
                "a duplicate, a bundled id and a broken file are left out with a reason: " + faults.join("; "));
    }

    Files f;
    f.lesson("c", {{"group", "First"}, {"level", "advanced"}});
    f.lesson("b", {{"group", "Other"}, {"level", "basic"}, {"prerequisites", QJsonArray{"a"}}});
    f.lesson("a", {{"group", "Second"}, {"skills", QJsonArray{"run"}}, {"tools", QJsonArray{"evolve.run"}},
                   {"minutes", 5}, {"runs_on", QJsonArray{"practice", "own"}}});
    f.lesson("d", needs({"b"}));
    f.lesson("fix", {{"category", "fix"}, {"offer_on", QJsonArray{QJsonObject{{"source", "load-error"}, {"match", "bad"}}}}});
    f.topics({topic("one", {"a", "d"}, {"later"}), topic("two", {}, {"later"})});
    QStringList problems;
    const auto index = f.build(&problems);
    u.check(problems.isEmpty(), "a sound set has no problem: " + problems.join("; "));
    QStringList order;
    for (const auto &e : index.entries()) order << e.id;
    u.check(order == QStringList({"a", "d", "fix", "b", "c"}), "topic order, then level, then as given: " + order.join(", "));
    const auto *a = index.find("a");
    u.check(a && a->title == "Title a" && a->path == "/l/a.json" && a->workspace == "Design" && a->steps == 2 && a->minutes == 5
                && a->runsOn.size() == 2 && a->origin == Learn::Origin::Bundled,
            "an entry carries its lesson's details");
    u.check(index.find("fix") && index.find("fix")->offerOn.size() == 1 && !index.find("later"), "a fix guide keeps its offers");
    u.check(index.topics().size() == 2 && index.topics()[0].lessons == QStringList({"a", "d"}) && index.topics()[1].lessons.isEmpty(),
            "planned lessons are skipped");
    u.check(index.groups("tool") == QStringList({"Second", "First", "Other"}), "groups in page order, unnamed ones last");
    u.check(index.skillText("run") == "You can run." && index.skillText("none").isEmpty(), "skill texts");
    u.check(index.teaching("evolve.run").size() == 1 && index.teaching("evolve.run")[0] == a && index.teaching("evolve.step").isEmpty(),
            "teaching finds a control's tutorials");

    u.check(idOf(index.after({}, {})) == "a", "the first open tutorial comes first");
    u.check(idOf(index.after("a", {"a"})) == "b", "one whose prerequisite is open is passed over");
    u.check(idOf(index.after("a", {"a", "b"})) == "d", "the next in the topic");
    u.check(idOf(index.after("d", {"a", "b", "d"})) == "c", "then any other tutorial");
    u.check(idOf(index.after("c", {"a", "b", "c", "d"})) == "none", "a fix guide is never the next tutorial");

    // Each fault is reported, and a lesson that does not load is left out.
    Files g;
    g.lesson("x", needs({"y", "gone"}));
    g.lesson("y", needs({"x"}));
    g.lesson("self", needs({"self"}));
    g.lesson("x", {}, "/l/x2.json");
    g.lesson("odd", {{"skills", QJsonArray{"fly"}}, {"tools", QJsonArray{"no.such"}}});
    g.lesson("broken", {{"level", "hard"}});
    g.topics({topic("one", {"x", "missing"}, {"y"}), topic("one", {})});
    problems.clear();
    const auto bad = g.build(&problems);
    auto reported = [&](const QString &text) {
        int n = 0;
        for (const auto &p : problems) n += p.contains(text);
        u.check(n == 1, QString("reported once: %1 (%2)").arg(text).arg(n));
    };
    reported("x: unknown prerequisite \"gone\"");
    reported("prerequisite cycle: x > y > x");
    reported("prerequisite cycle: self > self");
    reported("/l/x2.json: duplicate lesson id \"x\"");
    reported("odd: unknown skill \"fly\"");
    reported("odd: unknown help catalog id \"no.such\"");
    reported("unknown value \"hard\"");
    reported("topic one: missing lesson \"missing\"");
    reported("topic one: \"y\" exists");
    reported("duplicate topic id \"one\"");
    u.check(problems.size() == 10, "and nothing else: " + problems.join("; "));
    u.check(!bad.find("broken") && bad.entries().size() == 4 && bad.topics()[0].lessons == QStringList{"x"},
            "a faulty lesson is left out");

    g.map.remove("/l/topics.json");
    problems.clear();
    g.build(&problems);
    u.check(problems.contains("cannot read /l/topics.json"), "a missing topics file is reported");
}
