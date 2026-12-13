#pragma once
// D-275: the one reader and writer of registry settings. Application and
// Engine startup rows live in appSettings() (or a given INI file in tests);
// Window rows live in memory. Engine rows are not stored here: EngineSettings
// sends them through Shell::dispatch, so setValue refuses them.
#include "settings/settingspec.h"
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QVariant>


class SettingsStore : public QObject
{
    Q_OBJECT
public:
    // iniPath: an INI file used instead of appSettings() (unit tests).
    // verification: serve defaults and keep writes in memory from the start,
    // so construction does not migrate the user's store either.
    explicit SettingsStore(QObject *parent=nullptr,const QString &iniPath=QString(),bool verification=false);
    ~SettingsStore() override;

    QVariant value(const QString &key) const;      // stored value, or the default
    void setValue(const QString &key,const QVariant &v,const QString &source="you");
    bool isModified(const QString &key) const;
    // Writes and emits changed without a history entry, and only when the
    // value differs: a window mirrors state made elsewhere (Task 10: the
    // viewport's presentation after a project load).
    bool sync(const QString &key,const QVariant &v);
    void reset(const QString &key,const QString &source="you");
    void setVerification(bool on);                 // defaults only; writes kept in memory
    bool verification() const { return verifying; }

    // The value as the row's type stores it, or an invalid QVariant when the
    // spec refuses it (choice not in list, number out of range, wrong type).
    static QVariant validated(const Settings::Spec &spec,const QVariant &v);

    // Change history (plan Task 5): in memory only, at most historyLimit
    // entries. One entry holds one change, or every change made between
    // beginGroup and endGroup (a profile apply, Reset page). Secret rows
    // record secretMask for both values and are skipped by undo and redo.
    struct Change { QString key; QVariant before,after; };
    struct HistoryEntry {
        QDateTime time;
        QString key;            // first change; label names a group
        QVariant before,after;  // first change
        QString source;         // you, page, profile:<name>, agent, reset
        QString label;          // group label, empty for one change
        QList<Change> changes;  // every change, in order
    };
    static constexpr int historyLimit=200;
    static const QString secretMask;
    QList<HistoryEntry> history() const { return undoStack; }   // oldest first
    bool canUndo() const { return !undoStack.isEmpty(); }
    bool canRedo() const { return !redoStack.isEmpty(); }
    void undo();
    void redo();
    void beginGroup(const QString &label);
    void endGroup();

signals:
    void changed(const QString &key,const QVariant &value);
    void historyChanged();

private:
    bool storedInMemory(const Settings::Spec &spec) const;
    void migrate();
    // Writes without touching the history; returns false when refused or unchanged.
    bool write(const Settings::Spec &spec,const QVariant &value,QVariant *before);
    void record(const Settings::Spec &spec,const QVariant &before,const QVariant &after,const QString &source);
    void push(HistoryEntry entry);
    void replay(const HistoryEntry &entry,bool forward);

    QString iniPath;
    bool verifying=false;
    QHash<QString,QVariant> memory;     // Window rows, and every row while verifying
    QList<HistoryEntry> undoStack,redoStack;
    int groupDepth=0;
    HistoryEntry group;     // the open group while groupDepth>0
};
