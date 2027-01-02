// Phase 10 - first complete workflow.
//
// Open, Save Snapshot, Step, run count, Stop and Refine are ordinary Evolver
// commands submitted through the same executor the console uses, so a button
// press and a typed line are indistinguishable to the engine and both appear in
// History with the exact command that was sent (GUI_PLAN.md section 3, rule 1).
// Nothing here computes a model value: energy, counts and the volume residual
// come from the engine's published snapshot (D-008).
#include "help/controllocator.h"
#include "learn/recordstage.h"
#include "learn/share.h"
#include "shell.h"
#include "saveprompt.h"
#include "commandhistory.h"
#include "modelhistory.h"
#include "console/transcriptview.h"
#include "appsettings.h"
#include "testwritepolicy.h"
#include "refreshprobe.h"
#include "numberdisplay.h"
#include "tutorial/player.h"
#include "workspacechrome.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/programrunner.h"
#include "actions.h"
#include "engine.h"
#include "install.h"
#include "authoring/sourceimport.h"
#include "theme.h"
#include "tutorial/cardstyle.h"
#include "motion.h"
#include "fluid/datafiledoc.h"
#include "fluid/datafilescene.h"
#include <QProgressBar>
#include <QClipboard>
#include <QGuiApplication>
#include <QScrollBar>
#include <QAction>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QDropEvent>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>
#include <QApplication>
#include <QHBoxLayout>
#include <QLinearGradient>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTabBar>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <cmath>

namespace {
const int recentLimit=8;
QSettings workflowSettings() { return appSettings(); }

QString droppedDatafile(const QMimeData *mime)
{
    const auto urls=mime->urls();
    if(urls.size()!=1 || !urls.first().isLocalFile()) return {};
    const QFileInfo file(urls.first().toLocalFile());
    const auto suffix=file.suffix().toLower();
    if((suffix=="fe" || suffix=="dmp") && file.isFile() && file.isReadable())
        return file.absoluteFilePath();
    return {};
}

// History rows keep their plain text (checks, Copy and accessibility read it)
// and carry their parts in these roles for the delegate.
constexpr int historyKindRole=Qt::UserRole+20;      // "run" or "stop"
constexpr int historyTimeRole=Qt::UserRole+21;      // "HH:mm:ss"
constexpr int historyOutcomeRole=Qt::UserRole+22;   // "running", "ok", "error", "cancelled", "interrupted"
constexpr int historyElapsedRole=Qt::UserRole+23;   // milliseconds
constexpr int historyOriginRole=Qt::UserRole+24;

// 9 ms, 1.03 s, 2:14.
QString historyDuration(qint64 ms)
{
    if(ms<1000) return QString::number(ms)+" ms";
    if(ms<60000) return QString::number(ms/1000.0,'f',2)+" s";
    const qint64 s=ms/1000;
    return QString("%1:%2").arg(s/60).arg(s%60,2,10,QChar('0'));
}

// A History row in columns: a status dot and outcome, the command in the
// fixed font, the origin as a muted chip, then the duration and time on the
// right. A Stop request sits indented under the run it cancelled. Rows
// without parts (a private sweep's commands) keep the default drawing.
class HistoryDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &option,const QModelIndex &index) const override
    {
        auto size=QStyledItemDelegate::sizeHint(option,index);
        size.setHeight(option.fontMetrics.lineSpacing()+10);
        return size;
    }
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index) const override
    {
        const auto kind=index.data(historyKindRole).toString();
        if(kind.isEmpty()) { QStyledItemDelegate::paint(p,option,index); return; }
        using namespace Tutorial::CardStyle;
        const auto scheme=Theme::current();
        const auto &t=Theme::tokens(scheme);
        const QRect r=option.rect;
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if(option.state & QStyle::State_Selected) p->fillRect(r,Theme::selectedFill(scheme));
        else if(option.state & QStyle::State_MouseOver) p->fillRect(r,withAlpha(t.text,0.05));
        else if(option.features & QStyleOptionViewItem::Alternate) p->fillRect(r,withAlpha(t.text,0.025));
        const QColor muted=withAlpha(t.text,0.62);
        const QFontMetrics fm(option.font);
        const int mid=r.center().y();
        const int line=fm.height();
        auto text=[&](const QRect &box,const QColor &ink,const QString &s,int align=Qt::AlignLeft) {
            p->setPen(ink);
            p->drawText(box,align|Qt::AlignVCenter,s);
        };

        // Right columns: duration, then the time.
        const int timeW=fm.horizontalAdvance("00:00:00")+12;
        const int durationW=fm.horizontalAdvance("00.00 s")+12;
        const QRect timeBox(r.right()-timeW-4,r.top(),timeW,r.height());
        p->setFont(option.font);
        text(timeBox,muted,index.data(historyTimeRole).toString(),Qt::AlignRight);

        if(kind=="stop") {
            const QRect box(r.left()+40,r.top(),timeBox.left()-r.left()-48,r.height());
            p->setPen(QPen(muted,1));
            p->drawLine(QPointF(r.left()+18.5,r.top()),QPointF(r.left()+18.5,mid));
            p->drawLine(QPointF(r.left()+18.5,mid+0.5),QPointF(r.left()+30,mid+0.5));
            auto f=option.font;
            f.setItalic(true);
            p->setFont(f);
            text(box,muted,"Stop requested");
            p->restore();
            return;
        }

        const auto outcome=index.data(historyOutcomeRole).toString();
        QColor dot=t.accent,ink=t.text;
        QString word="Running";
        if(outcome=="ok") { dot=t.axisY; word="Succeeded"; }
        else if(outcome=="error") { dot=t.error; ink=t.cautionText; word="Failed"; }
        else if(outcome=="cancelled") { dot=t.warning; word="Cancelled"; }
        else if(outcome=="interrupted") { dot=t.warning; word="Interrupted"; }
        const QRect durationBox(timeBox.left()-durationW,r.top(),durationW,r.height());
        if(outcome!="running")
            text(durationBox,muted,historyDuration(index.data(historyElapsedRole).toLongLong()),Qt::AlignRight);

        // Status dot (a ring while running) and the outcome word.
        const QRectF dotBox(r.left()+14,mid-4,8,8);
        if(outcome=="running") {
            p->setPen(QPen(dot,1.6));
            p->setBrush(Qt::NoBrush);
            p->drawEllipse(dotBox.adjusted(0.5,0.5,-0.5,-0.5));
        } else {
            p->setPen(Qt::NoPen);
            p->setBrush(dot);
            p->drawEllipse(dotBox);
        }
        const int wordW=fm.horizontalAdvance("Interrupted")+16;
        p->setFont(option.font);
        text(QRect(r.left()+30,r.top(),wordW,r.height()),outcome=="error"?ink:withAlpha(t.text,0.85),word);

        // Origin chip, right-aligned before the duration.
        auto small=option.font;
        small.setPointSizeF(small.pointSizeF()*0.88);
        const QFontMetrics sm(small);
        const auto origin=index.data(historyOriginRole).toString();
        int commandRight=durationBox.left()-8;
        if(!origin.isEmpty()) {
            const auto label=sm.elidedText(origin,Qt::ElideRight,160);
            const int chipW=sm.horizontalAdvance(label)+16,chipH=qMin(line,sm.height()+4);
            const QRectF chip(durationBox.left()-8-chipW,mid-chipH/2.0,chipW,chipH);
            p->setPen(Qt::NoPen);
            p->setBrush(withAlpha(t.text,0.08));
            p->drawRoundedRect(chip,chipH/2.0,chipH/2.0);
            p->setFont(small);
            text(chip.toRect(),muted,label,Qt::AlignHCenter);
            commandRight=int(chip.left())-12;
        }

        // The command in the fixed font, elided to the space left.
        auto mono=QFontDatabase::systemFont(QFontDatabase::FixedFont);
        mono.setPointSizeF(option.font.pointSizeF());
        p->setFont(mono);
        const int left=r.left()+30+wordW;
        const QFontMetrics mm(mono);
        const auto command=index.data(Qt::UserRole).toString().simplified();
        text(QRect(left,r.top(),qMax(0,commandRight-left),r.height()),t.text,
             mm.elidedText(command,Qt::ElideRight,qMax(0,commandRight-left)));
        p->restore();
    }
};

int historyRowId(const QListWidgetItem *item)
{
    bool ok=false;
    const int id=item->data(Shell::historyRecordRole).toInt(&ok);
    return ok?id:-1;
}

QListWidget *makeHistoryList(std::function<void(int)> replay,
                             std::function<bool(int)> canRepeat,
                             std::function<void(QMenu *,QListWidgetItem *)> restore)
{
    auto *list=new QListWidget;
    list->setObjectName("historyList");
    list->setAccessibleName("Command history");
    list->setAlternatingRowColors(true);
    list->setItemDelegate(new HistoryDelegate(list));
    list->setMouseTracking(true);
    list->setToolTip("Recent commands with outcome and elapsed time. Save a workspace for the full record.");
    // V13: several rows can be chosen for the Program dock's history import.
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    // Double-clicking replays the recorded command through the same dispatcher.
    QObject::connect(list,&QListWidget::itemDoubleClicked,list,[replay](QListWidgetItem *item) {
        const auto command=item->data(Qt::UserRole).toString();
        if(!command.isEmpty()) replay(historyRowId(item));
    });
    // Right-click: the double-click replay, and copying the exact commands.
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(list,&QWidget::customContextMenuRequested,list,[list,replay,canRepeat,restore](const QPoint &at) {
        QStringList commands;
        int record=-1;
        for(int row=0;row<list->count();++row)
            if(list->item(row)->isSelected() && !list->item(row)->data(Qt::UserRole).toString().isEmpty()) {
                record=historyRowId(list->item(row));
                commands<<list->item(row)->data(Qt::UserRole).toString();
            }
        if(commands.isEmpty())
            if(auto *item=list->itemAt(at)) {
                record=historyRowId(item);
                commands<<item->data(Qt::UserRole).toString();
            }
        commands.removeAll(QString());
        auto *menu=new QMenu(list);
        menu->setObjectName("historyContextMenu");
        menu->setAttribute(Qt::WA_DeleteOnClose);
        restore(menu,list->itemAt(at));
        auto *again=menu->addAction("&Run again",list,[replay,record] {
            if(record>=0) replay(record);
        });
        again->setObjectName("historyRunAgain");
        again->setEnabled(commands.size()==1 && canRepeat(record));
        again->setToolTip("Sends this command again, as a double-click does");
        auto *copy=menu->addAction(commands.size()>1?"&Copy commands":"&Copy command",list,[commands] {
            QGuiApplication::clipboard()->setText(commands.join("\n"));
        });
        copy->setObjectName("historyCopy");
        copy->setEnabled(!commands.isEmpty());
        menu->popup(list->viewport()->mapToGlobal(at));
    });
    // QA-022: the list scrolls, so a short window (911x512 at 150%) may give
    // it less than a scroll area's default minimum height.
    list->setMinimumHeight(list->fontMetrics().lineSpacing()+2*list->frameWidth()+4);
    return list;
}
}

