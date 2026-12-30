#pragma once
// D-297 Task 6: the index of tutorials behind Learn. An entry's details come
// from its lesson file; topics.json holds the topics, the page order of the
// groups and the text of each skill. Pure logic: no widget, no engine.
#include "tutorial/lesson.h"

#include <QHash>
#include <QSet>

namespace Learn {

enum class Origin { Bundled, Library, Agent };

struct Entry {
    QString id, path, title, summary, category, group, icon, level;
    QString objective;   // the author's own "You will"
    QString workspace;   // the first one a step names, or its target belongs to
    int minutes = 0, steps = 0;
    QString contentVersion;   // with stepIds, decides whether a saved run can be resumed
    QStringList stepIds, stepTitles;
    QStringList skills, tools, problems, prerequisites, runsOn;
    bool onDesign = false;   // `own` in runsOn is the open design, not the open model
    QList<Tutorial::OfferOn> offerOn;
    Origin origin = Origin::Bundled;
};

struct Topic {
    QString id, title, summary;
    QStringList lessons;   // in learning order; only lessons the index holds
};

class Index {
public:
    // Loads every lesson path. One that does not load is left out. `problems`
    // gets a line for each fault: a lesson's diagnostics, duplicate ids,
    // unknown prerequisites, skills and help catalog ids, prerequisite cycles,
    // and topics naming a lesson that is missing. Entries are ordered by their
    // first place in a topic, then by level, then as given.
    static Index build(const QStringList &lessonPaths, const QString &topicsPath, const Tutorial::FileReader &reader,
                       QStringList *problems);

    const QList<Entry> &entries() const { return entries_; }
    const QList<Topic> &topics() const { return topics_; }
    const Entry *find(const QString &id) const;
    // This index with more entries at the end, such as the user's own tutorials.
    Index with(const QList<Entry> &more) const;
    // The category's groups that have an entry, in page order.
    QStringList groups(const QString &category) const;
    // All groups topics.json has for the category, also those without an entry.
    QStringList allGroups(const QString &category) const { return groupOrder_.value(category); }
    // The ids of the skills topics.json has, by their text.
    QStringList skillIds() const;
    QString skillText(const QString &skill) const { return skills_.value(skill); }
    // Groups of phrases that mean the same to search (topics.json "synonyms").
    const QList<QStringList> &synonyms() const { return synonyms_; }
    // The entries whose `tools` name this help catalog id.
    QList<const Entry *> teaching(const QString &catalogId) const;
    // The next tutorial to suggest after `id` (empty for no tutorial yet): the
    // next one in its topic, then one it prepares for, then the first open one.
    // Only an unfinished one whose prerequisites are finished; null when none.
    const Entry *after(const QString &id, const QSet<QString> &finished) const;

private:
    QList<Entry> entries_;
    QList<Topic> topics_;
    QHash<QString, int> byId_;
    QHash<QString, QStringList> groupOrder_;   // category to its groups
    QHash<QString, QString> skills_;
    QList<QStringList> synonyms_;
};

// The first entry, in index order, that is offered on `text` from `source`,
// one of Tutorial::offerSources(). Null when none is. For the GUI thread.
const Entry *fixFor(const Index &index, const QString &source, const QString &text);

// Every lesson under :/tutorials, built at first use. Problems are logged.
const Index &bundled();
bool bundledBuilt();   // whether that use has come

// The main window's action that opens a bundled tutorial, "tutorialOpen." and
// its file's name, or its folder's when it has one of its own. For the course
// and Problem 5 this differs from the id.
QString openActionName(const Entry &entry);

// The user's own tutorials, <folder>/<id>/lesson.json, by title. Read from disk
// on each call. One that does not load, or has the id of a bundled or earlier
// one, is left out: `problems` says why, or the log does, once for each fault.
QList<Entry> libraryEntries(const QString &folder, const Index &bundled, QStringList *problems = nullptr);

} // namespace Learn
