#include "historypolicy.h"
#include "commandhistory.h"
#include "modelhistory.h"
#include "actions.h"
#include "shell.h"
#include "engine.h"
#include "ide/programrunner.h"
#include "testwritepolicy.h"
#include "theme.h"
#include <QAbstractButton>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QScopedValueRollback>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUuid>
#include <algorithm>

namespace {
// Saved states of one session share this budget. The oldest are deleted first.
constexpr qint64 dumpBudget=512LL*1024*1024;

// Retain published decimals verbatim. Process-local IDs and revision numbers
// necessarily change on load. These checks cannot certify arbitrary scripts.
QJsonObject signature(const Engine &engine)
{
    auto result=modelStateSignature(engine);
    const auto &v=engine.stateValues;
    result.insert("scale_limit",v["solver"].toObject()["scale_limit"]);
    // The engine sets detail_truncated when any list overflows, symbols and
    // quantities included. The signature needs only complete bodies and
    // parameters, which the engine publishes first.
    const auto counts=v.value("counts").toObject();
    bool complete=true;
    for(auto list:{"bodies","parameters"}) {
        const auto key=QString(list);
        complete=complete && v.value(key+"_listed").toString()==counts.value(key).toString() &&
                 v.value(key).toArray().size()==counts.value(key).toString().toInt();
    }
    result.insert("detail_truncated",!complete);
    return result;
}
}

QJsonObject modelStateSignature(const Engine &engine)
{
    const auto &v=engine.stateValues;
    QJsonObject result;
    for(auto key:{"total_energy","total_area","counts","redefined_letters","parameters"})
        result.insert(key,v.value(key));
    QJsonArray bodies;
    for(auto body:v.value("bodies").toArray()) {
        QJsonObject values;
        for(auto key:{"ordinal","volume","target_volume","fixed_volume","pressure"})
            values.insert(key,body.toObject().value(key));
        bodies.append(values);
    }
    result.insert("bodies",bodies);
    return result;
}

namespace {
QString sha256(const QString &path,qint64 *size)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if(!hash.addData(&file)) return {};
    *size=file.size();
    return QString::fromLatin1(hash.result().toHex());
}

QString tempRoot()
{
    return QDir(QDir::tempPath()).filePath("evolver-history");
}


}

ModelHistory::ModelHistory(Shell &owner,QToolBar *bar):QObject(&owner),shell(owner)
{
    menu=shell.menuBar()->addMenu("Histor&y");
    menu->setObjectName("modelHistoryMenu");
    undo=bar->addAction("Undo");
    undo->setObjectName("modelUndo");
    // Keep Ctrl+Z local to text fields, Editor and Design.
    undo->setShortcut(QKeySequence("Ctrl+Alt+Z"));
    auto button=qobject_cast<QToolButton *>(bar->widgetForAction(undo));
    button->setMenu(menu);
    button->setPopupMode(QToolButton::MenuButtonPopup);
    button->setStyleSheet("QToolButton[toolbarRole=\"true\"] { padding-right: 8px; }");
    redo=new QAction("Redo",this);
    redo->setObjectName("modelRedo");
    Theme::themed(redo,"ev-redo");
    all=new QAction("Undo all",this);
    all->setObjectName("modelUndoAll");
    connect(undo,&QAction::triggered,this,[this] { restore(cursor-1); });
    connect(redo,&QAction::triggered,this,[this] { restore(cursor+1); });
    connect(all,&QAction::triggered,this,[this] { restore(0); });
    connect(menu,&QMenu::aboutToShow,this,[this] { populate(); });
    // FIX-073: sessions abandoned by crashed windows are collected when this
    // window first saves a state, once the store root is final.
    refresh();
}

ModelHistory::~ModelHistory()
{
    if(!session.valid()) return;
    QStringList problems;
    if(!HistoryStore::removeFolder(session.folder,&problems))
        qInfo("History left saved states behind: %s",qPrintable(problems.join("; ")));
}

QString ModelHistory::storeRoot() const
{
    if(!root.isEmpty()) return root;
    const auto chosen=shell.property("historyStoreRoot").toString();
    if(!chosen.isEmpty()) return chosen;
    // Test mode writes only inside its profile (D-264).
    const auto &profile=TestWritePolicy::profileRoot();
    return profile.isEmpty()?tempRoot():QDir(profile).filePath("history-states");
}