void Shell::buildWorkflow()
{
    auto fileMenu=menuBar()->actions().first()->menu();
    auto exitAction=fileMenu->actions().isEmpty()?nullptr:fileMenu->actions().first();
    auto insert=[&](QAction *action) {
        if(exitAction) fileMenu->insertAction(exitAction,action);
        else fileMenu->addAction(action);
        return action;
    };

    auto openAction=new QAction("&Open model...",this);
    openAction->setObjectName("openModelAction");
    openAction->setShortcut(QKeySequence::Open);
    openAction->setToolTip("Load an Evolver datafile through the engine");
    connect(openAction,&QAction::triggered,this,[this] {
        const auto before=currentPrompt();
        const auto path=QFileDialog::getOpenFileName(this,"Load Evolver model",
            Install::openDirectory(QDir::currentPath()),"Evolver datafiles (*.fe);;Shared tutorials (*.evtutorial);;All files (*)");
        if(path.isEmpty()) return;
        if(Learn::Share::isShared(path)) { Learn::Share::of(*this).import(path); return; }
        const auto after=currentPrompt();
        if(before.session!=after.session || before.execution!=after.execution ||
           before.id!=after.id || before.context!=after.context) {
            notify("The engine changed while choosing a file. Open the file again.",8000);
            return;
        }
        openSharedDatafile(path,"Open");
    });
    insert(openAction);

    recentMenu=new QMenu("Open &recent",this);
    recentMenu->setObjectName("recentModelsMenu");
    // Rebuilt as it opens, so a file deleted since the list last changed is
    // already marked missing.
    connect(recentMenu,&QMenu::aboutToShow,this,&Shell::rebuildRecent);
    insert(recentMenu->menuAction());

    auto saveAction=new QAction("&Save snapshot...",this);
    saveAction->setObjectName("saveSnapshotAction");
    saveAction->setShortcut(QKeySequence::Save);
    saveAction->setToolTip("Write the live surface as an Evolver datafile (dump)");
    connect(saveAction,&QAction::triggered,this,[this] {
        const auto suggestion=lastSnapshotPath.isEmpty()?
            QDir(QDir::currentPath()).filePath("snapshot.dmp"):lastSnapshotPath;
        const auto path=QFileDialog::getSaveFileName(this,"Save surface snapshot",
            suggestion,"Evolver datafiles (*.fe *.dmp);;All files (*)");
        if(!path.isEmpty()) saveSnapshot(path);
    });
    insert(saveAction);
    insert(new QAction(this))->setSeparator(true);

    auto bar=addToolBar("Workflow");
    bar->setObjectName("workflow");
    // The model's work leads the row; the window and engine housekeeping of
    // the Workspace toolbar follows it, right-aligned (the chrome block in shell.cpp).
    if(auto workspace=findChild<QToolBar *>("workspace")) insertToolBar(workspace,bar);
    bar->addAction(openAction);
    bar->addAction(saveAction);
    bar->addSeparator();

    modelHistory=new ModelHistory(*this,bar);
    auto stepAction=bar->addAction("Step");
    stepAction->setObjectName("stepAction");
    // Phase 22: the core workflow without the mouse.
    stepAction->setShortcut(QKeySequence(Qt::Key_F10));
    stepAction->setToolTip("One iteration through the shared action registry (F10)");
    connect(stepAction,&QAction::triggered,this,[this] {
        runAction("evolve.go",{{"count","1"}},"Step");
    });

    runCount=new QSpinBox(bar);
    runCount->setAlignment(Qt::AlignRight);
    runCount->setObjectName("runCount");
    runCount->setRange(1,100000);
    runCount->setValue(10);
    runCount->setAccessibleName("Iterations to run");
    runCount->setToolTip("Iteration count used by Run");
    auto countLabel=new QLabel(" Run &count ",bar);
    countLabel->setObjectName("runCountLabel");
    countLabel->setBuddy(runCount);
    bar->addWidget(countLabel);
    bar->addWidget(runCount);

    auto runAction=bar->addAction("Run");
    runAction->setObjectName("runAction");
    // FIX-023: the button runs the registry action evolve.go, so the agent
    // overlay and the help card resolve evolve.ribbon.run (object evolve.go) to it.
    runAction->setProperty("contextId","evolve.go");
    runAction->setShortcut(QKeySequence(Qt::Key_F5));
    runAction->setToolTip("Runs the registry action \"Run iterations\" with the "
                          "count beside it (F5)");
    connect(runAction,&QAction::triggered,this,[this] {
        // The spin box is the registry's `count` parameter, validated by the
        // same schema the generated form uses.
        this->runAction("evolve.go",
            {{"count",QString::number(runCount->value())}},"Run");
    });

    stopAction=bar->addAction("Stop");
    stopAction->setObjectName("stopAction");
    stopAction->setShortcut(QKeySequence(Qt::SHIFT|Qt::Key_F5));
    stopAction->setToolTip("Request a safe stop of the running engine command (Shift+F5)");
    connect(stopAction,&QAction::triggered,this,[this] { requestStop(); });

    forceAction=bar->addAction("Force terminate");
    forceAction->setObjectName("forceTerminateAction");
    forceAction->setToolTip("Recovery only, ten seconds after a Stop that has not completed");
    connect(forceAction,&QAction::triggered,this,[this] {
        if(!engine || !engine->forceTerminate()) transcript->appendPlainText(
            "[Force terminate is available 10 seconds after a pending Stop]");
    });

    bar->addSeparator();
    auto refineAction=bar->addAction("Refine");
    refineAction->setObjectName("refineAction");
    refineAction->setShortcut(QKeySequence("Ctrl+R"));
    refineAction->setToolTip("Subdivide the whole mesh through the shared action "
                             "registry (Ctrl+R)");
    connect(refineAction,&QAction::triggered,this,[this] {
        this->runAction("mesh.refine",QMap<QString,QString>(),"Refine");
    });

    // Held together while the engine is busy or waiting for a prompt answer, so
    // a model action can never become an accidental reply (plan rule 3).
    modelActions={openAction,saveAction,stepAction,runAction,refineAction,
                  recentMenu->menuAction()};

    // A deliberate retry can include a failed command. Answers and startup
    // paths only make sense in their original input context.
    const auto canRepeat=[this](int id) {
        using namespace CommandHistory;
        if(!engine || !engine->ready || engine->busy() || !engine->inputContext().isEmpty() ||
           id<0 || id>=historyRecords.size()) return false;
        const auto &row=historyRecords.at(id);
        return row.id==id && row.replay==Replay::Command && !row.hidden && !row.disposable &&
               !row.command.isEmpty() && (row.dependency==Dependency::None || row.dependency==Dependency::Program);
    };
    historyControls.list=makeHistoryList(
        [this,canRepeat](int id) {
            using CommandHistory::Dependency;
            if(!canRepeat(id)) {
                notify("Run again requires a standalone command and a ready engine. Use Restore state or Update Results for temporary operations.",8000);
                return;
            }
            const auto row=historyRecords.at(id);
            if(row.dependency==Dependency::Program) {
                QFile file(row.dependencyPath);
                if(!file.open(QIODevice::ReadOnly) || file.size()!=row.source.size() ||
                   file.readAll()!=row.source || file.error()!=QFile::NoError) {
                    notify("Program file missing or changed. Save a workspace to recover program_base64 from History.",8000);
                    return;
                }
                if(dispatch(row.command,"History")) {
                    auto &copy=historyRecords[lastAppliedRow];
                    copy.dependency=row.dependency;
                    copy.dependencyPath=row.dependencyPath;
                    copy.source=row.source;
                    copy.sha256=row.sha256;
                }
            } else dispatch(row.command,"History");
        },
        canRepeat,
        [this](QMenu *menu,QListWidgetItem *item) { modelHistory->addRestore(menu,item); });
    historyDock=new QDockWidget("History",this);
    historyDock->setObjectName("history");
    historyDock->setWidget(historyControls.list);
    addDockWidget(Qt::BottomDockWidgetArea,historyDock);
    tabifyDockWidget(consoleDock,historyDock);
    consoleDock->raise();
    for(auto action : menuBar()->actions())
        if(action->menu() && action->text()=="&Window")
            action->menu()->insertAction(action->menu()->actions().value(3),
                                         historyDock->toggleViewAction());

    stateLabel=new QLabel("Engine starting");
    stateLabel->setObjectName("workflowState");
    appliedModelLabel=new QLabel;
    appliedModelLabel->setObjectName("appliedModelLabel");
    designLifecycleChip=new QLabel;
    designLifecycleChip->setObjectName("designLifecycleChip");
    energyLabel=new QLabel("Energy -");
    energyLabel->setObjectName("workflowEnergy");
    residualLabel=new QLabel("Volume residual -");
    residualLabel->setObjectName("workflowResidual");
    countsLabel=new QLabel("V/E/F -");
    countsLabel->setObjectName("workflowCounts");
    for(auto label : {stateLabel,appliedModelLabel,designLifecycleChip,energyLabel,residualLabel,countsLabel}) {
        label->setProperty("statusChip",true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        statusBar()->addPermanentWidget(label);
    }
    appliedModelLabel->hide();
    designLifecycleChip->hide();
    auto dot=new QLabel(QString::fromUtf8("\xe2\x97\x8f"));dot->setObjectName("engineStateDot");
    statusBar()->insertPermanentWidget(0,dot);
    auto progress=new QProgressBar(this);progress->setObjectName("busyIndicator");
    progress->setRange(0,0);progress->setTextVisible(false);progress->setFixedWidth(64);progress->setFixedHeight(12);
    progress->setAccessibleName("Engine execution in progress");statusBar()->addPermanentWidget(progress);progress->hide();
    statusBar()->clearMessage();

    recentModels=workflowSettings().value("recentModels").toStringList();
    rebuildRecent();

    // D-260: the engine's own notifications (submit, command_started,
    // command_finished, prompts, Stop, state) drive updateWorkflow. This
    // single-shot wakeup serves only what waits on time; scheduleWorkflowWake
    // arms it. It never asks the engine anything (D-008).
    workflowWake=new QTimer(this);
    workflowWake->setObjectName("workflowRefresh");
    workflowWake->setSingleShot(true);
    connect(workflowWake,&QTimer::timeout,this,[this] { REFRESH_PROBE("workflowRefresh wake"); updateWorkflow(); });
    connect(this,&QMainWindow::tabifiedDockWidgetActivated,this,&Shell::queueDockTabs);
}

// Dock tabs are recreated by tabify and restoreState; restyle them once per
// layout change instead of on every refresh.
void Shell::queueDockTabs()
{
    if(dockTabsQueued) return;
    dockTabsQueued=true;
    QTimer::singleShot(0,this,[this] { syncDockTabs(); });
}

void Shell::watchDockTabs(QDockWidget *dock)
{
    if(!dock || dock->property("dockTabsWatched").toBool()) return;
    dock->setProperty("dockTabsWatched",true);
    connect(dock,&QDockWidget::dockLocationChanged,this,&Shell::queueDockTabs);
    connect(dock,&QDockWidget::topLevelChanged,this,&Shell::queueDockTabs);
    connect(dock,&QDockWidget::visibilityChanged,this,&Shell::queueDockTabs);
    connect(dock,&QWidget::windowIconChanged,this,&Shell::queueDockTabs);   // FIX-479: a theme change
}

void Shell::requestStop()
{
    if(seedSweepRunning()){cancelSeedSweep();return;}
    // D-244 stage 5: Stop releases an Apply and open Evolve request. During
    // validation nothing reaches the session, so there is nothing else to stop.
    if(handoff.pending()) {
        const bool validating=handoff.currentPhase()==Handoff::Phase::Validating;
        cancelHandoff(QStringLiteral("Stopped."));
        if(validating) return;
    }
    if(!engine) return;
    // An input line that is submitted but whose execution the engine has
    // not started yet is already the user's "running command". Hold the
    // request and deliver it the moment there is an execution to cancel,
    // rather than telling the user there is nothing to stop.
    stopRequest=true;
    pumpStop();
    if(stopRequest) transcript->appendPlainText(
        "[Stop requested; waiting for the engine to start the command]");
    updateWorkflow();
}

bool Shell::askDiscard(const QString &what)
{
    if(confirmDiscard) return confirmDiscard(what);
    return QMessageBox::question(this,"Unsaved changes",what+"\n\nDiscard the unsaved changes?",
        QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Discard;
}

QString Shell::modelOriginText() const
{
    const auto name=QDir::toNativeSeparators(loadedModelPath);
    switch(modelOrigin) {
    case ModelOrigin::Author:
        return "the Author model document, applied from "+name;
    case ModelOrigin::Editor:
        return "the Editor document "+name+", applied from its saved file";
    case ModelOrigin::Snapshot:
        return "a snapshot of an evolved surface ("+name+"); it is not the generator that produced it";
    case ModelOrigin::Datafile:
        return "the datafile "+name;
    case ModelOrigin::Program:
        return "a model built by command text ("+modelLoadDescription+"); no single saved generator is recorded";
    case ModelOrigin::None: break;
    }
    return loadedModelPath.isEmpty()?QString("no model"):"the datafile "+name;
}

bool Shell::dispatch(const QString &command,const QString &origin,Receipt *receipt,Terminal terminal)
{
    using CommandHistory::Kind;
    // Origin labels categorize visible commands only. They cannot authorize a
    // prompt answer, system setup or private History operation.
    const auto kind=origin=="Console"?Kind::Console:origin.startsWith("Menu: ")?Kind::Menu:
        origin.startsWith("Form: ")?Kind::Form:origin.startsWith("Agent (")?Kind::Agent:
        origin=="editor" || origin=="Editor Apply" || origin=="Program: Run"?Kind::Editor:Kind::Action;
    return dispatchInput(command,origin,kind,nullptr,receipt,std::move(terminal));
}

Shell::PromptTarget Shell::currentPrompt() const
{
    if(!engine) return {};
    return {engineSession,engine->executionId(),engine->promptId(),engine->inputContext()};
}

bool Shell::dispatchAnswer(const QString &command,const QString &origin,const PromptTarget &target,
                           Receipt *receipt,Terminal terminal)
{
    const auto kind=target.context=="file_name" && historyPending.isEmpty()
        ?CommandHistory::Kind::Startup:CommandHistory::Kind::Reply;
    return dispatchInput(command,origin,kind,&target,receipt,std::move(terminal));
}

bool Shell::dispatchInput(const QString &command,const QString &origin,CommandHistory::Kind kind,
                          const PromptTarget *target,Receipt *receipt,Terminal terminal)
{
    using CommandHistory::Kind;
    if(receipt) *receipt={};
    const bool system=kind==Kind::Display;
    const auto live=currentPrompt();
    // v1 can ask for a filename before any execution has started.
    const bool answering=kind==Kind::Reply || kind==Kind::Startup;
    const bool samePrompt=target && !live.context.isEmpty() && target->session==live.session &&
        target->execution==live.execution && target->id==live.id && target->context==live.context;
    const bool startup=live.context=="file_name" && historyPending.isEmpty();
    const bool main=engine && engine->ready && live.context.isEmpty() && !target;
    if(answering ? !samePrompt || (kind==Kind::Startup)!=startup : !main) {
        transcript->appendPlainText("["+origin+(answering
            ?" not sent: the expected prompt is no longer active]"
            :" not sent: the engine is not ready for a command]"));
        return false;
    }
    if(modelHistory && modelHistory->locked() && engine->inputContext().isEmpty()) {
        notify("Wait for model history to finish or press Stop.",4000);
        return false;
    }
    if(main && !exitPending && !restorePending && pendingWorkspace.isEmpty() && origin!="Restore state") {
        static const QRegularExpression replaces(R"(^(?:(?:quit|exit|bye|q|x)\s*;?|load\s+.+)$)",
                                                QRegularExpression::CaseInsensitiveOption);
        const auto text=command.trimmed();
        if(replaces.match(text).hasMatch() &&
           !(text.size()==1 && engine->stateValues.value("redefined_letters").toArray().contains(text))) {
            const auto generation=engine->stateGeneration;
            const bool attached=origin.startsWith("Agent (") && agentCommandFinished;
            if(!SavePrompt::surface(*this) || (attached && !agentCommandFinished) || !currentEngineSession(live.session) ||
               generation!=engine->stateGeneration || !engine->ready || !engine->inputContext().isEmpty())
                return false;
        }
    }
    if(agentDraining) {
        transcript->appendPlainText("["+origin+" not sent: waiting for the agent command's output drain]");
        return false;
    }
    // 21ae: output after another command is not that help request's text.
    outputTap=nullptr;
    REFRESH_PROBE("Shell::dispatch");
    RefreshProbe::add("Shell::dispatch from "+origin.left(40));   // which caller sent it (an idle window should show none)
    const auto context=engine->inputContext();
    // Camera navigation never reaches the engine. A command that reads the
    // engine's view (or assigns part of it) is preceded by the assignments that
    // give the engine the drawn camera. They are not echoed or recorded: the
    // console and History show only what was asked for.
    static const QRegularExpression viewReader(
        "\\b(?:show_trans|postscript|ooglfile|binary_off_file|view_matrix|dump)\\b|^\\s*'?P'?\\s*$");
    QString sync;
    if(context.isEmpty() && viewport && viewReader.match(command).hasMatch()) sync=viewport->cameraSync();
    const auto requestBefore=engine->requestId();
    if(!engine->submit(sync.isEmpty()?command:sync+"; "+command,[&] {
        recordHistory(command,origin,kind,context,receipt,std::move(terminal));
    })) {
        // A failed transport can already have queued a prefix. Its failure
        // status ran synchronously before acceptance. Journal that attempt
        // once, without issuing a receipt. Replies already settled with their
        // opening group, and local refusals never allocated a request.
        if(main && currentEngineSession(live.session) && engine->failed &&
           engine->requestId()!=requestBefore) {
            recordHistory(command,origin,kind,context,nullptr,{});
            historyRecords[historyPending.first()].replay=CommandHistory::Replay::Audit;
            finishHistory("interrupted",{});
        }
        transcript->appendPlainText("["+origin+" not sent: the engine is busy, "
            "waiting for a prompt answer, or unavailable | "+command+"]");
        return false;
    }
    if(!sync.isEmpty()) viewport->committed=viewport->camera;
    // S1: the echo is the card head of this journal group; the view never
    // takes a printed "> " line for one.
    const int echoGroup=historyPending.isEmpty()?-1:historyRecords.at(historyPending.last()).group;
    auto *cards=dynamic_cast<Console::TranscriptView *>(transcript);
    if(system) {
        transcript->appendPlainText("> "+command);
        if(cards) cards->markHead(transcript->document()->lastBlock(),echoGroup);
        return true;
    }
    // D-269: private state dumps stay in the journal without console echo.
    if(kind!=Kind::SavedState) {
        transcript->appendPlainText("> "+command+"\n");
        if(cards) cards->markHead(transcript->document()->lastBlock().previous(),echoGroup);
    }
    // The exact text that went out, so a history sample can name the command it
    // followed. Nothing reads it back as engine state.
    lastDispatched=command;
    lastErrorDiagnostic.clear();
    offeredWarnings.clear();
    if(modelHistory) modelHistory->beforeCommand();
    // FIX-511: History's own dump is no command of the learner's.
    if(tutorial && kind!=Kind::SavedState) tutorial->commandSent(origin,command);
    // The maker offers what the author sent, not answers to prompts or the app's own.
    makerCommand=answering || kind==Kind::SavedState ? QString() : command;
    if(recordStage && !answering && kind!=Kind::SavedState) recordStage->commandSent(origin,command);
    updateWorkflow();
    return true;
}

namespace {
// The first-run panel's backdrop: the loaded viewport's gradient, so the empty
// view and the loaded view read as the same surface. It restyles its card on
// palette changes and folds the card's secondary lines away when the view is
// too short for the whole card.
class StartBackdrop : public QWidget
{
public:
    explicit StartBackdrop(QWidget *parent) : QWidget(parent) {}
    QFrame *card=nullptr;
    QList<QWidget *> secondary;
    void restyle()
    {
        if(styling || !card) return;
        styling=true;
        using namespace Tutorial::CardStyle;
        const auto &t=Theme::tokens(Theme::current());
        const QColor accent=qApp->palette().color(QPalette::Highlight);
        card->setStyleSheet(frameRule("QFrame#evolveStartCard",16)+
            primaryButtonRule("QPushButton#evolveStartCube")+
            QString("QFrame#evolveStartCard QLabel { background: transparent; border: none; }"
                    "QPushButton#evolveStartOpen, QPushButton#evolveStartTutorial, QPushButton#evolveStartBrowse { background: %1;"
                    " border: 1px solid %2; border-radius: 12px; padding: 0; }"
                    "QPushButton#evolveStartOpen:hover, QPushButton#evolveStartTutorial:hover, QPushButton#evolveStartBrowse:hover { background: %3;"
                    " border-color: %4; }"
                    "QPushButton#evolveStartOpen:focus, QPushButton#evolveStartTutorial:focus, QPushButton#evolveStartBrowse:focus { border: 2px solid %4; }"
                    "QPushButton#evolveStartCube { padding: 0; }"
                    "QFrame#evolveStartDivider { background: %2; border: none; }")
                .arg(rgba(withAlpha(t.raised,0.7)),rgba(withAlpha(t.text,0.12)),rgba(t.raised),
                     rgba(withAlpha(accent,0.7))));
        for(auto label:card->findChildren<QLabel *>()) {
            const auto role=label->property("startRole").toString();
            if(role=="eyebrow") setEyebrow(label,label->text());
            else if(role=="muted") label->setStyleSheet(mutedStyle());
            else if(role=="onPrimary") label->setStyleSheet("color: white;");
            else if(role=="onPrimaryMuted") label->setStyleSheet("color: rgba(255,255,255,210);");
            else if(role=="icon") {
                const auto ink=label->property("onPrimary").toBool()?QColor(Qt::white):t.text;
                label->setPixmap(Theme::icon(label->property("iconName").toString(),ink).pixmap(20,20));
            }
        }
        if(auto effect=dynamic_cast<Shadow *>(card->graphicsEffect())) effect->setColor(Shadow::defaultColor());
        styling=false;
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &t=Theme::tokens(Theme::current());
        QPainter p(this);
        QLinearGradient g(0,0,0,height());
        g.setColorAt(0,t.viewportTop);
        g.setColorAt(1,t.viewportBottom);
        p.fillRect(rect(),g);
    }
    void changeEvent(QEvent *e) override
    {
        QWidget::changeEvent(e);
        if(e->type()==QEvent::PaletteChange || e->type()==QEvent::ApplicationPaletteChange) restyle();
    }
    void resizeEvent(QResizeEvent *e) override
    {
        QWidget::resizeEvent(e);
        fold();
    }
    void showEvent(QShowEvent *e) override
    {
        QWidget::showEvent(e);
        fold();
    }
private:
    bool styling=false;
    void fold()
    {
        if(!card) return;
        // Measure with every line shown, then fold the secondary lines when
        // the full card would not fit with a 16 px margin.
        // Each button is then as low as its one line allows.
        const auto show=[this](bool all) {
            for(auto w:secondary) w->setVisible(all);
            for(auto b:card->findChildren<QPushButton *>()) b->setMinimumHeight(all?56:36);
        };
        show(true);
        if(card->sizeHint().height()+32>height()) show(false);
    }
};
}

QWidget *Shell::buildEvolveStartPanel()
{
    auto panel=new StartBackdrop(viewportCentre);
    panel->setObjectName("evolveStartPanel");
    panel->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);

    auto layout=new QVBoxLayout(panel);
    layout->setContentsMargins(16,16,16,16);
    auto card=new QFrame(panel);
    card->setObjectName("evolveStartCard");
    card->setFixedWidth(360);
    card->setGraphicsEffect(new Tutorial::CardStyle::Shadow(Tutorial::CardStyle::Shadow::defaultColor(),card));
    panel->card=card;
    auto content=new QVBoxLayout(card);
    content->setContentsMargins(24,22,24,20);
    content->setSpacing(0);
    auto label=[&](const QString &text,const char *role,QWidget *parent) {
        auto result=new QLabel(text,parent);
        if(role) result->setProperty("startRole",role);
        result->setTextFormat(Qt::PlainText);
        result->setAttribute(Qt::WA_TransparentForMouseEvents);
        return result;
    };
    content->addWidget(label("Get started","eyebrow",card));
    content->addSpacing(6);
    auto title=label("Start evolving",nullptr,card);
    auto font=title->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF()+4);
    title->setFont(font);
    content->addWidget(title);
    auto subtitle=label("Load a model to minimize its surface energy.","muted",card);
    subtitle->setWordWrap(true);
    content->addSpacing(4);
    content->addWidget(subtitle);
    content->addSpacing(18);
    panel->secondary<<subtitle;

    // One choice: an icon, a title and a muted line under it. The button keeps
    // the title as its accessible name, so checks and screen readers see the
    // same label as before.
    auto choice=[&](const char *name,const QString &icon,const QString &text,const QString &detail,bool primary) {
        auto button=new QPushButton(card);
        button->setObjectName(name);
        button->setAccessibleName(text);
        button->setAccessibleDescription(detail);
        button->setToolTip(detail);
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumHeight(56);
        auto row=new QHBoxLayout(button);
        row->setContentsMargins(16,9,16,9);
        row->setSpacing(12);
        auto glyph=label(QString(),"icon",button);
        glyph->setProperty("iconName",icon);
        glyph->setProperty("onPrimary",primary);
        glyph->setFixedSize(20,20);
        row->addWidget(glyph,0,Qt::AlignVCenter);
        auto words=new QVBoxLayout;
        words->setSpacing(1);
        auto heading=label(text,primary?"onPrimary":nullptr,button);
        auto bold=heading->font();
        bold.setBold(true);
        heading->setFont(bold);
        words->addWidget(heading);
        auto line=label(detail,primary?"onPrimaryMuted":"muted",button);
        auto small=line->font();
        small.setPointSizeF(small.pointSizeF()*0.9);
        line->setFont(small);
        words->addWidget(line);
        panel->secondary<<line;
        row->addLayout(words,1);
        content->addWidget(button);
        return button;
    };
    auto cube=choice("evolveStartCube","box","Try the cube","Load the sample cube and evolve it",true);
    connect(cube,&QPushButton::clicked,this,[this] {
        const auto samples=Install::samplesDirectory();
        const QDir directory(samples.isEmpty()?QDir(engine->workingDirectory()).filePath("fe"):samples);
        const auto path=directory.filePath("cube.fe");
        const QFileInfo sample(path);
        if(sample.isFile() && sample.isReadable()) openSharedDatafile(path,"Try the cube");
        else notify("cube.fe is missing from the sample folder. Choose Open a model to browse for a datafile.",8000);
    });
    content->addSpacing(8);
    auto open=choice("evolveStartOpen","folder-open","Open a model...","Browse for a .fe datafile or .dmp snapshot",false);
    connect(open,&QPushButton::clicked,this,[this] {
        findChild<QAction *>("openModelAction")->trigger();
    });
    content->addSpacing(8);
    auto lesson=choice("evolveStartTutorial","book-open","Start the tutorial","A guided first run on a practice copy",false);
    connect(lesson,&QPushButton::clicked,this,[this] {
        Help::needTutorialActions(this);
        findChild<QAction *>("tutorialOpen.evolve-first-run")->trigger();
    });
    content->addSpacing(8);
    auto browse=choice("evolveStartBrowse","graduation-cap","Browse tutorials","All tutorials, by tool, problem and topic",false);
    connect(browse,&QPushButton::clicked,this,[this] { showLearn("home"); });
    // In one widget, so that folding also takes its spacing away.
    auto footer=new QWidget(card);
    auto last=new QVBoxLayout(footer);
    last->setContentsMargins(0,18,0,0);
    last->setSpacing(12);
    auto divider=new QFrame(footer);
    divider->setObjectName("evolveStartDivider");
    divider->setFixedHeight(1);
    auto hint=label("Or drop a .fe or .dmp file anywhere on this view","muted",footer);
    hint->setAlignment(Qt::AlignHCenter);
    hint->setWordWrap(true);
    last->addWidget(divider);
    last->addWidget(hint);
    content->addWidget(footer);
    panel->secondary<<footer;
    panel->restyle();

    layout->addStretch();
    layout->addWidget(card,0,Qt::AlignHCenter);
    layout->addStretch();
    return panel;
}

