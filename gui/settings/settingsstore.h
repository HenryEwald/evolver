#pragma once
// D-275: the one reader and writer of registry settings. Application and
// Engine startup rows live in appSettings() (or a given INI file in tests);
// Window rows live in memory. Engine rows are not stored here: EngineSettings
// sends them through Shell::dispatch. The store keeps only their load-time
// baseline and their history (Task 13); without an engine sender setValue
// refuses them.
#include "settings/settingspec.h"
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QVariant>
#include <functional>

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
    // Task 32: value() calls so far; the settings route checks that frames read nothing.
    quint64 readCount() const { return reads; }
    void setValue(const QString &key,const QVariant &v,const QString &source="you");
    bool isModified(const QString &key) const;
    // Writes and emits changed without a history entry, and only when the
    // value differs: a window mirrors state made elsewhere (Task 10: the
    // viewport's presentation after a project load).
    bool sync(const QString &key,const QVariant &v);
    void reset(const QString &key,const QString &source="you");
    // Task 30: while an actor is set (the agent driving the UI), a change
    // named "you" is recorded with the actor as its source instead.
    void setActor(const QString &name) { actor=name; }
    QString currentActor() const { return actor; }
    void setVerification(bool on);                 // defaults only; writes kept in memory
    bool verification() const { return verifying; }
    // Hover preview (plan Task 22): apply a candidate value without writing
    // the store. preview refuses Engine rows and rows without hoverPreview,
    // ends any other preview first, and emits previewed(key,candidate).
    // endPreview emits previewed(key,value(key)) so the stored value returns.
    // setValue and reset of the previewed key end the preview quietly: the
    // changed signal they emit applies the new value.
    bool preview(const QString &key,const QVariant &v);
    void endPreview();
    QString previewKey() const { return previewing; }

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
        QString profileBefore;  // profile:<name> groups: the active profile before the apply
    };
    static constexpr int historyLimit=200;
    static const QString secretMask;
    QList<HistoryEntry> history() const { return undoStack; }   // oldest first
    bool canUndo() const { return !undoStack.isEmpty(); }
    bool canRedo() const { return !redoStack.isEmpty(); }
    void undo();
    void redo();
    // Task 27: sets every change of `entry` back to its before value as one
    // new entry (a group "Revert: <label>" when there are several); secret
    // changes are skipped. Returns false when nothing could be reverted.
    bool revert(const HistoryEntry &entry,const QString &source="you");
    void beginGroup(const QString &label);
    void endGroup();

    // Profiles (plan Task 26). User profiles are profile JSON under
    // profiles/<name>; the active profile name is settings/activeProfile.
    // While verifying both stay in memory. applyProfile sets every change as
    // one history group with source profile:<name> and makes the profile
    // active; undo of that group restores the profile active before it.
    QStringList userProfileNames() const;
    QByteArray userProfile(const QString &name) const;
    bool saveUserProfile(const QString &name,const QByteArray &json);   // false for an empty name or one with / or backslash
    void removeUserProfile(const QString &name);
    QString activeProfile() const;      // "Default" when none
    void setActiveProfile(const QString &name);
    void applyProfile(const QString &name,const QList<Change> &changes);

    // Engine rows (plan Task 13). The baseline is every Engine row's value at
    // the first complete state after a model load; "modified" means the
    // published value differs from it, and reset sends it. The sender is
    // EngineSettings::send in the GUI (a fake in unit tests); setValue, reset,
    // undo and redo of Engine rows go through it. History entries for Engine
    // rows come from published changes: the source setValue named, or "page"
    // when the change came from elsewhere (a panel, the console).
    using EngineSender=std::function<bool(const Settings::Spec &,const QVariant &,QString *)>;
    void setEngineSender(EngineSender sender) { engineSender=std::move(sender); }
    // Call at every published state. `model` names the loaded model (session
    // and generation): a new one clears the baseline and drops Engine history
    // entries, and the first state with model_present takes the new baseline.
    void observeEngineState(const QJsonObject &state,const QString &model);
    QVariant engineBaseline(const QString &key) const { return baseline.value(key); }
    bool haveEngineBaseline() const { return !baseline.isEmpty(); }
    QString historyNote() const { return engineHistoryNote; }   // set when a load dropped Engine entries
    QString lastNote() const { return note; }                   // last Engine send: its command, or why refused
    bool lastRefused() const { return refused; }                // last Engine send sent nothing
    static const QString engineHistoryEnds;                     // "Engine history ends at model load"
    // Task 28: when the baseline was taken, and one command per modified
    // Engine row (registry order) that takes the engine from its baseline to
    // the published value; rows with no such command are left out.
    QDateTime engineBaselineTime() const { return baselineTime; }
    QStringList engineChangeCommands(const QJsonObject &state) const;

signals:
    void changed(const QString &key,const QVariant &value);
    void previewed(const QString &key,const QVariant &value);
    void historyChanged();
    void activeProfileChanged(const QString &name);

private:
    bool storedInMemory(const Settings::Spec &spec) const;
    void migrate();
    // Writes without touching the history; returns false when refused or unchanged.
    bool write(const Settings::Spec &spec,const QVariant &value,QVariant *before);
    void record(const Settings::Spec &spec,const QVariant &before,const QVariant &after,const QString &source);
    void push(HistoryEntry entry);
    bool replay(const HistoryEntry &entry,bool forward);
    bool sendEngine(const Settings::Spec &spec,const QVariant &value,const QString &source);

    QString iniPath;
    QString previewing;                 // the key under hover preview, or empty
    QString actor;                      // Task 30: replaces the source "you" while set
    bool verifying=false;
    mutable quint64 reads=0;
    QHash<QString,QVariant> memory;     // Window rows, and every row while verifying
    QHash<QString,QByteArray> memoryProfiles;   // user profiles while verifying
    QString memoryActiveProfile;
    QList<HistoryEntry> undoStack,redoStack;
    int groupDepth=0;
    HistoryEntry group;     // the open group while groupDepth>0
    EngineSender engineSender;
    QString engineModel,engineHistoryNote,note;
    bool refused=false;
    QHash<QString,QVariant> baseline,engineLast;    // Engine row values at load and at the last state
    QDateTime baselineTime;
    struct Pending { QString source; QVariant value; };
    QHash<QString,Pending> pending;                 // Engine sends awaiting their published change
};