void ModelHistory::reset()
{
    if(waiting>=0) { waiting=-1; notRestored(); }
    resumeUpdates();
    retire(0);
    states.clear();
    bytes.clear();
    source.clear();
    pendingDump.clear();
    generation=0;
    cursor=0;
    target=-1;
    dumpRecord=-1;
    folded=0;
    approved.clear();
    blocked=anchorPending=pressureNoted=false;
    ++epoch;
    refresh();
}

bool ModelHistory::prepareRestart(const QString &path)
{
    if(!privateInput(path)) return true;
    qint64 size=0;
    if(QFileInfo(path).isSymLink() || sha256(path,&size)!=inputs.value(path).hash) return false;
    activeInput=path;
    return true;
}

QString ModelHistory::newModel(const QString &path)
{
    activeInput=privateInput(path)?path:QString();
    if(!sending) reset();
    releaseRetired();
    return inputs.value(path).origin;
}

bool ModelHistory::idle() const
{
    auto e=shell.engine;
    return target<0 && e && e->ready && !e->busy() && !e->failed && !e->finished &&
           e->inputContext().isEmpty() && generation==e->stateGeneration &&
           !shell.agentDraining && !(shell.agentCommandActive && *shell.agentCommandActive) &&
           !shell.restorePending && !shell.checkpointPending && shell.promptPlan.isEmpty() &&
           !shell.seedSweepRunning() &&
           !(shell.programRunner && shell.programRunner->running());
}

bool ModelHistory::ready() const
{
    return idle() && !settling();
}

// The nearest state at or before position that History can load directly:
// the source file (0) or a saved state. Every step between them must replay.
int ModelHistory::baseFor(int position) const
{
    for(int i=position;i>0;--i)
        if(states.at(i).anchor) return states.at(i).dump.isEmpty()?-1:i;
    return 0;
}

// T3: baseFor for every state in one forward pass, so listing a long
// replay-only History is linear instead of quadratic.
QVector<int> ModelHistory::bases() const
{
    QVector<int> out(states.size(),0);
    int base=0;
    for(int i=1;i<states.size();++i) {
        if(states.at(i).anchor) base=states.at(i).dump.isEmpty()?-1:i;
        out[i]=base;
    }
    return out;
}

static bool loggingCommands(const Engine &engine)
{
    const auto logs=engine.stateValues.value("session_logs").toObject();
    return logs.value("legacy_commands_active").toBool() ||
           logs.value("transcript").toObject().value("active").toBool() ||
           logs.value("keystrokes").toObject().value("active").toBool();
}

void ModelHistory::refresh()
{
    if(anchorPending && dumpRecord<0 && idle() && !loggingCommands(*shell.engine))
        QTimer::singleShot(stepDelay(),this,[this,id=epoch] { if(epoch==id) startDump(); });
    if(waiting>=0 && !shell.engine->busy() &&
       (shell.engine->ready || shell.engine->failed || shell.engine->finished))
        QTimer::singleShot(0,this,[this] { resumeWaiting(); });
    const bool available=ready() && waiting<0;
    undo->setEnabled(available && cursor>0 && baseFor(cursor-1)>=0);
    all->setEnabled(available && cursor>0);
    redo->setEnabled(available && !blocked && cursor+1<states.size() && baseFor(cursor+1)>=0);
    const QString waiting=states.isEmpty() ? "No model steps have been recorded yet" :
        !available ? "Wait for the engine and History to finish the current operation" : "";
    all->setToolTip(!waiting.isEmpty() ? waiting : cursor<=0 ?
        "Already at the initial model state" : "Restore the initial model state");
    redo->setToolTip(!waiting.isEmpty() ? waiting : blocked ?
        "This command cannot be replayed" : cursor+1>=states.size() ?
        "There is no later model state" : baseFor(cursor+1)<0 ?
        "The next saved state is unavailable" : "Restore the next model state");
    undo->setToolTip(target>=0 ? QString("Restoring model · %1 of %2").arg(next).arg(target) :
        anchorPending && shell.engine && loggingCommands(*shell.engine) ? QString("History will save the model state when command logging stops") :
        settling() ? QString("Saving the model state") :
        cursor>0 ? "Undo to "+states.at(cursor-1).label+" (Ctrl+Alt+Z) · Open History to choose a state" :
        "Undo a model step · History lists available states");
}