void Shell::refreshEvolveStartPanel()
{
    const bool show=workspace()==Workspace::Evolve && engine && !engine->failed && !engine->finished &&
        !engine->busy() && engine->boundary=="NO_MODEL" && engine->inputContext()=="file_name" &&
        engine->haveState && engine->stateValues.value("model_present").isBool() &&
        !engine->stateValues.value("model_present").toBool();
    if(!evolveStartPanel || show!=evolveStartPanel->isHidden()) return;
    evolveStartPanel->setVisible(show);
    if(show) evolveStartPanel->raise();
}

bool Shell::openModel(const QString &path,const QString &origin,bool share)
{
    if(path.isEmpty() || !engine) return false;
    const auto absolute=QFileInfo(path).absoluteFilePath();
    // The engine takes a model in exactly two places: its startup file-name
    // prompt, where the reply is the bare path, and an ordinary `load` at
    // READY_MAIN. Anything else is refused rather than guessed at.
    bool sent=false;
    if(engine->inputContext()=="file_name")
        sent=dispatchAnswer(QDir::fromNativeSeparators(absolute),origin+" (startup prompt)",currentPrompt());
    else if(engine->ready) {
        // The READY_MAIN command text comes from the registry entry the Open
        // action and the action search both use.
        QString problem;
        const auto command=Actions::preview(*Actions::find("startup.load"),
                                            {{"path",absolute}},&problem);
        if(command.isEmpty()) {
            transcript->appendPlainText("[Open not sent: "+problem+"]");
            return false;
        }
        sent=dispatch(command,origin);
    }
    else transcript->appendPlainText("[Open needs a ready engine boundary or the "
             "startup file-name prompt]");
    if(sent) {
        if(!modelHistory || !modelHistory->privateInput(absolute)) noteRecent(absolute);
        else {
            auto &row=historyRecords[lastAppliedRow];
            row.dependency=CommandHistory::Dependency::PrivateModel;
            row.dependencyPath=absolute;
        }
        noteModelLoaded(absolute,lastAppliedRow,share);
    }
    return sent;
}

