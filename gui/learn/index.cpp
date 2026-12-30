// D-297 Task 6: the tutorial index (see index.h).
#include "learn/index.h"

#include "help/controlhelp.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <algorithm>
#include <functional>
#include <optional>

namespace Learn {

namespace {

QString firstWorkspace(const Tutorial::Lesson &lesson)
{
    for (const auto &s : lesson.steps) {
        if (!s.workspace.isEmpty()) return s.workspace;
        if (const auto *t = Tutorial::findTarget(s.target); t && !t->workspace.isEmpty()) return t->workspace;
        QString workspace;
        if (Tutorial::parameterisedTarget(s.target, &workspace) && !workspace.isEmpty()) return workspace;
        if (s.exercise.present()) return "Editor";
    }
    return {};
}

Entry entryOf(const Tutorial::Lesson &l)
{
    Entry e;
    e.id = l.id;
    e.path = l.path;
    e.title = l.title;
    e.summary = l.summary;
    e.category = l.category;
    e.group = l.group;
    e.icon = l.icon;
    e.level = l.level;
    e.workspace = firstWorkspace(l);
    e.objective = l.objective;
    e.minutes = l.minutes;
    e.steps = int(l.steps.size());
    e.contentVersion = l.contentVersion;
    for (const auto &s : l.steps) {
        e.stepIds << s.instanceId;
        e.stepTitles << s.title;
    }
    e.skills = l.skills;
    e.tools = l.tools;
    e.problems = l.problems;
    e.prerequisites = l.prerequisites;
    e.runsOn = l.runsOn;
    e.onDesign = l.onDesign();
    e.offerOn = l.offerOn;
    return e;
}

// The lesson's entry, or nothing and a line for each fault.
std::optional<Entry> readEntry(const QString &path, const Tutorial::FileReader &reader, const QSet<QString> &taken,
                               const std::function<void(const QString &)> &problem)
{
    QList<Tutorial::Diagnostic> diagnostics;
    const auto lesson = Tutorial::load(path, &diagnostics, reader);
    for (const auto &d : diagnostics) problem(d.text());
    if (!lesson.valid() || !diagnostics.isEmpty()) {
        if (diagnostics.isEmpty()) problem(path + ": does not load");
        return {};
    }
    if (taken.contains(lesson.id)) {
        problem(QString("%1: duplicate lesson id \"%2\"").arg(path, lesson.id));
        return {};
    }
    return entryOf(lesson);
}

QStringList strings(const QJsonValue &v)
{
    QStringList list;
    for (const auto item : v.toArray()) list << item.toString();
    return list;
}

} // namespace

Index Index::build(const QStringList &lessonPaths, const QString &topicsPath, const Tutorial::FileReader &reader,
                   QStringList *problems)
{
    Index index;
    auto problem = [&](const QString &text) { if (problems) *problems << text; };

    QList<Entry> loaded;
    QSet<QString> ids;
    for (const auto &path : lessonPaths) {
        if (const auto e = readEntry(path, reader, ids, problem)) {
            ids.insert(e->id);
            loaded << *e;
        }
    }

    QByteArray bytes;
    QJsonParseError parse{};
    QJsonObject root;
    if (!reader(topicsPath, &bytes)) problem("cannot read " + topicsPath);
    else {
        const auto doc = QJsonDocument::fromJson(bytes, &parse);
        if (doc.isObject()) root = doc.object();
        else problem(QString("%1: not a JSON object (byte %2: %3)").arg(topicsPath).arg(parse.offset).arg(parse.errorString()));
    }
    const auto groups = root.value("groups").toObject();
    for (auto it = groups.begin(); it != groups.end(); ++it) index.groupOrder_.insert(it.key(), strings(it.value()));
    const auto skills = root.value("skills").toObject();
    for (auto it = skills.begin(); it != skills.end(); ++it) index.skills_.insert(it.key(), it.value().toString());

    for (const auto group : root.value("synonyms").toArray()) index.synonyms_ << strings(group);

    QHash<QString, int> rank;   // a lesson's first place in the topics
    QSet<QString> topicIds;
    for (const auto item : root.value("topics").toArray()) {
        const auto o = item.toObject();
        Topic t{o.value("id").toString(), o.value("title").toString(), o.value("summary").toString(), {}};
        if (topicIds.contains(t.id)) problem(QString("duplicate topic id \"%1\"").arg(t.id));
        topicIds.insert(t.id);
        for (const auto &id : strings(o.value("lessons"))) {
            if (!ids.contains(id)) {
                problem(QString("topic %1: missing lesson \"%2\"").arg(t.id, id));
                continue;
            }
            t.lessons << id;
            if (!rank.contains(id)) rank.insert(id, int(rank.size()));
        }
        // "planned" lessons are not written yet. One that is would stay hidden.
        for (const auto &id : strings(o.value("planned")))
            if (ids.contains(id)) problem(QString("topic %1: \"%2\" exists; move it from planned to lessons").arg(t.id, id));
        index.topics_ << t;
    }

    std::stable_sort(loaded.begin(), loaded.end(), [&](const Entry &a, const Entry &b) {
        const int last = int(rank.size()), ra = rank.value(a.id, last), rb = rank.value(b.id, last);
        if (ra != rb) return ra < rb;
        return Tutorial::levelNames().indexOf(a.level) < Tutorial::levelNames().indexOf(b.level);
    });
    index.entries_ = loaded;
    for (int i = 0; i < loaded.size(); ++i) index.byId_.insert(loaded[i].id, i);

    for (const auto &e : std::as_const(index.entries_)) {
        for (const auto &id : e.prerequisites)
            if (!ids.contains(id)) problem(QString("%1: unknown prerequisite \"%2\"").arg(e.id, id));
        for (const auto &s : e.skills)
            if (index.skillText(s).isEmpty()) problem(QString("%1: unknown skill \"%2\"").arg(e.id, s));
        for (const auto &t : e.tools)
            if (!Help::find(t)) problem(QString("%1: unknown help catalog id \"%2\"").arg(e.id, t));
    }

    // Each prerequisite cycle once, as the path that closes it.
    QSet<QString> visited;
    QStringList path;
    std::function<void(const QString &)> visit = [&](const QString &id) {
        if (const int at = int(path.indexOf(id)); at >= 0) {
            problem("prerequisite cycle: " + (path.mid(at) << id).join(" > "));
            return;
        }
        const Entry *e = index.find(id);
        if (!e || visited.contains(id)) return;
        visited.insert(id);
        path << id;
        for (const auto &p : e->prerequisites) visit(p);
        path.removeLast();
    };
    for (const auto &e : std::as_const(index.entries_)) visit(e.id);
    return index;
}

const Entry *Index::find(const QString &id) const
{
    const auto it = byId_.constFind(id);
    return it == byId_.constEnd() ? nullptr : &entries_.at(*it);
}

QStringList Index::groups(const QString &category) const
{
    QStringList used;
    for (const auto &e : entries_)
        if (e.category == category && !e.group.isEmpty() && !used.contains(e.group)) used << e.group;
    QStringList list;
    for (const auto &g : groupOrder_.value(category))
        if (used.removeOne(g)) list << g;
    return list << used;   // a group topics.json does not name comes last
}

QStringList Index::skillIds() const
{
    QStringList ids = skills_.keys();
    std::sort(ids.begin(), ids.end(), [this](const QString &a, const QString &b) { return skills_.value(a) < skills_.value(b); });
    return ids;
}

QList<const Entry *> Index::teaching(const QString &catalogId) const
{
    QList<const Entry *> list;
    for (const auto &e : entries_)
        if (e.tools.contains(catalogId)) list << &e;
    return list;
}

const Entry *Index::after(const QString &id, const QSet<QString> &finished) const
{
    auto ready = [&](const QString &candidate) -> const Entry * {
        const Entry *e = find(candidate);
        if (!e || candidate == id || finished.contains(candidate)) return nullptr;
        for (const auto &p : e->prerequisites)
            if (p != id && !finished.contains(p) && find(p)) return nullptr;
        return e;
    };
    for (const auto &t : topics_)
        if (const int at = int(t.lessons.indexOf(id)); at >= 0)
            for (int i = at + 1; i < t.lessons.size(); ++i)
                if (const Entry *e = ready(t.lessons[i])) return e;
    for (const auto &e : entries_)
        if (e.prerequisites.contains(id))
            if (const Entry *r = ready(e.id)) return r;
    for (const auto &t : topics_)
        for (const auto &lesson : t.lessons)
            if (const Entry *e = ready(lesson)) return e;
    for (const auto &e : entries_)   // a fix guide is for a fault, not a next lesson
        if (e.category == "tool" || e.category == "problem")
            if (const Entry *r = ready(e.id)) return r;
    return nullptr;
}

Index Index::with(const QList<Entry> &more) const
{
    Index all = *this;
    for (const auto &e : more) {
        if (all.byId_.contains(e.id)) continue;
        all.byId_.insert(e.id, int(all.entries_.size()));
        all.entries_ << e;
    }
    return all;
}

const Entry *fixFor(const Index &index, const QString &source, const QString &text)
{
    static QHash<QString, QRegularExpression> compiled;   // the Editor asks for each problem on each check
    for (const auto &e : index.entries())
        for (const auto &offer : e.offerOn) {
            if (offer.source != source) continue;
            auto re = compiled.constFind(offer.match);
            if (re == compiled.constEnd()) re = compiled.insert(offer.match, QRegularExpression(offer.match));
            if (re->match(text).hasMatch()) return &e;
        }
    return nullptr;
}

static bool built_ = false;
bool bundledBuilt() { return built_; }

const Index &bundled()
{
    static const Index index = [] {
        const auto reader = Tutorial::fileSystemReader();
        QStringList lessons;
        QDirIterator files(":/tutorials", {"*.json"}, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            const QString path = files.next();
            QByteArray bytes;   // module files, topics.json and the schema are not lessons
            if (reader(path, &bytes)
                && QJsonDocument::fromJson(bytes).object().value("kind").toString() == "evolver-tutorial")
                lessons << path;
        }
        lessons.sort();
        QStringList problems;
        auto built = Index::build(lessons, ":/tutorials/topics.json", reader, &problems);
        for (const auto &p : problems) qWarning("Learn: %s", qUtf8Printable(p));
        built_ = true;
        return built;
    }();
    return index;
}

QString openActionName(const Entry &entry)
{
    const QFileInfo file(entry.path);
    const QString folder = file.path().section('/', -1);
    return "tutorialOpen." + (folder == "tutorials" ? file.completeBaseName() : folder);
}

QList<Entry> libraryEntries(const QString &folder, const Index &bundled, QStringList *problems)
{
    static QSet<QString> logged;
    auto problem = [&](const QString &text) {
        if (problems) *problems << text;
        else if (!logged.contains(text)) {
            logged.insert(text);
            qWarning("Learn: %s", qUtf8Printable(text));
        }
    };
    QList<Entry> list;
    if (folder.isEmpty()) return list;
    QSet<QString> ids;
    for (const auto &e : bundled.entries()) ids.insert(e.id);
    const auto reader = Tutorial::fileSystemReader();
    for (const auto &dir : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString path = dir.absoluteFilePath() + "/lesson.json";
        if (!QFile::exists(path)) continue;
        if (auto e = readEntry(path, reader, ids, problem)) {
            ids.insert(e->id);
            e->origin = Origin::Library;
            list << *e;
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const Entry &a, const Entry &b) { return a.title.localeAwareCompare(b.title) < 0; });
    return list;
}

} // namespace Learn