void ModelHistory::populate()
{
    qDeleteAll(menu->findChildren<QMenu *>(Qt::FindDirectChildrenOnly));
    menu->clear();
    refresh();
    menu->addAction(undo);
    menu->addAction(redo);
    menu->addAction(all);
    menu->addSection(blocked ? "Earlier states · Some commands cannot be replayed" :
                     states.isEmpty() ? "No model steps yet" : "Model states");
    QMenu *page=menu;
    constexpr int pageSize=20;
    const auto base=bases();
    for(int i=states.size()-1;i>=0;--i) {
        if(states.size()>pageSize && (i==states.size()-1 || (i+1)%pageSize==0)) {
            const int first=i/pageSize*pageSize;
            page=menu->addMenu(QString("States %1–%2").arg(first).arg(i)+
                (first<=cursor && cursor<=i?"   ·   Current":""));
            page->setToolTipsVisible(true);
        }
        const auto &state=states.at(i);
        const auto label=menu->fontMetrics().elidedText(state.label,Qt::ElideRight,340);
        auto action=page->addAction(QString::number(i)+"   "+QString(label).replace("&","&&"));
        action->setObjectName("modelState"+QString::number(i));
        action->setCheckable(i==cursor);
        action->setChecked(i==cursor);
        const bool reachable=base.at(i)>=0;
        action->setEnabled(ready() && i!=cursor && reachable);
        action->setToolTip(state.label+"\nEnergy "+state.values.value("total_energy").toString()+
            (!state.anchor?QString():
             state.dump.isEmpty()?QString(i==cursor?"\nSaved state not written yet":"\nSaved state deleted to stay within the size limit"):
             QString("\nSaved state · reloads the engine's dump of this result"))+
            (reachable || state.anchor?QString():QString("\nIts saved state was deleted")));
        connect(action,&QAction::triggered,this,[this,i,id=epoch] {
            if(epoch==id) restore(i);
        });
    }
    menu->setToolTipsVisible(true);
}

void ModelHistory::addRestore(QMenu *popup,QListWidgetItem *item)
{
    if(!item || !item->data(Shell::historyRecordRole).isValid()) return;
    const int record=item->data(Shell::historyRecordRole).toInt();
    for(int i=0;i<states.size();++i) if(states.at(i).record==record) {
        auto action=popup->addAction(i==cursor?"Current model state":"Restore this state");
        action->setObjectName("historyRestoreState");
        action->setEnabled(ready() && i!=cursor && baseFor(i)>=0);
        connect(action,&QAction::triggered,this,[this,i,id=epoch] {
            if(epoch==id) restore(i);
        });
        popup->addSeparator();
        break;
    }
}

void ModelHistory::beforeCommand()
{
    auto e=shell.engine;
    if(target>=0 || !states.isEmpty() || !e->haveState || shell.modelLoadBytes.isEmpty() ||
       !e->stateValues.value("model_present").toBool() ||
       shell.treeDatafileGeneration!=e->stateGeneration || shell.treeDatafile!=shell.loadedModelPath) return;
    generation=e->stateGeneration;
    source=shell.loadedModelPath;
    bytes=shell.modelLoadBytes;
    states.append({shell.modelLoadRecord,"Original · "+QFileInfo(source).fileName(),signature(*e)});
}