bool Shell::openSharedDatafile(const QString &path,const QString &origin,QString *why)
{
    // D-297 Task 48: a shared tutorial shows what it holds; the engine never reads it.
    if(Learn::Share::isShared(path)) {
        Learn::Share::of(*this).import(path);
        if(why) why->clear();
        return false;
    }
    const bool share=QFileInfo(path).suffix().compare("fe",Qt::CaseInsensitive)==0;
    if(openModel(path,origin,share)) return true;
    const QString message="Open model needs a ready engine or the startup file-name prompt.";
    if(why) *why=message;
    notify(message,8000);
    return false;
}

namespace {
// The drop zone over the Evolve view while a file is dragged over it, as file
// managers and editors show one: the view dims behind an accent tint, a dashed
// accent frame inset 12 px marches slowly round the edge, and a round badge
// with a drop arrow sits over "Drop to open" and the file name. A file that
// cannot open gets a muted frame, a no-entry badge and the reason instead.
// It never takes mouse or drag events, so the centre's filter keeps deciding.
class DropOverlay : public QWidget
{
public:
    explicit DropOverlay(QWidget *parent) : QWidget(parent)
    {
        setObjectName("evolveDropOverlay");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        march.setInterval(60);
        QObject::connect(&march,&QTimer::timeout,this,[this] { dashOffset-=0.5; update(); });
        hide();
    }
    bool accepting=false;
    QString heading,detail;
    void present(bool accept,const QString &title,const QString &line)
    {
        const bool changed=accept!=accepting || title!=heading || line!=detail;
        accepting=accept;
        heading=title;
        detail=line;
        setGeometry(parentWidget()->rect());
        raise();
        // The frame marches only for a file that will open, and only where
        // the motion setting allows looping animation.
        if(accepting && Motion::loops()) { if(!march.isActive()) march.start(); }
        else march.stop();
        if(!isVisible() || leaving) {
            leaving=false;
            show();
            Motion::animate(this,"opacity",opacity,1.0,Motion::duration(Motion::Fast),Motion::out(),
                            [this](const QVariant &v) { opacity=v.toDouble(); update(); });
        } else if(changed) update();
    }
    void dismiss()
    {
        march.stop();
        if(!isVisible() || leaving) return;
        leaving=true;
        Motion::animate(this,"opacity",opacity,0.0,Motion::exitDuration(Motion::Fast),Motion::out(),
                        [this](const QVariant &v) { opacity=v.toDouble(); update(); },
                        [this] { if(leaving) { hide(); leaving=false; } });
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        using namespace Tutorial::CardStyle;
        const auto &t=Theme::tokens(Theme::current());
        const QColor accent=qApp->palette().color(QPalette::Highlight);
        const QColor ink=accepting?accent:t.mutedText;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setOpacity(opacity);

        // The view recedes behind a scrim, then the zone takes the accent.
        // The zone is nearly opaque so nothing behind competes with its text.
        const QColor window=qApp->palette().color(QPalette::Window);
        p.fillRect(rect(),withAlpha(window,0.82));
        const QRectF zone=QRectF(rect()).adjusted(12,12,-12,-12);
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(mix(surface(),ink,accepting?0.14:0.05),0.96));
        p.drawRoundedRect(zone,18,18);
        QPen frame(withAlpha(ink,accepting?0.95:0.6),accepting?2.5:2,Qt::CustomDashLine,Qt::RoundCap);
        frame.setDashPattern({5,3.5});
        frame.setDashOffset(dashOffset);
        p.setPen(frame);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(zone.adjusted(1,1,-1,-1),17,17);

