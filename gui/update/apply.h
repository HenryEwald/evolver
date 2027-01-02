#pragma once
// D-314: replaces an installation's files by a newer release and back. New
// files are first copied in full to <install>\.update\work\new; the exchange
// itself is renames only, and the plan written before it says for every file
// how to undo it, so a power cut at any point can be recovered. No window.
#include "package.h"
#include <QStringList>
#include <optional>

namespace Update {

struct Change {
    QString path, sha256;         // sha256 is empty for a file to remove
    QString source;               // where the new content comes from
    bool existed = false;
    QString copy;                 // the user's edited file is kept under this name
};
struct Plan {
    QString from, to;             // versions
    QString manifest;             // SHA-256 of the main manifest after the change
    bool restore = false;         // puts a previous version back
    QList<Change> changes;
    qint64 bytes = 0;
};

enum class Phase { Preparing, Updating, Checking, Done };
using PhaseProgress = std::function<void(Phase, double)>;
// Called before every step. False stops there, as a power cut would (tests).
using Fault = std::function<bool(const QString &step)>;

struct Result {
    enum State { Done, Unchanged, RolledBack, Damaged, Interrupted } state = Unchanged;
    QString error;
    QStringList kept;             // names of the user's copies
};

// An installation this updater can change: the packaged layout with its manifest.
bool updatable(const QString &install);
// Compares the real files with the staged release.
bool makePlan(const QString &install, const QString &stage, const QString &from, const QString &to, Plan *plan, QString *error);
Result apply(const QString &install, const Plan &plan, const PhaseProgress &progress = {}, const Fault &fault = {});

// Undoes an exchange that was cut off. Nothing to do counts as success.
enum class Recovery { Nothing, Undone, Finished, Failed };
bool unfinished(const QString &install);
Recovery recover(const QString &install, QString *error = nullptr);

// The version that Restore previous version would put back; empty when there is
// none or the installation has changed since.
QString previousVersion(const QString &install);
bool makeRestorePlan(const QString &install, Plan *plan, QString *error);
// Deletes replaced files that were still in use when they were replaced.
void clean(const QString &install);

} // namespace Update
