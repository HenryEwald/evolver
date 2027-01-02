#pragma once
// D-314: what the updater asks of Windows: who uses the installation, where
// the uninstall entry is, administrator rights and a second chance at sign-in.
#include <memory>
#include <QList>
#include <QString>
#include <QStringList>

class QLockFile;

namespace Update {

struct Holder {
    qint64 pid = 0;
    QString program;              // "Surface Evolver", "the agent server", ...
    QString startedBy;            // the parent's file name, when it says something
    QString text() const;
};
// Every process running from the installation except this one and `except`.
QList<Holder> holders(const QString &install, qint64 except = 0);

// The one updater at a time.
std::unique_ptr<QLockFile> updaterLock();

bool writable(const QString &folder);
bool elevated();
bool shuttingDown();             // Windows is signing out or restarting
bool waitForExit(qint64 pid, int milliseconds);
enum class Start { Started, Declined, Failed };
Start startElevated(const QString &program, const QStringList &arguments);
// Without administrator rights even when this process has them.
bool startNormally(const QString &program);

// The installer's uninstall entry, when it belongs to this folder.
bool registered(const QString &install);
void registerVersion(const QString &install, const QString &version);

// Finishes an interrupted update at the next sign-in.
void armRecovery(const QString &install, const QString &program);
void disarmRecovery(const QString &install);

} // namespace Update
