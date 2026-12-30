// D-297 Task 38: the user's own tutorials on disk (see library.h).
#include "learn/library.h"

#include "atomicwrite.h"
#include "learn/package.h"
#include "testwritepolicy.h"

#include <QDir>
#include <QRegularExpression>

namespace Learn {

namespace {

// An id is also a folder name. "library" is this folder's own name beside the practice copies.
bool usableId(const QString &id)
{
    static const QRegularExpression pattern("\\A[A-Za-z0-9][A-Za-z0-9._-]*\\z");
    return pattern.match(id).hasMatch() && id.size() <= 80 && pathProblem(id).isEmpty() && id.compare("library", Qt::CaseInsensitive);
}

} // namespace

Library::Library(const QString &folder, const Index &bundled)
    : trash([](const QString &path) { return QFile::moveToTrash(path); }), folder_(QDir::cleanPath(folder)), bundled_(bundled)
{
}

QList<Entry> Library::list(QStringList *problems) const { return libraryEntries(folder_, bundled_, problems); }

QList<Library::Unfinished> Library::unfinished() const
{
    QList<Unfinished> list;
    for (const auto &dir : QDir(folder_).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString path = dir.absoluteFilePath() + "/lesson.json";
        Draft draft;
        QList<Tutorial::Diagnostic> problems;
        if (!QFile::exists(path)) continue;
        Tutorial::load(path, &problems);
        // One that the maker cannot open is not offered here; the log names it.
        if (problems.isEmpty() || !draft.fromLesson(path)) continue;
        Unfinished u;
        u.entry.id = dir.fileName();
        u.entry.path = path;
        u.entry.title = draft.lesson().value("title").toString();
        u.entry.origin = Origin::Library;
        u.reason = draft.stepCount() ? problems.first().message : QString("it has no steps yet");
        list << u;
    }
    std::stable_sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.entry.title.localeAwareCompare(b.entry.title) < 0; });
    return list;
}

bool Library::taken(const QString &id) const
{
    for (const auto &e : bundled_.entries())
        if (!e.id.compare(id, Qt::CaseInsensitive)) return true;
    if (QFileInfo::exists(folder_ + "/" + id)) return true;
    QStringList ignored;
    for (const auto &e : list(&ignored))   // a folder made by hand can have another name
        if (!e.id.compare(id, Qt::CaseInsensitive)) return true;
    return false;
}

QString Library::freeId(const QString &base) const
{
    QString id = base;
    for (int n = 2; !usableId(id) || taken(id); ++n) id = base + "-" + QString::number(n);
    return id;
}

QString Library::uniqueId(const QString &title) const
{
    static const QRegularExpression marks("\\p{M}+"), other("[^a-z0-9]+"), ends("^-+|-+$");
    QString id = title.normalized(QString::NormalizationForm_KD).remove(marks).toLower();
    id = id.replace(other, "-").remove(ends).left(60).remove(ends);
    return freeId(id.isEmpty() ? "tutorial" : id);
}

bool Library::save(const Draft &draft, QString *why) const
{
    const auto fail = [&](const QString &reason) {
        if (why) *why = reason;
        return false;
    };
    const QString id = draft.lesson().value("id").toString();
    if (!usableId(id)) return fail("\"" + id + "\" cannot be a tutorial's id");
    for (const auto &e : bundled_.entries())
        if (!e.id.compare(id, Qt::CaseInsensitive)) return fail("\"" + id + "\" is a tutorial of the program, which cannot be replaced");
    const QString home = folder_ + "/" + id;
    const auto files = usedFiles(draft);
    QList<AtomicWrite::Part> parts;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        if (const auto bad = pathProblem(it.key()); !bad.isEmpty()) return fail(it.key() + ": " + bad);
        parts.append({home + "/" + it.key(), *it});
    }
    parts.append({home + "/lesson.json", draft.toJson()});
    QString reason;
    for (const auto &part : parts)
        if (TestWritePolicy::writeRefused(part.path, &reason)) return fail(reason);
    const bool isNew = !QFileInfo::exists(home);
    bool ok = true;
    for (const auto &part : parts) {
        const QString in = QFileInfo(part.path).path();
        if (ok && !QDir().mkpath(in)) {
            ok = false;
            reason = in + ": could not be made";
        }
    }
    if (ok && AtomicWrite::replaceTogether(parts, true, &reason)) return true;
    if (isNew) QDir(home).removeRecursively();   // nothing of the user's was there
    return fail(reason);
}

bool Library::add(Draft *draft, QString *why) const
{
    const QString given = draft->lesson().value("id").toString();
    const QString id = usableId(given) ? freeId(given.left(70)) : uniqueId(draft->lesson().value("title").toString());
    draft->setLessonField("id", id);
    if (!save(*draft, why)) {
        if (id != given) draft->undoStack()->undo();
        return false;
    }
    draft->undoStack()->clear();
    return true;
}

bool Library::remove(const QString &id, QString *why) const
{
    const auto fail = [&](const QString &reason) {
        if (why) *why = reason;
        return false;
    };
    QString home;
    QStringList ignored;
    for (const auto &e : list(&ignored))
        if (e.id == id) home = QFileInfo(e.path).path();
    if (home.isEmpty() && usableId(id)) home = folder_ + "/" + id;   // one that does not load
    if (home.isEmpty() || !QFileInfo::exists(home + "/lesson.json")) return fail("there is no tutorial \"" + id + "\" in the library");
    QString reason;
    if (TestWritePolicy::writeRefused(home, &reason)) return fail(reason);
    if (!trash(home)) return fail(QDir::toNativeSeparators(home) + " could not be moved to the recycle bin");
    return true;
}

} // namespace Learn