void ModelHistory::completed(int index,bool single)
{
    if(states.isEmpty()) return;
    auto e=shell.engine;
    const auto &record=shell.historyRecords.at(index);
    if(index==dumpRecord) {
        dumped(single && record.group==index && !record.stopRequested &&
               record.kind==CommandHistory::Kind::SavedState && record.outcome=="ok");
        return;
    }
    if(target>=0) {
        const bool load=!finishing && next==base;
        const auto actual=signature(*e);
        const auto &expected=states.at(next).values;
        if(!single || record.id!=expectedRecord || record.group!=index || record.stopRequested ||
           record.generation!=generation || record.endGeneration!=e->stateGeneration ||
           record.outcome!="ok" || !e->ready || !e->haveState ||
           (!load && e->stateRevision<=priorRevision) ||
           actual["detail_truncated"].toBool() || expected["detail_truncated"].toBool() ||
           (load ? generation==e->stateGeneration : generation!=e->stateGeneration) ||
           !(base>0 ? HistoryPolicy::matches(actual,expected) : actual==expected)) {
            fail("The engine did not reproduce state "+QString::number(next)+".");
            return;
        }
        generation=e->stateGeneration;
        if(next==target) {
            if(finishing) finishRestore();
            else {
                // Leave the command callback before submitting a camera.
                QTimer::singleShot(0,this,[this,id=epoch] { if(epoch==id) finishRestore(); });
            }
        } else {
            ++next;
            QTimer::singleShot(stepDelay(),this,[this,id=epoch] { if(epoch==id) advance(); });
        }
        return;
    }
    if(generation!=e->stateGeneration) { reset(); return; }
    if(blocked) return;
    const auto decision=HistoryPolicy::decide(record,single,!e->failed && !e->finished,
        (anchorPending?states.last():states.at(cursor)).values,signature(*e));
    if(decision.mode==HistoryPolicy::Ignore) return;
    if(decision.mode==HistoryPolicy::Boundary) { blocked=true; return; }
    if(anchorPending) {
        // Commands that finish before the saved state is written belong to it.
        auto &state=states.last();
        state.values=signature(*e);
        state.label=state.label.section(" · +",0,0)+QString(" · +%1 more").arg(++folded);
        return;
    }
    ++epoch;
    retire(cursor+1);
    states.resize(cursor+1);
    ++cursor;
    QString label=decision.command;
    if(decision.mode==HistoryPolicy::Save) {
        // D-269: keep the result as a saved state instead of a one-way
        // boundary. The command itself is never repeated.
        label=record.command.simplified();
        if(label.size()>60) label=label.left(57)+"...";
        if(record.outcome=="error") label+=" · failed";
        else if(record.outcome=="cancelled") label+=" · cancelled";
        else if(record.outcome!="ok") label+=" · interrupted";
        State state{index,label,signature(*e)};
        state.anchor=true;
        states.append(state);
        anchorPending=true;
        folded=0;
        refresh();
        return;
    }
    if(label=="'r'") label="Refine mesh";
    label=label.simplified();
    if(label.startsWith("go ")) label=label=="go 1"?"Step":"Run · "+label.mid(3)+" iterations";
    states.append({index,label,signature(*e)});
}

QString ModelHistory::ensureFolder(QString *why)
{
    if(session.valid()) return session.folder;
    root=storeRoot();
    if(TestWritePolicy::writeRefused(QDir(root).filePath("session"),why)) return {};
    session=HistoryStore::open(root,why);
    if(!session.valid()) return {};
    // A window that crashed cannot remove its saved states. Collect only
    // sessions whose owner is gone and whose content History wrote.
    const auto sweep=HistoryStore::collect(root,QDateTime::currentDateTime(),
                                           HistoryStore::retentionSeconds,session.id);
    for(const auto &problem:sweep.problems) qInfo("History cleanup skipped %s",qPrintable(problem));
    return session.folder;
}

void ModelHistory::startDump()
{
    if(!anchorPending || dumpRecord>=0 || !idle()) return;
    // A dump is real interpreter input. During user logging it would put
    // a temporary path into the transcript and both replay logs. Keep the
    // anchor pending and let the next unlogged boundary save it (D-269).
    if(loggingCommands(*shell.engine)) return;
    QString why;
    const auto directory=ensureFolder(&why);
    if(directory.isEmpty()) { abandonAnchor(why); return; }
    const auto path=QDir(directory).absoluteFilePath(
        QString("state-%1-%2.dmp").arg(states.size()-1).arg(++serial));
    const auto command=Actions::preview(*Actions::find("file.dump"),{{"path",path}},&why);
    if(command.isEmpty()) { abandonAnchor(why); return; }
    pendingDump=path;
    const int records=shell.historyRecords.size();
    if(!shell.dispatchInput(command,"History state",CommandHistory::Kind::SavedState) ||
       shell.historyRecords.size()!=records+1) {
        pendingDump.clear();
        abandonAnchor("The engine did not take the dump command.");
        return;
    }
    dumpRecord=records;
    refresh();
}

