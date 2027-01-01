#pragma once

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include "camera.h"
#include "historystore.h"

class Engine;
class QAction;
class QListWidgetItem;
class QMenu;
class QToolBar;
class Shell;

// The published values that identify a model state: energy, area, counts,
// letters, parameters and body volumes and pressures. Revisions are left out.
QJsonObject modelStateSignature(const Engine &);

// Session-local navigation. HistoryRecords remain an append-only audit log.
class ModelHistory : public QObject
{
public:
    ModelHistory(Shell &,QToolBar *);
    ~ModelHistory() override;
    void reset();
    QString newModel(const QString &path);
    bool privateInput(const QString &path) const { return inputs.contains(path); }
    bool prepareRestart(const QString &path);
    void beforeCommand();
    void completed(int index,bool single);
    void refresh();
    void addRestore(QMenu *,QListWidgetItem *);
    bool locked() const { return (target>=0 || waiting>=0) && !sending; }
    bool holdingFrame() const { return target>=0 && !finishing; }
    void resumeUpdates();
    // A state that cannot be replayed is still waiting for its saved state.
    bool settling() const { return anchorPending || dumpRecord>=0; }
    QString statePath(int i) const { return i>=0 && i<states.size()?states.at(i).dump:QString(); }
    // FIX-073: the folder that holds this window's session and is swept for
    // abandoned ones: the Shell's historyStoreRoot property (verification
    // routes and test profiles), else the system temp folder. Fixed at the
    // first saved state.
    QString storeRoot() const;
    QString sessionFolder() const { return session.folder; }

private:
    struct State {
        int record;
        QString label;
        QJsonObject values;
        // D-269: a step History cannot replay is reached by loading the
        // engine's own dump of its result. Empty dump on an anchor means the
        // file was never written or was evicted.
        bool anchor=false;
        QString dump,sha256;
        qint64 bytes=0;
    };
    Shell &shell;
    QAction *undo,*redo,*all;
    QMenu *menu;
    QList<State> states;
    QString source,root,pendingDump;
    struct Input { QString origin,hash; };
    QHash<QString,Input> inputs;
    QString activeInput;
    void releaseRetired();
    HistoryStore::Session session;
    // Retired states still pinned or awaiting deletion count against the budget.
    QStringList orphans;
    bool pressureNoted=false;
    QByteArray bytes;
    quint64 generation=0,epoch=0;
    // An accepted restore that waits for the automatic display command.
    int waiting=-1;
    int cursor=0,target=-1,next=0,base=0,dumpRecord=-1,folded=0,serial=0;
    QSet<QString> approved;
    int expectedRecord=-1;
    quint64 priorRevision=0;
    bool sending=false,blocked=false,anchorPending=false;
    Camera restoreCamera;
    bool finishing=false,updatesPaused=false;
    void finishRestore();
    bool idle() const;
    bool ready() const;
    int baseFor(int) const;
    QVector<int> bases() const;        // T3: baseFor of every state in one forward pass
    void populate();
    void restore(int,bool confirmed=false);
    void resumeWaiting();
    void notRestored();
    void advance();
    int stepDelay() const;
    void fail(const QString &);
    QString ensureFolder(QString *why);
    void startDump();
    void dumped(bool ok);
    void abandonAnchor(const QString &why);
    void retire(int from);
    void evict();
};
