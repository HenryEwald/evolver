#include "apply.h"
#include "../filehash.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStorageInfo>
#include <QThread>
#include <QUuid>
#include <algorithm>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <io.h>
#endif

namespace Update {
namespace {
constexpr int renameTries = 40, renamePauseMs = 250;   // a virus scanner holds a new file for seconds

QString area(const QString &install) { return QDir(install).filePath(".update"); }
QString work(const QString &install) { return area(install) + "/work"; }
QString previous(const QString &install) { return area(install) + "/previous"; }
QString trash(const QString &install) { return area(install) + "/trash"; }

bool fail(QString *error, const QString &text)
{
    if (error) *error = text;
    return false;
}

bool renameNow(const QString &from, const QString &to)
{
#ifdef Q_OS_WIN
    return MoveFileExW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(from).utf16()),
                       reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(to).utf16()), MOVEFILE_WRITE_THROUGH);
#else
    return QFile::rename(from, to);
#endif
}
bool rename(const QString &from, const QString &to, int tries = renameTries)
{
    QDir().mkpath(QFileInfo(to).absolutePath());
    for (int i = 0; i < tries; ++i) {
        if (i) QThread::msleep(renamePauseMs);
        if (renameNow(from, to)) return true;
        if (!QFileInfo::exists(from) || QFileInfo::exists(to)) return false;
    }
    return false;
}
// A running program's file cannot be deleted, but it can be renamed.
bool discard(const QString &install, const QString &path)
{
    if (!QFileInfo::exists(path)) return true;
    return rename(path, trash(install) + '/' + QUuid::createUuid().toString(QUuid::Id128));
}

bool copyFlushed(const QString &from, const QString &to)
{
    QDir().mkpath(QFileInfo(to).absolutePath());
    QFile::remove(to);
    QFile in(from), out(to);
    if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return false;
    while (!in.atEnd()) {
        const auto chunk = in.read(1 << 20);
        if (chunk.isEmpty() || out.write(chunk) != chunk.size()) return false;
    }
    if (!out.flush()) return false;
#ifdef Q_OS_WIN
    return FlushFileBuffers(reinterpret_cast<HANDLE>(_get_osfhandle(out.handle())));
#else
    return true;
#endif
}

bool writePlan(const QString &file, const Plan &plan, const QString &state)
{
    QJsonArray changes;
    for (const auto &c : plan.changes)
        changes.append(QJsonObject{{"path", c.path}, {"sha256", c.sha256}, {"existed", c.existed}, {"copy", c.copy}});
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(QJsonDocument(QJsonObject{{"state", state}, {"from", plan.from}, {"to", plan.to}, {"manifest", plan.manifest},
                                        {"restore", plan.restore}, {"changes", changes}}).toJson());
    return out.commit();
}
bool readPlan(const QString &file, Plan *plan, QString *state)
{
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly)) return false;
    const auto root = QJsonDocument::fromJson(in.readAll()).object();
    *state = root.value("state").toString();
    plan->from = root.value("from").toString();
    plan->to = root.value("to").toString();
    plan->manifest = root.value("manifest").toString();
    plan->restore = root.value("restore").toBool();
    for (const auto &value : root.value("changes").toArray()) {
        const auto o = value.toObject();
        Change c{o.value("path").toString(), o.value("sha256").toString(), {}, o.value("existed").toBool(), o.value("copy").toString()};
        // The file could have been edited; it never names anything outside.
        if (!safePath(c.path) || (!c.copy.isEmpty() && !safePath(c.copy))) return false;
        plan->changes << c;
    }
    return !state->isEmpty();
}

bool editable(const QString &path)
{
    return path.startsWith("fe/", Qt::CaseInsensitive) || path.startsWith("doc/", Qt::CaseInsensitive);
}
QString copyName(const QString &install, const QString &path)
{
    const QFileInfo info(path);
    const auto folder = path.left(path.size() - info.fileName().size());
    const auto suffix = info.suffix().isEmpty() ? QString() : '.' + info.suffix();
    for (int i = 1;; ++i) {
        const auto name = folder + info.completeBaseName() + (i == 1 ? QString(" (your copy)") : QString(" (your copy %1)").arg(i)) + suffix;
        if (!QFileInfo::exists(QDir(install).filePath(name))) return name;
    }
}

