// D-297 Task 39: the maker's unsaved work (see autosave.h).
#include "learn/autosave.h"

#include "atomicwrite.h"
#include "testwritepolicy.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QUuid>

namespace Learn {

namespace {

std::unique_ptr<QLockFile> lockOf(const QString &file)
{
    auto lock = std::make_unique<QLockFile>(file + ".lock");
    lock->setStaleLockTime(0);   // only an owner that no longer runs makes it stale
    return lock;
}

bool readObject(const QString &file, QJsonObject *object)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return false;
    *object = QJsonDocument::fromJson(f.readAll()).object();
    return object->value("kind").toString() == "evolver-tutorial-autosave" && object->value("lesson").isObject();
}

} // namespace

bool Autosave::write(const Draft &draft, const QString &savedId, QString *why)
{
    QString reason;
    const auto fail = [&](const QString &text) {
        if (why) *why = text;
        return false;
    };
    if (file_.isEmpty()) {
        const QString file = folder_ + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".json";
        if (TestWritePolicy::writeRefused(file, &reason)) return fail(reason);
        if (!QDir().mkpath(folder_)) return fail(folder_ + ": could not be made");
        auto lock = lockOf(file);
        if (!lock->tryLock(0)) return fail(file + ": could not be locked");
        lock_ = std::move(lock);
        file_ = file;
    }
    QJsonObject files;
    for (auto it = draft.files().cbegin(); it != draft.files().cend(); ++it) files.insert(it.key(), QString::fromLatin1(it->toBase64()));
    const QJsonObject o{{"kind", "evolver-tutorial-autosave"}, {"format_version", 1},
                        {"saved_at", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
                        {"saved_id", savedId}, {"lesson", draft.lesson()}, {"files", files}};
    return AtomicWrite::replace(file_, QJsonDocument(o).toJson(QJsonDocument::Compact), &reason) || fail(reason);
}

void Autosave::remove()
{
    if (file_.isEmpty()) return;
    QFile::remove(file_);
    file_.clear();
    lock_.reset();   // removes the lock file too
}

QList<Autosave::Left> Autosave::left() const
{
    QList<Left> list;
    for (const auto &info : QDir(folder_).entryInfoList({"*.json"}, QDir::Files)) {
        const QString file = info.absoluteFilePath();
        if (auto lock = lockOf(file); !lock->tryLock(0)) continue;   // a window that is open
        QJsonObject o;
        if (!readObject(file, &o)) continue;
        list << Left{file, o.value("lesson").toObject().value("title").toString(),
                     QDateTime::fromString(o.value("saved_at").toString(), Qt::ISODateWithMs)};
    }
    std::sort(list.begin(), list.end(), [](const Left &a, const Left &b) { return a.savedAt > b.savedAt; });
    return list;
}

bool Autosave::read(const QString &file, Draft *draft, QString *savedId, QString *why)
{
    QJsonObject o;
    if (!readObject(file, &o)) {
        if (why) *why = "the kept draft cannot be read";
        return false;
    }
    const QString home = ":/kept/";
    const auto files = o.value("files").toObject();
    const auto reader = [&](const QString &path, QByteArray *bytes) {
        const QString name = path.startsWith(home) ? path.mid(home.size()) : QString();
        if (name == "lesson.json") *bytes = QJsonDocument(o.value("lesson").toObject()).toJson();
        else if (files.contains(name)) *bytes = QByteArray::fromBase64(files.value(name).toString().toLatin1());
        else return false;
        return true;
    };
    if (!draft->fromLesson(home + "lesson.json", why, reader)) return false;
    draft->undoStack()->resetClean();
    if (savedId) *savedId = o.value("saved_id").toString();
    return true;
}

bool Autosave::discard(const QString &file) { return QFile::remove(file); }

} // namespace Learn
