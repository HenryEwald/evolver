#pragma once

#include <QJsonObject>
#include <QObject>
#include "camera.h"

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
    void newModel();
    void beforeCommand();
    void completed(int index,bool single);
    void refresh();
    void addRestore(QMenu *,QListWidgetItem *);
    bool locked() const { return target>=0 && !sending; }
    bool holdingFrame() const { return target>=0 && !finishing; }
    void resumeUpdates();
    // A state that cannot be replayed is still waiting for its saved state.
    bool settling() const { return anchorPending || dumpRecord>=0; }
    QString statePath(int i) const { return i>=0 && i<states.size()?states.at(i).dump:QString(); }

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
    QString source,folder,pendingDump;
    QByteArray bytes;
    quint64 generation=0,epoch=0;
    int cursor=0,target=-1,next=0,base=0,dumpRecord=-1,folded=0,serial=0;
    bool sending=false,approved=false,blocked=false,anchorPending=false;
    Camera restoreCamera;
    bool finishing=false,updatesPaused=false;
    void finishRestore();
    bool idle() const;
    bool ready() const;
    int baseFor(int) const;
    void populate();
    void restore(int);
    void advance();
    void fail(const QString &);
    QString ensureFolder(QString *why);
    void startDump();
    void dumped(bool ok);
    void abandonAnchor(const QString &why);
    void retire(int from);
    void evict();
};