// The program last, its manifest just before it: until then the old ones describe the folder.
int rank(const QString &path)
{
    if (path.compare("evolver-gui.exe", Qt::CaseInsensitive) == 0) return 2;
    return path == mainManifest || path == cadManifest;
}
void order(Plan &plan)
{
    std::stable_sort(plan.changes.begin(), plan.changes.end(), [](const Change &a, const Change &b) { return rank(a.path) < rank(b.path); });
}

void removeEmptyParents(const QString &install, const QString &path)
{
    for (auto folder = QFileInfo(path).path(); folder != "." && !folder.isEmpty(); folder = QFileInfo(folder).path())
        if (!QDir(install).rmdir(folder)) break;
}

// Derived from what is on the disk alone, so it can itself be cut off and repeated.
bool undo(const QString &install, const Plan &plan, QString *error)
{
    const QDir root(install), backup(work(install) + "/backup");
    bool whole = true;
    for (int i = plan.changes.size() - 1; i >= 0; --i) {
        const auto &c = plan.changes[i];
        const auto path = root.filePath(c.path), old = backup.filePath(c.path);
        if (!c.copy.isEmpty()) QFile::remove(root.filePath(c.copy));
        if (c.existed ? QFileInfo::exists(old) : QFileInfo::exists(path)) {
            if (!discard(install, path) || (c.existed && !rename(old, path))) {
                whole = fail(error, "Cannot put back " + QDir::toNativeSeparators(path) + ".");
                continue;
            }
        }
        if (!c.existed) removeEmptyParents(install, c.path);
    }
    return whole;
}

// Whole folders leave in one rename: half a folder must not look like an interrupted update.
void dropFolder(const QString &install, const QString &folder)
{
    if (!discard(install, folder)) QDir(folder).removeRecursively();
}

void promote(const QString &install, const Plan &plan)
{
    dropFolder(install, work(install) + "/new");
    dropFolder(install, previous(install));
    if (plan.restore) dropFolder(install, work(install));
    else rename(work(install), previous(install), 4);
}
} // namespace

bool updatable(const QString &install)
{
    const QDir dir(install);
    return !install.isEmpty() && QFileInfo(dir.filePath(mainManifest)).isFile() && QFileInfo(dir.filePath("evolver-gui.exe")).isFile() &&
           QFileInfo(dir.filePath("evolver-engine.exe")).isFile();
}

bool makePlan(const QString &install, const QString &stage, const QString &from, const QString &to, Plan *plan, QString *error)
{
    *plan = {};
    plan->from = from;
    plan->to = to;
    const QDir here(install), there(stage);
    for (const char *name : {mainManifest, cadManifest}) {
        const bool cad = name == cadManifest;
        // The CAD component follows only where it is installed.
        if (cad && (!QFileInfo::exists(here.filePath(name)) || !QFileInfo::exists(there.filePath(name)))) continue;
        QString why;
        auto old = readManifest(here.filePath(name), &why), next = readManifest(there.filePath(name), &why);
        if (old.isEmpty() || next.isEmpty()) return fail(error, why);
        QMap<QString, QString> oldLower;
        for (auto it = old.cbegin(); it != old.cend(); ++it) oldLower.insert(it.key().toLower(), it.value());
        const auto newHash = fileSha256(there.filePath(name));
        if (!cad) plan->manifest = newHash;
        next.insert(name, newHash);
        for (auto it = next.cbegin(); it != next.cend(); ++it) {
            const auto path = here.filePath(it.key());
            const QFileInfo target(path);
            if (target.isDir()) return fail(error, QDir::toNativeSeparators(path) + " is a folder.");
            Change c{it.key(), it.value(), there.filePath(it.key()), target.exists(), {}};
            if (c.existed) {
                const auto now = fileSha256(path);
                if (now.isEmpty()) return fail(error, "Cannot read " + QDir::toNativeSeparators(path) + ".");
                if (now == it.value()) continue;
                const auto shipped = oldLower.value(it.key().toLower());
                if (now != shipped && editable(it.key())) {
                    if (shipped == it.value()) continue;      // edited here, unchanged in the release
                    c.copy = copyName(install, it.key());
                }
            }
            plan->bytes += QFileInfo(c.source).size();
            plan->changes << c;
        }
        QSet<QString> kept;
        for (auto it = next.cbegin(); it != next.cend(); ++it) kept.insert(it.key().toLower());
        for (auto it = old.cbegin(); it != old.cend(); ++it)
            if (!kept.contains(it.key().toLower()) && fileSha256(here.filePath(it.key())) == it.value())
                plan->changes << Change{it.key(), {}, {}, true, {}};
    }
    order(*plan);
    return true;
}

