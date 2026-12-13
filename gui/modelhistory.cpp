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
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUuid>
#include <algorithm>
#include <cmath>

namespace {
// Saved states of one session share this budget. The oldest are deleted first.
constexpr qint64 dumpBudget=512LL*1024*1024;

// Retain published decimals verbatim. Process-local IDs and revision numbers
// necessarily change on load. These checks cannot certify arbitrary scripts.
QJsonObject signature(const Engine &engine) { return modelStateSignature(engine); }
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
// D-269: src/dump.c writes coordinates with %17.15g, so a reloaded dump and
// every step replayed after it agree to about 1e-15 relative, not exactly
// (planning/gui/validation/19-dump-reload/audit.txt). Structure must match.
bool close(const QJsonValue &a,const QJsonValue &b)
{
    if(a==b) return true;
    if(a.isString() && b.isString()) {
        bool x=false,y=false;
        const double p=a.toString().toDouble(&x),q=b.toString().toDouble(&y);
        return x && y && std::abs(p-q)<=1e-9*std::max(std::abs(p),std::abs(q))+1e-12;
    }
    if(a.isArray() && b.isArray()) {
        const auto l=a.toArray(),r=b.toArray();
        if(l.size()!=r.size()) return false;
        for(int i=0;i<l.size();++i) if(!close(l.at(i),r.at(i))) return false;
        return true;
    }
    if(a.isObject() && b.isObject()) {
        const auto l=a.toObject(),r=b.toObject();
        if(l.keys()!=r.keys()) return false;
        for(auto i=l.begin();i!=l.end();++i) if(!close(i.value(),r.value(i.key()))) return false;
        return true;
    }
    return false;
}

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

// Only complete built-in operations and literal edits. Never replay a program,
// prompt, file command, expression or redefinable single-letter macro.
QString replayCommand(const QString &command,const QJsonObject &state)
{
    const auto text=command.trimmed();
    static const QRegularExpression shortForm("^(g|r|u|V)(?:[ \\t]+([0-9]+))?$");
    const auto match=shortForm.match(text);
    if(match.hasMatch() && state.value("redefined_letters").isArray() &&
       !Actions::redefinedLetters(state).contains(match.captured(1))) {
        if(match.captured(1)=="g") return "go "+(match.captured(2).isEmpty()?QString("1"):match.captured(2));
        if(match.captured(2).isEmpty()) return "'"+match.captured(1)+"'";
    }
    static const QRegularExpression operation(QRegularExpression::anchoredPattern(
        R"((?:go[ \t]+[0-9]+|'[rgutV]'|hessian|hessian_seek|equiangulate|recalc|(?:conj_grad|hessian_normal|area_normalization) (?:on|off)))"));
    if(operation.match(text).hasMatch()) return text;
    static const QRegularExpression assignment(QRegularExpression::anchoredPattern(
        R"(([a-zA-Z_]\w*|body\[[0-9]+\]\.(?:target|pressure)|vertex\[[0-9]+\]\.[xyz])[ \t]*:=[ \t]*[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)"));
    const auto edit=assignment.match(text);
    if(!edit.hasMatch()) return {};
    const auto name=edit.captured(1);
    if(name.contains('[') || name=="scale" || name=="scale_limit" || name=="gravity_constant") return text;
    for(const auto &entry:state.value("parameters").toArray()) {
        const auto parameter=entry.toObject();
        if(parameter["name"]==name && !parameter["read_only"].toBool() &&
           parameter["type"]!="string") return text;
    }
    return {};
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
    // A window that crashed cannot remove its saved states. Folders untouched
    // for two days belong to no running window.
    const auto stale=QDateTime::currentDateTime().addDays(-2);
    for(const auto &entry:QDir(tempRoot()).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot))
        if(entry.lastModified()<stale) QDir(entry.absoluteFilePath()).removeRecursively();
    refresh();
}

ModelHistory::~ModelHistory()
{
    if(!folder.isEmpty()) QDir(folder).removeRecursively();
}

void ModelHistory::reset()
{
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
    approved=blocked=anchorPending=false;
    ++epoch;
    refresh();
}