void ModelHistory::dumped(bool ok)
{
    dumpRecord=-1;
    const auto path=pendingDump;
    pendingDump.clear();
    auto e=shell.engine;
    if(!anchorPending) { QFile::remove(path); return; }
    qint64 size=0;
    const auto hash=ok && e->ready && generation==e->stateGeneration &&
        Shell::fileKind(path)==Shell::FileKind::Snapshot ? sha256(path,&size) : QString();
    if(hash.isEmpty() || size<=0 || signature(*e)!=states.last().values) {
        QFile::remove(path);
        abandonAnchor("The engine did not write a usable dump.");
        return;
    }
    auto &state=states.last();
    state.dump=path;
    inputs.insert(path,{privateInput(source)?inputs.value(source).origin:source,hash});
    state.sha256=hash;
    state.bytes=size;
    anchorPending=false;
    evict();
    refresh();
}

void ModelHistory::abandonAnchor(const QString &why)
{
    // As before D-269: a one-way boundary that Undo may cross only backwards.
    states.removeLast();
    anchorPending=false;
    blocked=true;
    ++epoch;
    shell.notify("History could not save this state. "+why,8000);
    refresh();
}

void ModelHistory::retire(int from)
{
    for(int i=std::max(from,0);i<states.size();++i) {
        const auto &dump=states.at(i).dump;
        if(!dump.isEmpty()) orphans.append(dump);
    }
    releaseRetired();
}

// Reset drops the timeline before the replacement process opens its file.
// Keep both the active load and the base for Undo after a restart.
void ModelHistory::releaseRetired()
{
    for(auto i=orphans.begin();i!=orphans.end();) {
        if(*i==activeInput || *i==source ||
           (!QFile::remove(*i) && QFileInfo::exists(*i))) { ++i; continue; }
        inputs.remove(*i);
        i=orphans.erase(i);
    }
}

void ModelHistory::evict()
{
    // D-269 budget: count bytes still on disk, including files an earlier
    // removal could not delete.
    qint64 total=0;
    releaseRetired();
    for(const auto &path:orphans) total+=QFileInfo(path).size();
    for(const auto &state:states) total+=state.dump.isEmpty()?0:state.bytes;
    // Keep the newest saved state even when it alone exceeds the budget.
    for(int i=1;i<states.size()-1 && total>dumpBudget;++i) {
        auto &state=states[i];
        if(state.dump.isEmpty() || state.dump==activeInput) continue;
        // A file that stays on disk keeps its state usable and its bytes counted.
        if(!QFile::remove(state.dump) && QFileInfo::exists(state.dump)) continue;
        total-=state.bytes;
        inputs.remove(state.dump);
        state.dump.clear();
    }
    if(total>dumpBudget && !pressureNoted) {
        pressureNoted=true;
        shell.notify(QString("History is using %1 MB for saved states, over its %2 MB budget. "
            "The newest state and any files that could not be deleted are kept.")
            .arg(total/(1024*1024)).arg(dumpBudget/(1024*1024)),8000);
    }
}

void ModelHistory::notRestored()
{
    shell.notify("History did not restore the state because the engine or the model changed. Try again.",8000);
}

// One attempt, when the display command has ended. Commands are refused until
// then, so the accepted state is still the one that was asked about.
void ModelHistory::resumeWaiting()
{
    if(waiting<0 || !shell.engine || shell.engine->busy()) return;
    const int position=waiting;
    waiting=-1;
    if(ready()) restore(position,true);
    else { notRestored(); refresh(); }
}

