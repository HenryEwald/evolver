#pragma once
// FIX-073, review card H1: History's saved states live in one folder per
// window session. Cleanup removes a folder only when its owner is proven gone
// (D-265 claim pattern) and every entry is one History writes. Unknown
// content, links and unmarked legacy folders are left alone with a reason.
#include <QDateTime>
#include <QLockFile>
#include <QSharedPointer>
#include <QString>
#include <QStringList>

namespace HistoryStore {

// Saved states of a crashed window are kept this long after their last write.
constexpr qint64 retentionSeconds=2*24*60*60;

struct Session {
    QString root,id,folder;
    QSharedPointer<QLockFile> lock;
    bool valid() const { return lock && !folder.isEmpty(); }
};

// Creates root/<uuid>/ with an owner marker and holds root/<uuid>.lock for
// the life of the returned value. Empty session with why set on failure.
Session open(const QString &root,QString *why);

// True for a file name History writes inside a session folder.
bool recognized(const QString &name);

// Removes the recognized files of a session folder, then the folder when it
// is empty. Unrecognized entries stay; each problem is appended to problems.
// The caller must own the session. Returns true when the folder is gone.
bool removeFolder(const QString &folder,QStringList *problems);

struct Sweep {
    QStringList removed,kept;  // folder paths
    QStringList problems;      // one line per folder left behind, with the reason
};

// Collects session folders under root whose owner lock can be claimed, whose
// marker names the folder, whose newest entry is older than retention at now,
// and whose content History recognizes. The session named skip is never
// touched. Nothing outside root is followed or removed.
Sweep collect(const QString &root,const QDateTime &now,qint64 retention=retentionSeconds,
              const QString &skip={});

}  // namespace HistoryStore