        // The badge: a filled disc with an arrow into a tray, or a no-entry sign.
        const int badge=qBound(48,int(qMin(width(),height())*0.14),76);
        QFont eyebrow=QFontDatabase::systemFont(QFontDatabase::FixedFont);
        eyebrow.setLetterSpacing(QFont::PercentageSpacing,112);
        QFont title=font();
        title.setBold(true);
        title.setPointSizeF(title.pointSizeF()+4);
        const QFontMetrics em(eyebrow),tm(title),dm(font());
        const int maxText=qMax(120,int(zone.width())-64);
        const QString top=accepting?QStringLiteral("DROP TO OPEN"):QStringLiteral("CANNOT OPEN");
        const QString name=tm.elidedText(heading,Qt::ElideMiddle,maxText);
        const QString line=dm.elidedText(detail,Qt::ElideMiddle,maxText);
        const int block=badge+18+em.height()+6+tm.height()+(line.isEmpty()?0:6+dm.height());
        int y=int(zone.center().y()-block/2.0);
        const QRectF disc(zone.center().x()-badge/2.0,y,badge,badge);
        p.setPen(QPen(withAlpha(ink,0.55),1.5));
        p.setBrush(withAlpha(ink,accepting?0.22:0.12));
        p.drawEllipse(disc);
        const QPointF c=disc.center();
        const double u=badge/48.0;   // the glyph is drawn on a 48 px grid
        QPen glyph(accepting?accent:t.mutedText,2.6*u,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
        p.setPen(glyph);
        p.setBrush(Qt::NoBrush);
        if(accepting) {
            p.drawLine(c+QPointF(0,-11*u),c+QPointF(0,5*u));
            p.drawPolyline(QPolygonF({c+QPointF(-6.5*u,-1.5*u),c+QPointF(0,5*u),c+QPointF(6.5*u,-1.5*u)}));
            p.drawPolyline(QPolygonF({c+QPointF(-11*u,4*u),c+QPointF(-11*u,11*u),c+QPointF(11*u,11*u),
                                      c+QPointF(11*u,4*u)}));
        } else {
            p.drawEllipse(c,11*u,11*u);
            p.drawLine(c+QPointF(-7.8*u,7.8*u),c+QPointF(7.8*u,-7.8*u));
        }
        y+=badge+18;

        const QRect column(int(zone.left()),0,int(zone.width()),0);
        p.setFont(eyebrow);
        p.setPen(accepting?accent:t.warning);
        p.drawText(QRect(column.left(),y,column.width(),em.height()),Qt::AlignHCenter|Qt::AlignVCenter,top);
        y+=em.height()+6;
        p.setFont(title);
        p.setPen(t.text);
        p.drawText(QRect(column.left(),y,column.width(),tm.height()),Qt::AlignHCenter|Qt::AlignVCenter,name);
        y+=tm.height()+6;
        if(!line.isEmpty()) {
            p.setFont(font());
            p.setPen(withAlpha(t.text,0.72));
            p.drawText(QRect(column.left(),y,column.width(),dm.height()),Qt::AlignHCenter|Qt::AlignVCenter,line);
        }
    }
private:
    double opacity=0,dashOffset=0;
    bool leaving=false;
    QTimer march;
};


DropOverlay *dropOverlay(QWidget *centre)
{
    if(auto found=centre->findChild<QWidget *>("evolveDropOverlay",Qt::FindDirectChildrenOnly))
        return static_cast<DropOverlay *>(found);
    return new DropOverlay(centre);
}
}

bool Shell::eventFilter(QObject *object,QEvent *event)
{
    // The centre also receives drops over the first-run panel. Design's CAD
    // drop filter remains on the viewport and handles its own file types.
    if(object==viewportCentre && event->type()==QEvent::DragLeave) {
        dropOverlay(viewportCentre)->dismiss();
        return QMainWindow::eventFilter(object,event);
    }
    if(object==viewportCentre && workspace()==Workspace::Evolve &&
       (event->type()==QEvent::DragEnter || event->type()==QEvent::DragMove ||
        event->type()==QEvent::Drop)) {
        auto drop=static_cast<QDropEvent *>(event);
        const auto path=droppedDatafile(drop->mimeData());
        const bool accept=!path.isEmpty() && (drop->possibleActions() & Qt::CopyAction);
        auto overlay=dropOverlay(viewportCentre);
        bool explained=false;
        if(event->type()==QEvent::Drop) overlay->dismiss();
        else if(accept) {
            // A busy engine still takes the drop, which then reports through
            // the shared Open notice; the overlay says so beforehand.
            const bool waiting=engine && engine->busy() && engine->inputContext()!="file_name";
            overlay->present(true,QFileInfo(path).fileName(),
                             waiting?QString("The engine is busy; Open will wait for it to finish"):
                             QDir::toNativeSeparators(QFileInfo(path).absolutePath()));
        } else {
            const auto urls=drop->mimeData()->urls();
            if(urls.size()==1 && urls.first().isLocalFile()) {
                overlay->present(false,QFileInfo(urls.first().toLocalFile()).fileName(),
                                 "Only .fe datafiles and .dmp snapshots open here");
                explained=true;
            } else if(urls.size()>1) {
                overlay->present(false,QString("%1 files").arg(urls.size()),"Drop one model file at a time");
                explained=true;
            } else overlay->dismiss();
        }
        if(accept && (event->type()!=QEvent::Drop || openSharedDatafile(path,"Drop model"))) {
            drop->setDropAction(Qt::CopyAction);
            drop->accept();
        } else if(event->type()==QEvent::DragEnter && explained) {
            // Take the enter so the centre stays the drag target and gets the
            // leave that hides the overlay; every move is refused, so the
            // cursor says no and the drop never lands.
            drop->setDropAction(Qt::IgnoreAction);
            drop->accept();
        } else drop->ignore();
        return true;
    }
    return QMainWindow::eventFilter(object,event);
}