void ModelHistory::restore(int position,bool confirmed)
{
    if(!ready() || position<0 || position>=states.size() || position==cursor) return;
    const int from=baseFor(position);
    if(from<0) return;
    const auto input=from==0?source:states.at(from).dump;
    for(int i=from;i<=position;++i) {
        if(states.at(i).values["detail_truncated"].toBool()) {
            shell.notify("History paused. The engine omitted model details needed to check this state.",8000);
            return;
        }
    }
    if(!confirmed && (!approved.contains(input) || blocked)) {
        const auto id=epoch;
        QMessageBox box(QMessageBox::Question,"Restore model state",
            "Return to "+states.at(position).label+"?",QMessageBox::Ok|QMessageBox::Cancel,&shell);
        box.setTextFormat(Qt::PlainText);
        box.button(QMessageBox::Ok)->setText("Restore");
        box.setInformativeText((from==0 ?
            "History reloads "+QDir::toNativeSeparators(source)+
            " and repeats the steps up to this state. Startup code runs again. " :
            "History loads the engine's saved dump of "+states.at(from).label+" ("+QDir::toNativeSeparators(input)+")"+
            " and repeats any supported steps after it. Solver history, the random stream "
            "and Hessian factorizations are not saved. ")+
            "External effects cannot be undone. If replay fails, the model stays at the last result."+
            (blocked?QString("\n\nAll changes after the last listed state will be lost and cannot be redone."):QString()));
        box.setDefaultButton(QMessageBox::Cancel);
        if(box.exec()!=QMessageBox::Ok) return;
        if(epoch!=id) { notRestored(); return; }
        if(!ready()) {
            // FIX-180: the question runs an event loop, so the automatic display
            // command can start while it is open. It changes no model value.
            const auto &records=shell.historyRecords;
            if(!records.isEmpty() && records.last().outcome=="sent" &&
               records.last().kind==CommandHistory::Kind::Display) {
                waiting=position;
                refresh();
            } else notRestored();
            return;
        }
    }
    if(from==0) {
        QFile file(source);
        if(!file.open(QIODevice::ReadOnly) || file.readAll()!=bytes || file.error()!=QFile::NoError) {
            shell.notify("History paused. The original model file has changed or is unavailable.",8000);
            return;
        }
    } else {
        qint64 size=0;
        const auto &state=states.at(from);
        if(sha256(state.dump,&size)!=state.sha256 || size!=state.bytes) {
            shell.notify("History paused. The saved state for "+state.label+" has changed or is unavailable.",8000);
            return;
        }
    }
    approved.insert(input);
    auto view=shell.viewport;
    restoreCamera=view->cameraMode==CameraMode::Engine ? view->camera : Camera();
    finishing=false;
    // Continue processing engine events and validation, but paint the panels
    // together once the requested boundary has been reached.
    updatesPaused=shell.updatesEnabled();
    if(updatesPaused) shell.setUpdatesEnabled(false);
    target=position;
    next=base=from;
    ++epoch;
    advance();
}

// 0 for users. The lesson walks set it to hold open the moments where the engine
// is ready between two commands of History (FIX-501, FIX-511).
int ModelHistory::stepDelay() const { return shell.property("historyStepDelay").toInt(); }

void ModelHistory::advance()
{
    QScopedValueRollback<bool> guard(sending,true);
    expectedRecord=shell.historyRecords.size();
    priorRevision=shell.engine->stateRevision;
    bool sent=false;
    if(next==base) sent=shell.openModel(base==0?source:states.at(base).dump,"Restore state");
    else {
        const auto command=HistoryPolicy::replayCommand(shell.historyRecords.at(states.at(next).record).command,
                                         shell.engine->stateValues);
        if(!command.isEmpty()) sent=shell.dispatch(command,"Restore state");
    }
    if(!sent) fail("The engine could not start the next step.");
}

void ModelHistory::resumeUpdates()
{
    if(!updatesPaused) return;
    updatesPaused=false;
    shell.setUpdatesEnabled(true);
}

void ModelHistory::finishRestore()
{
    if(!finishing) {
        finishing=true;
        shell.renderGeometry();
        // The display block may contain a newer camera than the last snapshot.
        shell.renderDisplay();
        // The viewer's camera comes back locally; nothing is sent.
        auto view=shell.viewport;
        if(view->cameraMode==CameraMode::Engine && !restoreCamera.isEmpty() &&
           restoreCamera.dimension==view->published.dimension &&
           restoreCamera.differsFrom(view->camera,0)) {
            view->camera=restoreCamera;
            view->commitCamera();
            view->update();
        }
    }
    cursor=target;
    target=-1;
    blocked=false;
    ++epoch;
    resumeUpdates();
    refresh();
    // Reloading a dump can invalidate engine quantity timestamps even
    // when its published values agree. Only an explicit recalc refreshes them.
    const auto message="Restored "+states.at(cursor).label;
    if(shell.engine->stateValues["values_stale"].toBool())
        shell.notify(message+". Stored quantities may be stale. Run recalc before using them.",8000);
    else shell.notify(message,4000);
}

void ModelHistory::fail(const QString &why)
{
    reset();
    shell.renderGeometry();
    shell.renderDisplay();
    shell.notify("History stopped. "+why+" Check the live model before continuing.",10000);
}