Result apply(const QString &install, const Plan &plan, const PhaseProgress &progress, const Fault &fault)
{
    Result result;
    const auto tell = [&](Phase phase, double part) { if (progress) progress(phase, part); };
    const auto cut = [&](const QString &step) {
        if (!fault || fault(step)) return false;
        result.state = Result::Interrupted;
        return true;
    };
    const QDir root(install);
    const auto planFile = work(install) + "/plan.json";
    tell(Phase::Preparing, 0);
    if (unfinished(install) && recover(install, &result.error) == Recovery::Failed) { result.state = Result::Damaged; return result; }
    // The same release again: the kept previous version stays as it is.
    if (plan.changes.isEmpty()) { result.state = Result::Done; return result; }
    dropFolder(install, work(install));
    if (!QDir().mkpath(work(install) + "/new") || !QDir().mkpath(trash(install))) {
        result.error = "Cannot write to " + QDir::toNativeSeparators(install) + ".";
        return result;
    }
#ifdef Q_OS_WIN
    SetFileAttributesW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(area(install)).utf16()), FILE_ATTRIBUTE_HIDDEN);
#endif
    const auto stop = [&](const QString &why) {
        dropFolder(install, work(install));
        result.error = why;
        return result;
    };
    constexpr qint64 spare = 50ll * 1024 * 1024;
    const qint64 available = QStorageInfo(install).bytesAvailable();
    if (available >= 0 && available < plan.bytes + spare)
        return stop(QString("The disk needs %1 MB of free space.").arg((plan.bytes + spare) / (1024 * 1024)));
    if (!writePlan(planFile, plan, "preparing")) return stop("Cannot write to " + QDir::toNativeSeparators(install) + ".");

    const double count = std::max<qsizetype>(1, plan.changes.size());
    qint64 copied = 0;
    for (const auto &c : plan.changes) {
        if (c.sha256.isEmpty()) continue;
        if (cut("copy " + c.path)) return result;
        const auto fresh = work(install) + "/new/" + c.path;
        if (!copyFlushed(c.source, fresh)) return stop("Cannot copy " + c.path + ".");
        if (fileSha256(fresh) != c.sha256) return stop(c.path + " in the update is damaged.");
        copied += QFileInfo(fresh).size();
        tell(Phase::Preparing, plan.bytes ? double(copied) / plan.bytes : 1);
    }
    if (cut("begin")) return result;
    if (!writePlan(planFile, plan, "applying")) return stop("Cannot write to " + QDir::toNativeSeparators(install) + ".");

    const auto back = [&](const QString &why) {
        QString more;
        const bool whole = undo(install, plan, &more);
        result.error = whole ? why : why + ' ' + more;
        result.state = whole ? Result::RolledBack : Result::Damaged;
        result.kept.clear();
        if (whole) dropFolder(install, work(install));
        return result;
    };
    tell(Phase::Updating, 0);
    int done = 0;
    for (const auto &c : plan.changes) {
        const auto path = root.filePath(c.path), old = work(install) + "/backup/" + c.path;
        if (cut("backup " + c.path)) return result;
        if (c.existed && !rename(path, old))
            return back(QDir::toNativeSeparators(path) + " is in use by another program.");
        if (!c.copy.isEmpty()) {
            if (cut("keep " + c.path)) return result;
            if (!copyFlushed(old, root.filePath(c.copy))) return back("Cannot keep your copy of " + c.path + ".");
            result.kept << c.copy;
        }
        if (cut("place " + c.path)) return result;
        if (!c.sha256.isEmpty() && !rename(work(install) + "/new/" + c.path, path)) return back("Cannot write " + QDir::toNativeSeparators(path) + ".");
        tell(Phase::Updating, ++done / count);
    }
    tell(Phase::Checking, 0);
    done = 0;
    for (const auto &c : plan.changes) {
        if (cut("check " + c.path)) return result;
        const auto path = root.filePath(c.path);
        if (c.sha256.isEmpty() ? QFileInfo::exists(path) : fileSha256(path) != c.sha256) return back(c.path + " is not as released.");
        tell(Phase::Checking, ++done / count);
    }
    if (cut("finish")) return result;
    if (!writePlan(planFile, plan, "done")) return back("Cannot write to " + QDir::toNativeSeparators(install) + ".");
    result.state = Result::Done;
    for (const auto &c : plan.changes) if (c.sha256.isEmpty()) removeEmptyParents(install, c.path);
    if (cut("promote")) return result;
    promote(install, plan);
    tell(Phase::Done, 1);
    return result;
}