void Shell::noteModelLoaded(const QString &path,int record,bool share)
{
    sharedDesignDiscard.clear();
    shareDatafileLoad=share && QFileInfo(path).suffix().compare("fe",Qt::CaseInsensitive)==0;
    ghostCandidatePath=path;ghostCandidateGeneration=engine?engine->stateGeneration+1:0;
    loadedModelPath=path.isEmpty()?QString():QFileInfo(path).absoluteFilePath();
    checkpointOrigin=modelHistory?modelHistory->newModel(loadedModelPath):QString();
    treeNamePending=true; treeNamePath=loadedModelPath;
    treeNameFromState=engine && engine->haveState;
    treeNameFrom=treeNameFromState?engine->stateGeneration:0;
    // V13: what was loaded, and by which history record. A dump is an evolved
    // surface: it is recorded as a snapshot so nothing later presents it, or
    // the commands after it, as a model's generator.
    modelLoadRecord=record;
    modelOrigin=loadedModelPath.isEmpty()?ModelOrigin::None:
        fileKind(loadedModelPath)==FileKind::Snapshot?ModelOrigin::Snapshot:ModelOrigin::Datafile;
    QFile file(loadedModelPath);
    modelLoadBytes=!loadedModelPath.isEmpty() && file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    noteLiveDesign();
    refreshEditorHighlight();
    // A design saved while Generate failed holds the design block alone, so
    // the engine loads an empty surface. Say why nothing is drawn.
    if(viewport) viewport->emptyModelNote.clear();
    if(modelOrigin==ModelOrigin::Datafile && fileKind(loadedModelPath)==FileKind::DatafileWithDesign &&
       !modelLoadBytes.startsWith("// >>> design ") && !modelLoadBytes.contains("\n// >>> design ")) {
        QString why;
        if(const auto embedded=Fluid::readDesignFile(modelLoadBytes).design) {
            const auto errors=Fluid::generatedTextFor(*embedded).errors;
            if(!errors.isEmpty())why=": "+errors.mid(0,3).join("; ");
        }
        const auto note=QFileInfo(loadedModelPath).fileName()+" holds a fluid design but no generated model"+
            (why.isEmpty()?QString("; open it in Design and Generate to see why"):" because Generate refused it"+why);
        if(transcript) transcript->appendPlainText("["+note+"]");
        if(viewport) viewport->emptyModelNote=note;
        notify(note);
    }
}

bool Shell::saveSnapshot(const QString &path)
{
    if(path.isEmpty() || !engine) return false;
    const auto absolute=QFileInfo(path).absoluteFilePath();
    // A runtime snapshot is the engine's own `dump`: a datafile of the live
    // surface, distinct from saving source and from a viewport screenshot.
    QString problem;
    if(TestWritePolicy::writeRefused(absolute,&problem)) {
        transcript->appendPlainText("[Save snapshot refused: "+problem+"]");
        return false;
    }
    const auto command=Actions::preview(*Actions::find("file.dump"),
                                        {{"path",absolute}},&problem);
    if(command.isEmpty()) {
        transcript->appendPlainText("[Save snapshot not sent: "+problem+"]");
        return false;
    }
    if(!dispatch(command,"Save snapshot")) return false;
    lastSnapshotPath=absolute;
    return true;
}

QString Shell::residualText() const
{
    if(!engine || !engine->haveState) return QString();
    const auto bodies=engine->stateValues.value("bodies").toArray();
    bool any=false; double worst=0; QString which;
    for(const auto &entry : bodies) {
        const auto body=entry.toObject();
        if(!body.value("fixed_volume").toBool()) continue;
        const double residual=body.value("volume").toString().toDouble()-
                              body.value("target_volume").toString().toDouble();
        if(!any || std::fabs(residual)>std::fabs(worst)) {
            worst=residual; which=body.value("ordinal").toString();
        }
        any=true;
    }
    if(!any) return QString();
    return QString::number(worst,'g',17)+" (body "+which+")";
}

void Shell::pumpStop()
{
    if(!stopRequest || !engine) return;
    if(engine->stopPending()) { stopRequest=false; return; }
    if(engine->cancel()) {
        stopRequest=false;
        if(!historyPending.isEmpty()) historyRecords[historyPending.first()].stopRequested=true;
        if(historyControls.list) {
            const auto timestamp=QDateTime::currentDateTime().toString("HH:mm:ss");
            auto item=new QListWidgetItem(timestamp+"  [Stop]  (cancel request)  - sent");
            item->setData(historyKindRole,"stop");
            item->setData(historyTimeRole,timestamp);
            item->setToolTip("Cooperative cancellation of the running execution");
            historyControls.list->addItem(item);
            trimHistory();
            historyControls.list->scrollToBottom();
        }
        return;
    }
    // Nothing is executing any more, so there is nothing left to cancel.
    if(engine->ready || engine->failed || engine->finished ||
       !engine->inputContext().isEmpty()) stopRequest=false;
}

void Shell::refreshDesignStatus()
{
    REFRESH_PROBE("Shell::refreshDesignStatus");
    if (!appliedModelLabel || !designLifecycleChip) return;
    // Critique F7: the Design header already shows the apply state and the
    // live model; the status bar keeps the published numbers only. The chips
    // keep their text and tooltip for the stage logic and routes.
    appliedModelLabel->setVisible(false);
    designLifecycleChip->setVisible(false);
    const auto facts = designFacts();
    const auto stage = Fluid::stageOf(facts);
    const auto &tokens = Theme::tokens(Theme::current());
    appliedModelLabel->setText("Applied: " + (loadedModelPath.isEmpty() ? QString("none") : QFileInfo(loadedModelPath).fileName()));
    const auto appliedStyle=QString("color: %1;").arg(tokens.mutedText.name());
    if(appliedModelLabel->styleSheet()!=appliedStyle)appliedModelLabel->setStyleSheet(appliedStyle);
    // D-260: a tool-tip write restyles the widget even when unchanged.
    const auto tip=[](QWidget *w,const QString &text) { if(w && w->toolTip()!=text) w->setToolTip(text); };
    designLifecycleChip->setText(Fluid::stageLabel(stage));
    tip(designLifecycleChip,Fluid::nextStep(facts).reason);
    QColor colour = tokens.warning;
    if (stage == Fluid::DesignStage::Applied || stage == Fluid::DesignStage::Reported)
        colour = tokens.finish;
    else if (stage == Fluid::DesignStage::Empty)
        colour = tokens.mutedText;
    else if (stage == Fluid::DesignStage::Running)
        colour = tokens.accent;
    const auto lifecycleStyle=QString("color: %1;").arg(colour.name());
    if(designLifecycleChip->styleSheet()!=lifecycleStyle)designLifecycleChip->setStyleSheet(lifecycleStyle);
    const QString prefix = designMode && !facts.appliedMatches ? QString("Applied model, not the open design.\n") : QString();
    const QString exact = engine && engine->haveState ? engine->stateValues.value("total_energy").toString() : QString();
    if (energyLabel) {
        // Critique F2: one display precision in every workspace; the tooltip is exact.
        energyLabel->setText("Energy " + (exact.isEmpty() ? QString("-") : NumberDisplay::format(exact)));
        energyLabel->setProperty("exactText", "Energy " + (exact.isEmpty() ? QString("-") : exact));
        tip(energyLabel,prefix + "Energy " + (exact.isEmpty() ? QString("-") : exact));
    }
    if (residualLabel) tip(residualLabel,prefix + residualLabel->text());
    if (countsLabel) tip(countsLabel,prefix + countsLabel->text());
}

void Shell::updateWorkflow()
{
    if(!stateLabel) return;
    if(modelHistory) modelHistory->refresh();
    REFRESH_PROBE("Shell::updateWorkflow");
    // D-260: transitions first, immediate and in their original order. Each
    // is idempotent, so a repeated notification for the same boundary does
    // nothing new. The Editor's pending Apply and queued commands are
    // transitions too; its presentation is keyed inside sessionChanged.
    if(editorWorkspace && editorMode) editorWorkspace->sessionChanged();   // D-238 Task 27: Run group and Stop
    pumpStop();
    // Phase 19: an export that goes through the engine's own output menu is
    // waiting on a prompt the engine publishes, and a loaded workspace is
    // waiting for a ready boundary. Neither asks the engine anything here.
    pumpPromptPlan();
    pumpWorkspace();
    // Phase 20: a checkpoint waits for the engine to finish its dump, a
    // restore waits for the boundary that publishes the reloaded model, and
    // autosave is bounded by an interval and by the revision actually moving.
    // None of the three asks the engine anything here.
    scanForRecovery();
    pumpCheckpoint();
    pumpRestore();
    pumpAutosave();
    // An engine that died takes the session with it. The recovery record is
    // already unclean on disk, so what is offered here is the choice, never an
    // automatic restore of something the user may not want.
    if(engine && !exitConfirmed && (engine->failed || engine->finished) &&
       !crashNoted && recoveryScanned) {
        crashNoted=true;
        recoveryPending=true;
        recoveryClaim.clear();
        recoverySource.clear();
        recoveryRecord=currentRecovery();
        const auto newest=recoveryRecord.value("newest_valid_checkpoint").toString();
        recoveryNote="The engine process stopped. Nothing has been restored. "+
            recoveryRecord.value("description").toString()+
            (newest.isEmpty()?QString(" Choose a checkpoint manually."):QString())+
            " Restarting the engine and restoring a checkpoint reloads a "
            "surface; it does not undo anything this session wrote.";
        transcript->appendPlainText("["+recoveryNote+"]");
        renderCheckpoints();
        if(workspaceChrome && !designMode && !editorMode) workspaceChrome->openPanel(checkpointDock);
    }
    if(engine && engine->ready && crashNoted && !recoveryPending) crashNoted=false;
    // V13: a program Run (ProgramRunner, D-238 Task 30) waits on a pre-run checkpoint here.
    if(programRunner) programRunner->pump();
    presentWorkflow();
    scheduleWorkflowWake();
}