void ModelHistory::newModel()
{
    if(!sending) reset();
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
        QTimer::singleShot(0,this,[this,id=epoch] { if(epoch==id) startDump(); });
    const bool available=ready();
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
        const bool reachable=baseFor(i)>=0;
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
        dumped(single && record.outcome=="ok");
        return;
    }
    if(target>=0) {
        const bool load=!finishing && next==base;
        if(!single || record.outcome!="ok" || !e->ready ||
           (load ? generation==e->stateGeneration : generation!=e->stateGeneration) ||
           !(base>0 ? close(signature(*e),states.at(next).values) : signature(*e)==states.at(next).values)) {
            fail("The engine did not reproduce state "+QString::number(next)+".");
            return;
        }
        generation=e->stateGeneration;
        // The engine now holds a dump; the line of work still started from source.
        if(load && base>0) shell.checkpointOrigin=source;
        if(next==target) {
            if(finishing) finishRestore();
            else {
                // Leave the command callback before submitting a camera.
                QTimer::singleShot(0,this,[this,id=epoch] { if(epoch==id) finishRestore(); });
            }
        } else {
            ++next;
            QTimer::singleShot(0,this,[this,id=epoch] { if(epoch==id) advance(); });
        }
        return;
    }
    if(generation!=e->stateGeneration) { reset(); return; }
    if(blocked || (record.hidden && record.outcome=="ok")) return;
    if(record.outcome=="ok" && (record.origin=="Save snapshot" || record.origin=="Autosave" ||
        record.origin=="Checkpoint") && signature(*e)==states.at(cursor).values) return;
    // A report that left every published value unchanged is not a model step.
    // It needs neither a replay nor a saved state.
    static const QRegularExpression report("^(?:print|printf|list|help)\\b");
    if(single && record.outcome=="ok" && report.match(record.command.trimmed()).hasMatch() &&
       signature(*e)==(anchorPending?states.last():states.at(cursor)).values) return;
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
    QString label=replayCommand(record.command,states.last().values);
    if(!single || record.outcome!="ok" || label.isEmpty()) {
        if(e->failed || e->finished) { blocked=true; return; }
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
    if(folder.isEmpty()) {
        // Test mode writes only inside its profile (D-264).
        const auto &profile=TestWritePolicy::profileRoot();
        const auto parent=profile.isEmpty()?tempRoot():QDir(profile).filePath("history-states");
        folder=QDir(parent).filePath(QUuid::createUuid().toString(QUuid::WithoutBraces));
    }
    if(TestWritePolicy::writeRefused(folder,why)) return {};
    if(!QDir().mkpath(folder)) {
        *why="History could not create "+QDir::toNativeSeparators(folder)+".";
        return {};
    }
    return folder;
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
    if(!shell.dispatch(command,"History state") || shell.historyRecords.size()!=records+1) {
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
    for(int i=std::max(from,0);i<states.size();++i)
        if(!states.at(i).dump.isEmpty()) QFile::remove(states.at(i).dump);
}

void ModelHistory::evict()
{
    qint64 total=0;
    for(const auto &state:states) total+=state.dump.isEmpty()?0:state.bytes;
    // Keep the newest saved state even when it alone exceeds the budget.
    for(int i=1;i<states.size()-1 && total>dumpBudget;++i) {
        auto &state=states[i];
        if(state.dump.isEmpty()) continue;
        QFile::remove(state.dump);
        total-=state.bytes;
        state.dump.clear();
    }
}

void ModelHistory::restore(int position)
{
    if(!ready() || position<0 || position>=states.size() || position==cursor) return;
    const int from=baseFor(position);
    if(from<0) return;
    if(!approved || blocked) {
        const auto id=epoch;
        QMessageBox box(QMessageBox::Question,"Restore model state",
            "Return to "+states.at(position).label+"?",QMessageBox::Ok|QMessageBox::Cancel,&shell);
        box.setTextFormat(Qt::PlainText);
        box.button(QMessageBox::Ok)->setText("Restore");
        box.setInformativeText((from==0 ?
            "History reloads "+QFileInfo(source).fileName()+
            " and repeats the steps up to this state. Startup code runs again. " :
            "History loads the engine's saved dump of "+states.at(from).label+
            " and repeats any supported steps after it. Solver history, the random stream "
            "and Hessian factorizations are not saved. ")+
            "External effects cannot be undone. If replay fails, the model stays at the last result."+
            (blocked?QString("\n\nAll changes after the last listed state will be lost and cannot be redone."):QString()));
        box.setDefaultButton(QMessageBox::Cancel);
        if(box.exec()!=QMessageBox::Ok || epoch!=id || !ready()) return;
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
    approved=true;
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

void ModelHistory::advance()
{
    QScopedValueRollback<bool> guard(sending,true);
    bool sent=false;
    if(next==base) sent=shell.openModel(base==0?source:states.at(base).dump,"Restore state");
    else {
        const auto command=replayCommand(shell.historyRecords.at(states.at(next).record).command,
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
        auto view=shell.viewport;
        if(view->cameraMode==CameraMode::Engine && !restoreCamera.isEmpty() &&
           restoreCamera.dimension==view->published.dimension &&
           restoreCamera.differsFrom(view->published,0)) {
            view->camera=restoreCamera;
            view->previewing=true;
            QScopedValueRollback<bool> guard(sending,true);
            if(!view->commitCamera()) fail("Could not restore the camera.");
            return;
        }
    }
    cursor=target;
    target=-1;
    blocked=false;
    ++epoch;
    resumeUpdates();
    refresh();
    shell.notify("Restored "+states.at(cursor).label,4000);
}

void ModelHistory::fail(const QString &why)
{
    reset();
    shell.renderGeometry();
    shell.renderDisplay();
    shell.notify("History stopped. "+why+" Check the live model before continuing.",10000);
}