bool unfinished(const QString &install) { return QFileInfo::exists(work(install)); }

Recovery recover(const QString &install, QString *error)
{
    if (!unfinished(install)) return Recovery::Nothing;
    Plan plan;
    QString state;
    const bool readable = readPlan(work(install) + "/plan.json", &plan, &state);
    if (!readable && QFileInfo::exists(work(install) + "/backup")) {
        fail(error, "The record of the interrupted update cannot be read.");
        return Recovery::Failed;
    }
    if (readable && state == "done") {
        promote(install, plan);
        return Recovery::Finished;
    }
    if (readable && state == "applying" && !undo(install, plan, error)) return Recovery::Failed;
    dropFolder(install, work(install));
    return Recovery::Undone;
}

static bool readPrevious(const QString &install, Plan *plan)
{
    QString state;
    return !unfinished(install) && readPlan(previous(install) + "/plan.json", plan, &state) && state == "done" && !plan->manifest.isEmpty() &&
           fileSha256(QDir(install).filePath(mainManifest)) == plan->manifest;
}

QString previousVersion(const QString &install)
{
    Plan plan;
    return readPrevious(install, &plan) ? plan.from : QString();
}

bool makeRestorePlan(const QString &install, Plan *plan, QString *error)
{
    Plan last;
    *plan = {};
    if (!readPrevious(install, &last)) return fail(error, "No previous version is kept.");
    plan->from = last.to;
    plan->to = last.from;
    plan->restore = true;
    const QDir root(install), backup(previous(install) + "/backup");
    for (const auto &c : last.changes) {
        const auto path = root.filePath(c.path);
        const auto now = fileSha256(path);
        Change next{c.path, {}, {}, QFileInfo::exists(path), {}};
        if (c.existed) {
            next.source = backup.filePath(c.path);
            next.sha256 = fileSha256(next.source);
            if (next.sha256.isEmpty()) return fail(error, "The kept copy of " + c.path + " is missing.");
            plan->bytes += QFileInfo(next.source).size();
        } else if (!next.existed) continue;
        // Edited since the update: the edit is kept beside the older file.
        if (next.existed && now != c.sha256 && editable(c.path)) {
            if (!c.existed) continue;
            next.copy = copyName(install, c.path);
        }
        if (next.sha256 == now) continue;
        if (c.path == mainManifest) plan->manifest = next.sha256;
        plan->changes << next;
    }
    order(*plan);
    return true;
}

void clean(const QString &install)
{
    if (!QFileInfo::exists(area(install))) return;
    QDir(trash(install)).removeRecursively();
    QDir(install).rmdir(".update");
}

} // namespace Update