// D-260: everything the workflow controls display, in one string. Equal
// inputs mean the controls already show them.
QString Shell::workflowInputs() const
{
    QString key;
    if(engine) {
        key=QString("%1|%2%3%4%5%6|%7|%8|%9")
            .arg(quintptr(engine)).arg(engine->failed).arg(engine->finished).arg(engine->ready)
            .arg(engine->busy()).arg(engine->stopPending()).arg(engine->inputContext())
            .arg(engine->stateGeneration).arg(engine->stateRevision);
        key+=QString("|%1%2").arg(engine->haveState).arg(engine->haveState && engine->stateValues.value("model_present").toBool());
    }
    key+=QString("|%1%2%3%4%5%6%7%8|%9").arg(stopRequest).arg(seedSweepRunning()).arg(crashNoted)
        .arg(recoveryPending).arg(checkpointPending).arg(restorePending).arg(designMode).arg(editorMode)
        .arg(loadedModelPath);
    key+=QString("|%1|%2|%3|%4").arg(int(Theme::current())).arg(elementQueryInFlight)
        .arg(historyRecords.size()).arg(registryActions.size());
    return key;
}

void Shell::presentWorkflow()
{
    const QString inputs=workflowInputs();
    // Files and Checkpoints are keyed separately below; everything else in
    // this function is a pure view of workflowInputs.
    const bool changed=inputs!=workflowPresented;
    if(changed) {
        REFRESH_PROBE("Shell::presentWorkflow");
        workflowPresented=inputs;
        if(viewport->sectionChanged)viewport->sectionChanged();
        syncDockTabs();
        const bool live=engine && !engine->failed && !engine->finished;
        const QString context=live?engine->inputContext():QString();
        const bool prompting=live && !context.isEmpty();
        const bool ready=live && engine->ready && !prompting;
        const bool busy=live && engine->busy() && !prompting;
        const bool stopping=live && engine->stopPending();
        const bool model=ready && engine->haveState &&
            engine->stateValues.value("model_present").toBool();
        // An input line that has been submitted but whose command_started has not
        // arrived yet is already busy: the engine owns it and will not take
        // another. Before the first published snapshot the session is still
        // starting, which is a different thing from running.
        const bool working=busy || (live && !ready && !prompting && engine->haveState);
        QString state;
        if(!engine) state="No engine";
        else if(engine->failed) state="Failed";
        else if(engine->finished) state="Stopped";
        else if(stopping) state="Stopping - waiting for a safe point";
        else if(prompting) state="Input needed ("+context+")";
        else if(working) state="Running";
        else if(ready) state="Ready";
        else state="Starting";
        stateLabel->setText(state);
        // Critique F7: at rest the engine chip ("Engine ready") is the one
        // state signal; this chip appears only for the other states.
        stateLabel->setVisible(state!="Ready");
        if(auto dot=findChild<QLabel *>("engineStateDot")) {
            auto palette=dot->palette();const auto &tokens=Theme::tokens(Theme::current());
            palette.setColor(QPalette::WindowText,stopping||prompting?tokens.warning:working?tokens.accent:ready?tokens.axisY:tokens.error);
            dot->setPalette(palette);dot->setAccessibleName("Engine state: "+state);
        }
        // A submitted execution is already Running, even before command_started.
        // Show immediately; a short command can finish between notifications.
        if(auto progress=findChild<QProgressBar *>("busyIndicator"))progress->setVisible(live && (working || engine->busy()));
        stateLabel->setAccessibleName("Engine state: "+state);
        for(auto action : modelActions) {
            if(!action) continue;
            const bool isOpen=action->objectName()=="openModelAction" ||
                              action->objectName()=="recentModelsMenu";
            // Open is also the answer to the startup file-name prompt; every other
            // model action waits for a main-command boundary and a loaded model.
            action->setEnabled(isOpen?(ready || context=="file_name"):model);
        }
        refreshEvolveStartPanel();
        if(stopAction) stopAction->setEnabled(seedSweepRunning() || (working && !stopping && !stopRequest));
        if(forceAction) forceAction->setEnabled(stopping);
        if(runCount) runCount->setEnabled(model);
        refreshActionAvailability();
        // The console itself is never disabled: answering a prompt is exactly what
        // it is for, and a visible usable console is a phase-06 recovery property.
        if(input) input->setPlaceholderText(prompting?
            "Input needed ("+context+") - this line answers the engine's prompt":
            ready?"Enter an Evolver command":
            live?"Engine busy - Stop is available":"Engine unavailable");
        if(!engine || !engine->haveState ||
           !engine->stateValues.value("model_present").toBool()) {
            if(energyLabel) energyLabel->setText("Energy -");
            if(residualLabel) residualLabel->setText("Volume residual -");
            if(countsLabel) countsLabel->setText("V/E/F -");
        }
        refreshDesignStatus();
        if(ghostGeneratePending && engine && engine->ready && !engine->busy()) {
            ghostGeneratePending=false;
            QTimer::singleShot(0,this,[this] { refreshDesignGhosts(); });
        }
        refreshFluidResultsButtons();
        refreshFeedback();   // D-252: busy line, Stop label, skeleton rows
    }
    // Files: once per changed input set; a hidden dock waits for exposure.
    if(filesDock) {
        const QString files=filesInputs();
        if(files!=filesPresented || filesStale) {
            if(filesDock->isVisible()) renderFiles();
            else filesStale=true;
        }
    }
    // Checkpoints: once per changed input set. While the panel is exposed its
    // own render also notices a changed store on the scheduled wakeup.
    if(checkpointDock) {
        const QString checkpoints=checkpointInputs();
        if(checkpoints!=checkpointsPresented || checkpointDock->isVisible()) {
            checkpointsPresented=checkpoints;
            renderCheckpoints();
        }
    }
}

// D-260: the inputs renderFiles and renderSessionFiles display that change
// outside their own controls' signals.
QString Shell::filesInputs() const
{
    QString key;
    if(engine) key=QString("%1|%2%3%4%5|%6|%7|%8|%9")
        .arg(quintptr(engine)).arg(engine->failed).arg(engine->finished).arg(engine->ready)
        .arg(engine->busy()).arg(engine->inputContext()).arg(engine->stateRevision)
        .arg(engine->stateGeneration).arg(engine->childProcessId())+"|"+engine->options.join(' ');
    const int sourceIndex=editorWorkspace?editorWorkspace->currentIndex():-1;
    if(sourceIndex>=0) if(auto editor=editorWorkspace->editorAt(sourceIndex))
        key+=QString("|%1%2").arg(editor->isModified()).arg(editorWorkspace->pathAt(sourceIndex));
    key+=QString("|%1|%2|%3").arg(designUndo.isClean()).arg(promptPlanName).arg(workspaceNote);
    key+="|"+QStringList{lastSnapshotPath,designPath,lastWorkspacePath,lastExportPath,lastExportFormat,
                         lastImagePath,lastScriptPath,loadedModelPath}.join('|');
    return key;
}

QString Shell::checkpointInputs() const
{
    QString key=QString("%1%2%3|%4|%5|%6")
        .arg(checkpointPending).arg(restorePending).arg(recoveryPending)
        .arg(checkpointNote).arg(restoreReport.note).arg(recoveryNote);
    if(engine) key+=QString("|%1|%2%3%4%5|%6|%7")
        .arg(quintptr(engine)).arg(engine->failed).arg(engine->finished).arg(engine->ready)
        .arg(engine->busy()).arg(engine->inputContext()).arg(engine->stateRevision);
    return key;
}

// Phase 22: tabbed dock titles scroll instead of eliding to "I..."; the
// layout check found them unreadable at every scale factor. Qt owns the dock
// tabs, so keep their public presentation in sync when a group is recreated
// by restoreState/tabify; identities stay objectName.
void Shell::syncDockTabs()
{
    dockTabsQueued=false;
    const auto docks=findChildren<QDockWidget *>();
    for(auto dock:docks) watchDockTabs(dock);
    for(auto *tabs : findChildren<QTabBar *>(Qt::FindDirectChildrenOnly)) {
        if(tabs->elideMode()!=Qt::ElideNone) { tabs->setElideMode(Qt::ElideNone); tabs->setUsesScrollButtons(true); }
        for(int i=0;i<tabs->count();++i)for(auto dock:docks)if(tabs->tabText(i)==dock->windowTitle()) {
            if(tabs->tabIcon(i).cacheKey()!=dock->windowIcon().cacheKey())tabs->setTabIcon(i,dock->windowIcon());
            if(tabs->tabToolTip(i)!=dock->toolTip())tabs->setTabToolTip(i,dock->toolTip());
            break;
        }
    }
}

// D-260: the workflow no longer polls. Engine notifications, dispatch and
// the controls that change workflow inputs call updateWorkflow; this wakes
// it only while something is waiting on time: a held Stop, a prompt plan,
// a workspace load, a checkpoint or restore and its deadline, a program run,
// engine startup, the next autosave, and the exposed Checkpoints store.
void Shell::scheduleWorkflowWake()
{
    if(!workflowWake) return;
    const bool live=engine && !engine->failed && !engine->finished;
    qint64 delay=-1;
    const auto soon=[&](qint64 ms) { if(delay<0 || ms<delay) delay=ms; };
    // FIX-079: pumpWorkspace waits for a live engine (a relaunch keeps the
    // request), so a dead one has nothing to wake for.
    if(stopRequest || !promptPlan.isEmpty() || (live && !pendingWorkspace.isEmpty()) ||
       checkpointPending || restorePending || (programRunner && programRunner->running()) ||
       (live && !engine->haveState) || (engine && !recoveryScanned)) soon(100);
    const auto due=autosaveDelay();
    if(due>=0) soon(qMax<qint64>(100,due+20));
    if(checkpointDock && checkpointDock->isVisible()) soon(500);
    if(delay<0) { workflowWake->stop(); return; }
    if(!workflowWake->isActive() || workflowWake->remainingTime()>delay) workflowWake->start(int(qMin<qint64>(delay,INT_MAX)));
}

void Shell::recordHistory(const QString &command,const QString &origin,CommandHistory::Kind kind,
                          const QString &context,Receipt *receipt,Terminal terminal)
{
    using namespace CommandHistory;
    Record r;
    r.command=command;
    r.origin=origin;
    r.outcome="sent";
    r.session=engine->session;
    r.generation=engine->stateGeneration;
    r.request=engine->requestId();
    r.context=context;
    r.stamp=QDateTime::currentDateTime().toString("HH:mm:ss");
    r.kind=kind;
    r.hidden=kind==Kind::Camera || kind==Kind::Display || kind==Kind::SavedState;
    if(!context.isEmpty()) {
        r.prompt=engine->promptId();
        r.execution=engine->executionId();
        if(!historyPending.isEmpty()) {
            r.kind=Kind::Reply;
            r.replay=Replay::Answer;
        } else if(context=="file_name") {
            r.kind=Kind::Startup;
            r.replay=Replay::StartingModel;
        }
    } else if(kind!=Kind::Display && kind!=Kind::SavedState) r.replay=Replay::Command;
    r.id=journal->append(r,historyPending);
    r.group=journal->at(r.id).group;
    historyPending.append(r.id);
    if(receipt) *receipt={engineSession,r.request,r.id,r.group};
    if(terminal) historyTerminals.insert(r.id,std::move(terminal));
    if(kind!=Kind::Display && kind!=Kind::SavedState) lastAppliedRow=r.id;
    if(!historyRunTimer.isValid()) historyRunTimer.start();
    renderHistoryRow(r.id,true);
}

static constexpr int drawerLimit=2000;

void Shell::trimHistory()
{
    while(historyControls.list->count()>drawerLimit) delete historyControls.list->takeItem(0);
}

void Shell::rebuildHistory()
{
    if(!historyControls.list) return;
    historyControls.list->clear();
    for(int i=journal->windowStart(drawerLimit);i<journal->size();++i) renderHistoryRow(i,true);
}

void Shell::renderHistoryRow(int id,bool append)
{
    const auto r=journal->at(id);
    if(!historyControls.list || r.kind==CommandHistory::Kind::Display) return;
    QListWidgetItem *item=nullptr;
    if(append) item=new QListWidgetItem;
    else {
        for(int i=historyControls.list->count()-1;i>=0;--i) {
            auto candidate=historyControls.list->item(i);
            if(candidate->data(historyRecordRole)==QVariant(id)) { item=candidate; break; }
        }
        if(!item) return; // cleared or evicted while running
    }
    const bool follow=historyAtEnd();
    item->setData(historyRecordRole,id);
    if(r.disposable) {
        item->setText("["+r.origin+"] "+r.command+" — private engine: "+r.outcome);
        item->setToolTip("Recorded private seed command; replay on the applied model is disabled.");
    } else {
        const bool running=r.outcome=="sent";
        const QString result=CommandHistory::resultLabel(r);
        item->setText(r.stamp+"  "+result+"  ["+r.origin+"]  "+r.command);
        item->setData(Qt::UserRole,r.command);
        item->setData(historyKindRole,"run");
        item->setData(historyTimeRole,r.stamp);
        item->setData(historyOriginRole,r.origin);
        item->setData(historyOutcomeRole,running?QString("running"):r.outcome);
        item->setData(historyElapsedRole,r.elapsed);
        item->setToolTip(result+(r.boundary.isEmpty()?QString():" ("+r.outcome+" at "+r.boundary+")")+
                         "\nSent from "+r.origin+": "+r.command);
    }
    if(append) {
        historyControls.list->addItem(item);
        item->setHidden(r.hidden);
        trimHistory();
    }
    if(follow) historyControls.list->scrollToBottom();
}

void Shell::finishHistory(const QString &outcome,const QString &boundary)
{
    const auto elapsed=historyRunTimer.isValid()?historyRunTimer.elapsed():0;
    historyRunTimer.invalidate();
    if(historyPending.isEmpty()) return;
    QList<int> rows;
    rows.swap(historyPending);
    const auto time=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    CommandHistory::Settlement settled;
    settled.outcome=outcome;
    settled.boundary=boundary;
    settled.revision=QString::number(engine->stateRevision);
    settled.endGeneration=engine->stateGeneration;
    settled.time=time;
    settled.elapsed=elapsed;
    settled.error=lastErrorDiagnostic;
    journal->settle(rows,settled);
    // Retire subscriptions before any observer can dispatch again. Snapshot
    // the settled row and its original session across engine replacement.
    for(int id:rows) {
        auto terminal=historyTerminals.take(id);
        if(!terminal) continue;
        const auto row=journal->at(id);
        const Receipt receipt{engineSession,row.request,id,row.group};
        QTimer::singleShot(0,this,[terminal=std::move(terminal),receipt,row] {
            terminal(receipt,row);
        });
    }
    const auto first=journal->at(rows.first());
    for(int id:rows) renderHistoryRow(id,false);
    if(first.kind==CommandHistory::Kind::Display) return;
    if(first.origin=="Run" && first.command.startsWith("go "))
        showConsoleRunResult(first.command,first.group,outcome,boundary);
    if(modelHistory) modelHistory->completed(first.id,rows.size()==1);
}

bool Shell::historyAtEnd() const
{
    if(!historyControls.list) return true;
    const auto *bar=historyControls.list->verticalScrollBar();
    return bar->value()>=bar->maximum();
}

void Shell::noteRecent(const QString &path)
{
    recentModels.removeAll(path);
    recentModels.prepend(path);
    while(recentModels.size()>recentLimit) recentModels.removeLast();
    workflowSettings().setValue("recentModels",recentModels);
    rebuildRecent();
}

void Shell::rebuildRecent()
{
    if(!recentMenu) return;
    recentMenu->clear();
    if(recentModels.isEmpty()) {
        recentMenu->addAction("No recent models")->setEnabled(false);
        return;
    }
    int number=0;
    for(const auto &path : recentModels) {
        // &1..&9 make the first entries keyboard reachable. A file that has
        // since been moved or deleted says so, and choosing it drops it from
        // the list instead of sending a load the engine can only refuse.
        ++number;
        const bool missing=!QFileInfo::exists(path);
        QString text=QDir::toNativeSeparators(path);
        text.replace("&","&&");
        if(number<10) text="&"+QString::number(number)+"  "+text;
        if(missing) text+="  (missing)";
        auto action=recentMenu->addAction(text);
        Theme::themed(action,missing?"file-x-2":"file-symlink");
        action->setToolTip(missing?"This file no longer exists; choose it to remove it from the list"
                                  :QDir::toNativeSeparators(path));
        connect(action,&QAction::triggered,this,[this,path] {
            if(!QFileInfo::exists(path)) {
                recentModels.removeAll(path);
                workflowSettings().setValue("recentModels",recentModels);
                notify(QDir::toNativeSeparators(path)+
                    " no longer exists; removed from the recent list",8000);
                rebuildRecent();
                return;
            }
            openSharedDatafile(path,"Open");
        });
    }
    recentMenu->setToolTipsVisible(true);
    recentMenu->addSeparator();
    auto clear=recentMenu->addAction("Clear list");
    Theme::themed(clear,"list-x");
    connect(clear,&QAction::triggered,this,[this] {
        recentModels.clear();
        workflowSettings().remove("recentModels");
        rebuildRecent();
    });
}

// Moved from author.cpp by D-238 Task 33: the Design hand-off's load of a
// validated datafile and the 21e engine file checks.
bool Shell::applyValidatedSource(const QString &path,const QByteArray &source,QString *why)
{
    const auto refuse=[&](const QString &reason) {
        if(why) *why=reason;
        return false;
    };
    const auto blocker=designApplyBlocker();
    if(!blocker.isEmpty())return refuse(blocker);
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))
        return refuse(QString("Could not reread \"%1\". %2 Check read permissions or save a copy in another folder.")
            .arg(QDir::toNativeSeparators(path),file.errorString()));
    const auto saved=file.readAll();
    if(file.error()!=QFileDevice::NoError)
        return refuse(QString("Could not read the complete datafile \"%1\". %2 Try Save As in another folder.")
            .arg(QDir::toNativeSeparators(path),file.errorString()));
    if(saved!=source)
        return refuse("The saved datafile differs from the version that passed validation. Try Apply again or use Save As to save a separate copy.");
    file.close();
    if(openModel(path))return true;
    return refuse("The load could not be sent to the engine. See the Evolve Console for details. If the path was rejected, use Save As with a shorter, simpler file name.");
}

Authoring::FileResolution Shell::engineFileResolution(const QString &spelling,const QString &kind) const
{
    // The engine runs in its working directory with the EVOLVERPATH it was
    // launched with (engine.cpp); without one, this process's.
    if(engine && !engine->workingDirectory().isEmpty())
        return Authoring::resolveEngineFile(spelling,kind,QDir(engine->workingDirectory()).absolutePath(),
                                            engine->searchPath());
    return Authoring::resolveEngineFile(spelling,kind,QDir::currentPath(),qEnvironmentVariable("EVOLVERPATH"));
}

QString Shell::dynamicLibraryRefusal() const
{
    // src/userfunc.c load_library(): only an engine compiled with ENABLE_DLL
    // loads a library; any other stops the datafile with error 2204.  The
    // bridge publishes no dynamic_libraries capability, so it is unknown and
    // a load_library model is not sent to an engine.
    const auto capabilities=engine?engine->stateValues.value("capabilities").toObject():QJsonObject();
    if(capabilities.value("dynamic_libraries").toBool()) return {};
    return capabilities.contains("dynamic_libraries")?
        QString("the engine reports dynamic_libraries false: it was not compiled with ENABLE_DLL and would stop "
                "with error 2204"):
        QString("this engine does not report a dynamic_libraries capability, so it is not known to load "
                "libraries; builds without ENABLE_DLL (this repository's CMake defines none) stop with error 2204");
}
